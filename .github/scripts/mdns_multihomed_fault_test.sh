#!/usr/bin/env bash
# Build the real server sources from a selected revision; test only in isolated Linux namespaces.
set -euo pipefail
REF="${1:?git revision required}"
EXPECT="${2:?legacy or fallback required}"
[[ "$EXPECT" == legacy || "$EXPECT" == fallback ]]
ROOT="$PWD"
WORK="$ROOT/mdns-fault-artifacts/${3:-$EXPECT}"
mkdir -p "$WORK/source" "$WORK/build"
git archive "$REF" src/qmdnsengine/src/src src/qmdnsengine/src/include | tar -x -C "$WORK/source"
SRC="$WORK/source/src/qmdnsengine/src"
# Compile the Android-only server branch on Linux without changing Qt's own platform macros.
# No production source is edited in the checkout, and no test hook ships in QZ.
for name in server.cpp server_p.h android_multicast_wifi.h; do
  if [[ -f "$SRC/src/$name" ]]; then sed -i 's/Q_OS_ANDROID/QZ_TEST_ANDROID/g' "$SRC/src/$name"; fi
done
if [[ "$EXPECT" == fallback ]]; then test -f "$SRC/src/android_multicast_wifi.h"; fi
cat > "$WORK/build/localipaddress.h" <<'EOF'
#pragma once
#include <QHostAddress>
#include <QList>
class localipaddress {
public:
    static QList<QHostAddress> wifiIPv4();
};
EOF
printf '#pragma once\n#include <QtGlobal>\n#define QMDNSENGINE_EXPORT\n' > "$WORK/build/qmdnsengine_export.h"
cat > "$WORK/build/harness.pro" <<EOF
QT += core network
QT -= gui
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = harness
DEFINES += QZ_TEST_ANDROID
INCLUDEPATH += "$SRC/include" "$SRC/src" "$WORK/build"
SOURCES += "$ROOT/.github/mdns-fallback-test/main.cpp"
HEADERS += "$SRC/src/server_p.h" "$SRC/include/qmdnsengine/server.h" "$SRC/include/qmdnsengine/abstractserver.h"
QMAKE_LFLAGS += -Wl,--wrap=_ZN17QNetworkInterface13allInterfacesEv -Wl,--wrap=setsockopt
EOF
for name in server abstractserver dns mdns bitmap message query record; do
  printf 'SOURCES += "%s/src/%s.cpp"\n' "$SRC" "$name" >> "$WORK/build/harness.pro"
done
(cd "$WORK/build" && qmake harness.pro && make -j2)
# Prove the wrapper actually links to Qt; compilation/link errors are not an expected negative control.
nm -C "$WORK/build/harness" | grep ' __wrap__ZN17QNetworkInterface13allInterfacesEv$'
SERVER=qzmdns-server
PEER=qzmdns-peer
cleanup() { sudo ip netns del "$SERVER" 2>/dev/null || true; sudo ip netns del "$PEER" 2>/dev/null || true; }
trap cleanup EXIT
sudo ip netns add "$SERVER"
sudo ip netns add "$PEER"
sudo ip link add qzwifi0 type veth peer name qzwifi1
sudo ip link add qzcell0 type veth peer name qzcell1
sudo ip link set qzwifi0 netns "$SERVER"
sudo ip link set qzcell0 netns "$SERVER"
sudo ip link set qzwifi1 netns "$PEER"
sudo ip link set qzcell1 netns "$PEER"
for ns in "$SERVER" "$PEER"; do sudo ip -n "$ns" link set lo up; done
for pair in "$SERVER qzwifi0 192.0.2.1/24" "$PEER qzwifi1 192.0.2.2/24" "$SERVER qzcell0 198.51.100.1/24" "$PEER qzcell1 198.51.100.2/24"; do
  read -r ns dev addr <<< "$pair"
  sudo ip -n "$ns" addr add "$addr" dev "$dev"
  sudo ip -n "$ns" link set "$dev" up multicast on
