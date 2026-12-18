#!/usr/bin/env bash
# Differential A/PTR/SRV/TXT compatibility against pinned actual QZ sources.
set -euo pipefail
REF="${1:?revision}"
EXPECT="${2:?legacy or fallback}"
[[ "$EXPECT" == legacy || "$EXPECT" == fallback ]]
ROOT="$PWD"
WORK="$ROOT/mdns-record-artifacts/${3:-$EXPECT}"
mkdir -p "$WORK/source" "$WORK/build"
git archive "$REF" src/qmdnsengine/src/src src/qmdnsengine/src/include src/localipaddress.cpp | tar -x -C "$WORK/source"
SRC="$WORK/source/src/qmdnsengine/src"
# Compile only the relevant Android branches of the production sources.
# localipaddress::getIP retains its real Qt lookup logic; its Android JNI
# branch is excluded from this Linux model. The real candidate native
# wifiIPv4ForPeer function is extracted verbatim below.
for name in hostname.cpp provider.cpp; do
  sed -i 's/Q_OS_ANDROID/QZ_TEST_ANDROID/g' "$SRC/src/$name"
done
cp "$WORK/source/src/localipaddress.cpp" "$WORK/build/localipaddress.cpp"
cat > "$WORK/build/localipaddress.h" <<'EOF'
#pragma once
#include <QHostAddress>
#include <QList>
class localipaddress {
public:
    static QHostAddress getIP(const QHostAddress &);
    static QList<QHostAddress> allIPv4();
    static QList<QHostAddress> wifiIPv4();
    static QHostAddress wifiIPv4ForPeer(const QHostAddress &);
};
EOF
cat > "$WORK/build/qzsettings.h" <<'EOF'
#pragma once
namespace QZSettings {
constexpr const char *rouvy_compatibility = "rouvy_compatibility";
constexpr bool default_rouvy_compatibility = false;
}
EOF
printf '#pragma once\n#include <QtGlobal>\n#define QMDNSENGINE_EXPORT\n' > "$WORK/build/qmdnsengine_export.h"
if [[ "$EXPECT" == fallback ]]; then
  python3 - "$WORK/build/localipaddress.cpp" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
start = s.index("QHostAddress localipaddress::wifiIPv4ForPeer(")
end = s.index("\n#endif", start)
# Move the verbatim implementation outside the Android JNI guard in this
# test copy only so it uses the real kernel route and the test Wi-Fi list.
p.write_text(s + "\n#include <netinet/in.h>\n#include <sys/socket.h>\n#include <unistd.h>\n" + s[start:end] + "\n")
PY
fi
cat > "$WORK/build/records.pro" <<EOF
QT += core network
QT -= gui
CONFIG += console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = records
DEFINES += QZ_TEST_ANDROID
INCLUDEPATH += "$SRC/include" "$SRC/src" "$WORK/build"
SOURCES += "$ROOT/.github/mdns-fallback-test/records.cpp" "$WORK/build/localipaddress.cpp"
QMAKE_LFLAGS += -Wl,--wrap=_ZN17QNetworkInterface13allInterfacesEv -Wl,--wrap=_ZNK17QNetworkInterface4typeEv
EOF
for name in hostname provider prober abstractserver dns mdns bitmap message query record service; do
  printf 'SOURCES += "%s/src/%s.cpp"\n' "$SRC" "$name" >> "$WORK/build/records.pro"
done
for name in hostname provider prober; do
  printf 'HEADERS += "%s/src/%s_p.h" "%s/include/qmdnsengine/%s.h"\n' "$SRC" "$name" "$SRC" "$name" >> "$WORK/build/records.pro"
done
printf 'HEADERS += "%s/include/qmdnsengine/abstractserver.h"\n' "$SRC" >> "$WORK/build/records.pro"
(cd "$WORK/build" && qmake records.pro && make -j2)
nm -C "$WORK/build/records" | grep ' __wrap__ZNK17QNetworkInterface4typeEv$'

NS=qzmdns-records
PEER=qzmdns-record-peer
cleanup() { sudo ip netns del "$NS" 2>/dev/null || true; sudo ip netns del "$PEER" 2>/dev/null || true; }
trap cleanup EXIT
sudo ip netns add "$NS"
sudo ip netns add "$PEER"
for pair in "qzwifi0 qzwifi1 192.0.2.1/24 192.0.2.2/24" "qzcell0 qzcell1 198.51.100.1/24 198.51.100.2/24"; do
  read -r dev other addr peeraddr <<< "$pair"
  sudo ip link add "$dev" type veth peer name "$other"
  sudo ip link set "$dev" netns "$NS"
  sudo ip link set "$other" netns "$PEER"
  sudo ip -n "$NS" addr add "$addr" dev "$dev"
  sudo ip -n "$PEER" addr add "$peeraddr" dev "$other"
  sudo ip -n "$NS" link set "$dev" up
  sudo ip -n "$PEER" link set "$other" up
done
sudo ip -n "$NS" link set lo up
sudo ip -n "$PEER" link set lo up
sudo ip -n "$NS" addr show > "$WORK/interfaces.txt"
failed=0
run_case() {
  local mode="$1" rc=0
  sudo ip netns exec "$NS" timeout 10 "$WORK/build/records" "$mode" > "$WORK/$mode.txt" 2>&1 || rc=$?
  cat "$WORK/$mode.txt"
  if [[ "$rc" -gt 1 ]]; then echo "INFRASTRUCTURE/CRASH: $mode rc=$rc"; exit "$rc"; fi
  if [[ "$rc" == 1 ]]; then
    echo "RECORD_REGRESSION: $EXPECT $mode"; failed=1
  else
    echo "RECORD_PASS: $EXPECT $mode"
  fi
}
for mode in normal java-empty java-ambiguous ethernet-only; do run_case "$mode"; done
if [[ "$EXPECT" == fallback ]]; then
  run_case hidden
fi
# Two interfaces on the same subnet; a /32 route makes the intended peer
# path unambiguous. Record order must not override this kernel route.
sudo ip -n "$NS" addr add 192.0.2.3/24 dev qzcell0
sudo ip -n "$NS" route replace 192.0.2.2/32 dev qzwifi0 src 192.0.2.1
sudo ip -n "$NS" route get 192.0.2.2 | tee "$WORK/overlap-route.txt"
grep -q 'dev qzwifi0.*src 192.0.2.1' "$WORK/overlap-route.txt"
if [[ "$EXPECT" == fallback ]]; then
  run_case overlap
else
  # The historical behavior is useful as a diagnostic, not a gate: it
  # was already order-dependent for this previously untested topology.
  rc=0
  sudo ip netns exec "$NS" timeout 10 "$WORK/build/records" overlap > "$WORK/overlap.txt" 2>&1 || rc=$?
  cat "$WORK/overlap.txt"
  [[ "$rc" -le 1 ]] || exit "$rc"
  echo "LEGACY_OVERLAP_OBSERVATION: rc=$rc"
fi
exit "$failed"