done
# Deliberately make the wrong interface the kernel multicast default.
sudo ip -n "$SERVER" route add 224.0.0.0/4 dev qzcell0 src 198.51.100.1
sudo ip -n "$PEER" route add 224.0.0.0/4 dev qzwifi1 src 192.0.2.2
sudo ip -n "$SERVER" route get 224.0.0.251 | tee "$WORK/default-route.txt"
grep -q 'dev qzcell0' "$WORK/default-route.txt"
sudo ip -n "$SERVER" addr > "$WORK/server-addresses.txt"
sudo ip -n "$PEER" addr > "$WORK/peer-addresses.txt"
run_case() {
  local mode="$1" peerpid
  sudo ip netns exec "$PEER" python3 -u "$ROOT/.github/mdns-fallback-test/peer.py" "$mode" > "$WORK/$mode-peer.txt" 2>&1 &
  peerpid=$!
  for _ in $(seq 1 50); do
    if grep -qx READY "$WORK/$mode-peer.txt"; then break; fi
    sleep .1
  done
  grep -qx READY "$WORK/$mode-peer.txt"
  sudo ip netns exec "$SERVER" timeout 10 "$WORK/build/harness" "$mode" > "$WORK/$mode-server.txt" 2>&1
  wait "$peerpid"
  cat "$WORK/$mode-peer.txt" "$WORK/$mode-server.txt"
}
wifi_packet() { grep -Fxq "$2 192.0.2.1" "$WORK/$1-peer.txt"; }
cell_packet() { grep -Fxq "$2 198.51.100.1" "$WORK/$1-peer.txt"; }
rx() { grep -Fxq QZ_WIFI_RX "$WORK/$1-server.txt"; }
run_case normal
wifi_packet normal qz-first
cell_packet normal qz-first
rx normal
# Java absence or ambiguity must not disrupt the already working Qt path.
for mode in java-empty java-ambiguous; do
  run_case "$mode"
  wifi_packet "$mode" qz-first
  cell_packet "$mode" qz-first
  rx "$mode"
  grep -Fxq 'QZ_NATIVE_WIFI_SELECTIONS 0' "$WORK/$mode-server.txt"
done
# Model an Ethernet-only device: no Wi-Fi visible to either API; the second link
# is the working wired/default route. Neither revision may lose this path.
run_case ethernet-only
cell_packet ethernet-only qz-first
cell_packet ethernet-only qz-second
grep -Fxq QZ_CELL_RX "$WORK/ethernet-only-server.txt"
grep -Fxq 'QZ_NATIVE_WIFI_SELECTIONS 0' "$WORK/ethernet-only-server.txt"
run_case hidden
# The cellular packet proves Qt successfully sent on the wrong NIC, rather than simply failing to send.
cell_packet hidden qz-first
if [[ "$EXPECT" == legacy ]]; then
  if wifi_packet hidden qz-first || wifi_packet hidden qz-second || rx hidden; then
    echo 'NEGATIVE_CONTROL_NOT_REPRODUCED: legacy received or sent on hidden Wi-Fi'; exit 1
  fi
  echo 'NEGATIVE_CONTROL_PASS: legacy fails hidden Wi-Fi TX and RX while cellular TX succeeds'
else
  wifi_packet hidden qz-first
  wifi_packet hidden qz-second
  rx hidden
  grep -Eq 'QZ_NATIVE_WIFI_SELECTIONS [1-9][0-9]*' "$WORK/hidden-server.txt"
  run_case set-fail
  grep -Fxq QZ_INJECT_SET_FAIL "$WORK/set-fail-server.txt"
  cell_packet set-fail qz-first
  if wifi_packet set-fail qz-first; then echo 'Injected SET failure did not suppress first native send'; exit 1; fi
  wifi_packet set-fail qz-second
  rx set-fail
  run_case restore-fail
  grep -Fxq QZ_INJECT_RESTORE_FAIL "$WORK/restore-fail-server.txt"
  grep -Fxq 'QZ_BLOCKED_AFTER_FIRST true' "$WORK/restore-fail-server.txt"
  grep -Fxq 'QZ_BLOCKED_BEFORE_SECOND false' "$WORK/restore-fail-server.txt"
  wifi_packet restore-fail qz-second
  rx restore-fail
  echo 'FALLBACK_PASS: hidden Wi-Fi TX/RX, SET failure and restore recovery'
  # The fast recovery tick must not permanently replace the 60-second maintenance interval.
  grep -Fxq 'QZ_MAINTENANCE_INTERVAL 60000' "$WORK/restore-fail-server.txt" || {
    echo 'REGRESSION: recovery permanently changed the maintenance timer interval'; exit 1;
  }
fi
