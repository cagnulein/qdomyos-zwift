#!/usr/bin/env bash
# Independent two-emulator LAN regression; no adb forward/reverse.
set -euo pipefail
API="${1:?Android API required}"
APK="${2:?QZ APK required}"
MODE="${3:-wifi-only}"
[[ "$MODE" == wifi-only || "$MODE" == multinet ]]
SDK="${ANDROID_SDK_ROOT:-${ANDROID_HOME:?Android SDK required}}"
# Hosted runners may not expose SDK platform-tools on PATH.
export PATH="$SDK/platform-tools:$PATH"
test -x "$SDK/platform-tools/adb"
adb version
TOOLS="$SDK/build-tools/35.0.0"
JAR="$SDK/platforms/android-35/android.jar"
PKG=org.cagnulen.qdomyoszwift
PROBE=org.qz.mdnsprobe
SERVER=emulator-5554
CLIENT=emulator-5556
WORK="$PWD/mdns-lan-artifacts"
mkdir -p "$WORK/classes" "$WORK/dex"
cleanup() {
  local rc=$?
  set +e
  # QZ stores its debug log outside the private settings directory.
  timeout 20 adb -s "$SERVER" shell "find /sdcard/Android/data/$PKG/files /sdcard/Documents/QZ -maxdepth 1 -name 'debug-*.log' -type f -exec cat {} \\;" > "$WORK/qz-debug.txt" 2>&1
  timeout 10 adb -s "$SERVER" shell "run-as $PKG cat 'files/.config/Roberto Viola/qDomyos-Zwift.conf'" > "$WORK/qz-settings.txt" 2>&1
  timeout 10 adb -s "$SERVER" shell dumpsys activity activities > "$WORK/qz-activity.txt" 2>&1
  for serial in "$SERVER" "$CLIENT"; do
    timeout 20 adb -s "$serial" logcat -d > "$WORK/$serial-logcat.txt" 2>&1
    timeout 10 adb -s "$serial" shell ip addr > "$WORK/$serial-addresses.txt" 2>&1
    timeout 10 adb -s "$serial" shell ip route show table all > "$WORK/$serial-routes.txt" 2>&1
    timeout 10 adb -s "$serial" shell dumpsys connectivity > "$WORK/$serial-connectivity.txt" 2>&1
    timeout 10 adb -s "$serial" emu kill >/dev/null 2>&1
  done
  exit "$rc"
}
trap cleanup EXIT
test -f "$APK"
python3 .github/scripts/test_android_lan_beacon_loss.py
python3 .github/scripts/test_android_lan_initial_wifi.py
"$SDK/emulator/emulator" -version 2>&1 | tee "$WORK/emulator-version.txt"
# Fail explicitly on an old emulator instead of treating isolated networking as a QZ regression.
python3 - "$WORK/emulator-version.txt" <<'PY'
import sys
for line in open(sys.argv[1]):
    if 'emulator version' in line.lower():
        value = line.lower().split('emulator version', 1)[1].strip().split()[0]
        if tuple(int(x) for x in value.split('.')[:2]) >= (36, 5):
            break
else:
    raise SystemExit('Android Emulator 36.5+ is required for shared virtual Wi-Fi')
PY
javac -source 8 -target 8 -bootclasspath "$JAR" -d "$WORK/classes" .github/android-mdns-probe/LanProbe.java
mapfile -t CLASSES < <(find "$WORK/classes" -name '*.class')
"$TOOLS/d8" --min-api 24 --lib "$JAR" --output "$WORK/dex" "${CLASSES[@]}"
"$TOOLS/aapt" package -f -M .github/android-mdns-probe/AndroidManifest.xml -I "$JAR" -F "$WORK/probe-unsigned.apk"
(cd "$WORK/dex" && zip -q -j ../probe-unsigned.apk classes.dex)
"$TOOLS/zipalign" -f 4 "$WORK/probe-unsigned.apk" "$WORK/probe-aligned.apk"
keytool -genkeypair -keyalg RSA -keysize 2048 -validity 2 -alias test -keystore "$WORK/test.keystore" \
  -storepass changeit -keypass changeit -dname "CN=QZ LAN CI probe" -noprompt >/dev/null 2>&1
"$TOOLS/apksigner" sign --ks "$WORK/test.keystore" --ks-pass pass:changeit --key-pass pass:changeit \
  --out "$WORK/probe.apk" "$WORK/probe-aligned.apk"
IMAGE="system-images;android-$API;google_apis;x86_64"
export ANDROID_AVD_HOME="$WORK/avd"
mkdir -p "$ANDROID_AVD_HOME"
for role in server client; do
  name="qz-mdns-$role"
  printf 'no\n' | "$SDK/cmdline-tools/latest/bin/avdmanager" create avd --force -n "$name" -k "$IMAGE" -p "$ANDROID_AVD_HOME/$name.avd" --device pixel
  test -s "$ANDROID_AVD_HOME/$name.ini"
  test -s "$ANDROID_AVD_HOME/$name.avd/config.ini"
done
"$SDK/emulator/emulator" -list-avds | tee "$WORK/avd-list.txt"
for role in server client; do
  grep -Fxq "qz-mdns-$role" "$WORK/avd-list.txt"
done
adb start-server
declare -A EMULATOR_PID
launch() {
  local role="$1" port="$2"
  "$SDK/emulator/emulator" -avd "qz-mdns-$role" -port "$port" -no-window -no-audio -no-snapshot \
    -gpu swiftshader_indirect -memory 2048 -cores 2 > "$WORK/$role-emulator.txt" 2>&1 &
  EMULATOR_PID["emulator-$port"]=$!
  echo "Launched $role: PID ${EMULATOR_PID[emulator-$port]}"
}
boot() {
  local serial="$1" role="$2" pid="${EMULATOR_PID[$1]}"
  local deadline=$((SECONDS + 240))
  while ! timeout 5 adb -s "$serial" get-state 2>/dev/null | grep -qx device; do
    if ! kill -0 "$pid" 2>/dev/null || (( SECONDS >= deadline )); then
      echo "Emulator failed to become available: $serial"
      cat "$WORK/$role-emulator.txt"
      adb devices -l
      return 1
    fi
    sleep 2
  done
  for attempt in $(seq 1 120); do
    if [[ "$(timeout 10 adb -s "$1" shell getprop sys.boot_completed | tr -d '\r')" == 1 ]]; then return; fi
    sleep 2
  done
  echo "Boot failed: $1"; cat "$WORK/$role-emulator.txt"; adb devices -l; return 1
}
# Require the Android framework and package manager to remain available across
# several checks; sys.boot_completed alone can be left set during a restart.
wait_package_manager() {
  local serial="$1" deadline=$((SECONDS + 180)) stable=0 previous_pid="" pid boot service
  while (( SECONDS < deadline )); do
    boot=$(timeout 5 adb -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r' || true)
    service=$(timeout 5 adb -s "$serial" shell service check package 2>/dev/null | tr -d '\r' || true)
    pid=$(timeout 5 adb -s "$serial" shell pidof system_server 2>/dev/null | tr -d '\r' || true)
    if [[ "$boot" == 1 && "$service" == "Service package: found" && -n "$pid" ]]; then
      if [[ "$pid" == "$previous_pid" ]]; then
        stable=$((stable + 1))
      else
        stable=1
      fi
      previous_pid="$pid"
      if (( stable >= 3 )); then
        echo "$serial: package manager stable (system_server $pid)"
        return 0
      fi
    else
      stable=0
      previous_pid=""
    fi
    sleep 5
  done
  echo "INFRASTRUCTURE_PREFLIGHT_FAIL: package manager not stable on $serial"
  return 1
}
install_apk() {
  local serial="$1" apk="$2" attempt rc output="$WORK/$1-install.txt"
  for attempt in 1 2 3; do
    wait_package_manager "$serial" || return 1
    if timeout 120 adb -s "$serial" install -g --no-streaming "$apk" > "$output" 2>&1; then
      cat "$output"
      return 0
    else
      rc=$?
    fi
    cat "$output"
    # Retry only failures consistent with an unavailable Android framework.
    if ! grep -Fq "Can't find service: package" "$output" &&
       ! grep -Fq "device offline" "$output" &&
       ! grep -Fq "device not found" "$output" &&
       (( rc != 124 )); then
      return "$rc"
    fi
    echo "INFRASTRUCTURE: install unavailable on $serial (attempt $attempt/3, exit $rc)"
  done
  echo "INFRASTRUCTURE_PREFLIGHT_FAIL: install did not recover on $serial"
  return 1
}
wifi_ip() {
  adb -s "$1" shell ip -4 addr show wlan0 | tr -d '\r' | awk '$1=="inet" {split($2,a,"/");print a[1];exit}'
}
wait_wifi() {
  local ip
  for attempt in $(seq 1 60); do
    ip=$(wifi_ip "$1" || true)
    if [[ -n "$ip" ]]; then echo "$ip"; return; fi
    sleep 2
  done
  echo "Wi-Fi IPv4 unavailable on $1" >&2; return 1
}
launch server 5554
boot "$SERVER" server
wait_package_manager "$SERVER"
launch client 5556
boot "$CLIENT" client
wait_package_manager "$CLIENT"
for serial in "$SERVER" "$CLIENT"; do
  # The API 31 image can prefer its isolated cellular NIC (10.0.2.15)
  # even after Wi-Fi DHCP succeeds. Model a Wi-Fi-only LAN on both peers.
  # Wi-Fi-only images may not expose the telephony service at all.
  # The mandatory bidirectional wlan0 route and native TCP checks below
  # still enforce the same LAN requirements on every image.
  phone_service=$(adb -s "$serial" shell service check phone | tr -d '\r')
  case "$phone_service" in
    "Service phone: found") adb -s "$serial" shell svc data disable ;;
    "Service phone: not found") echo "$serial: no telephony service" ;;
    *) echo "Unexpected telephony service status: $phone_service"; exit 1 ;;
  esac
  adb -s "$serial" shell svc wifi enable
  adb -s "$serial" shell input keyevent 82
done
SERVER_IP=$(wait_wifi "$SERVER")
CLIENT_IP=$(wait_wifi "$CLIENT")
test "$SERVER_IP" != "$CLIENT_IP" || { echo "Shared Wi-Fi requires distinct addresses"; exit 1; }
echo "QZ Wi-Fi: $SERVER_IP; independent client: $CLIENT_IP"
# Wait for the actual default route to the peer, not just DHCP assignment.
# Do not bind the probe or QZ sockets artificially or add static routes.
wait_peer_route() {
  local serial="$1" peer="$2" source="$3" phase="$4" route
  for attempt in $(seq 1 60); do
    route=$(adb -s "$serial" shell ip -4 route get "$peer" 2>&1 | tr -d '\r' || true)
    printf '%s\n' "$route" >> "$WORK/$serial-$phase-route.txt"
    if [[ " $route " == *" dev wlan0 "* && " $route " == *" src $source "* ]]; then
      echo "$serial route to $peer: $route"
      return 0
    fi
    sleep 2
  done
  echo "INFRASTRUCTURE_PREFLIGHT_FAIL: no Wi-Fi route from $serial to $peer"
  cat "$WORK/$serial-$phase-route.txt"
  return 1
}
source .github/scripts/android_lan_initial_wifi.sh
initial_wifi_preflight
# Check that the virtual LAN itself is working before attributing failures to QZ.
adb -s "$CLIENT" shell ping -c 2 -W 3 "$SERVER_IP" | tee "$WORK/lan-ping.txt" || echo "ICMP unavailable; protocol test will check LAN connectivity"
# Preflight before installing QZ: independent native NSD advertiser and client.
install_apk "$SERVER" "$WORK/probe.apk"
install_apk "$CLIENT" "$WORK/probe.apk"
native_preflight() {
  local phase="$1" TOKEN PREFLIGHT_PID READY attempt
  TOKEN=$(openssl rand -hex 8)
  timeout 160 adb -s "$SERVER" shell am instrument -w -e mode preflight-server -e serverIp "$SERVER_IP" -e token "$TOKEN" "$PROBE/.LanProbe" > "$WORK/${phase}-preflight-server.txt" 2>&1 &
  PREFLIGHT_PID=$!
  READY=0
  for attempt in $(seq 1 30); do
    if grep -Fq "QZ_PREFLIGHT_READY $TOKEN" "$WORK/${phase}-preflight-server.txt"; then READY=1; break; fi
    if ! kill -0 "$PREFLIGHT_PID" 2>/dev/null; then break; fi
    sleep 2
  done
  if [[ "$READY" != 1 ]]; then
    cat "$WORK/${phase}-preflight-server.txt"
    echo "INFRASTRUCTURE_PREFLIGHT_FAIL: native Android NSD advertiser not ready"
    exit 1
  fi
  if ! timeout 125 adb -s "$CLIENT" shell am instrument -w -e mode preflight-client -e serverIp "$SERVER_IP" -e token "$TOKEN" "$PROBE/.LanProbe" | tee "$WORK/${phase}-preflight-client.txt"; then
    echo "INFRASTRUCTURE_PREFLIGHT_FAIL: native Android client execution"
    exit 1
  fi
  if ! grep -Fq 'QZ_PREFLIGHT_PASS: preflight-client' "$WORK/${phase}-preflight-client.txt" || grep -Fq 'QZ_LAN_FAIL:' "$WORK/${phase}-preflight-client.txt"; then
    echo "INFRASTRUCTURE_PREFLIGHT_FAIL: native Android DNS-SD or TCP failed before QZ started"
    exit 1
  fi
  if ! wait "$PREFLIGHT_PID"; then
    cat "$WORK/${phase}-preflight-server.txt"
    echo "INFRASTRUCTURE_PREFLIGHT_FAIL: native Android server execution"
    exit 1
  fi
  cat "$WORK/${phase}-preflight-server.txt"
  grep -Fq 'QZ_PREFLIGHT_PASS: preflight-server' "$WORK/${phase}-preflight-server.txt"
  if grep -Fq 'QZ_LAN_FAIL:' "$WORK/${phase}-preflight-server.txt"; then exit 1; fi
  echo "INFRASTRUCTURE_PREFLIGHT_PASS: native Android DNS-SD and TCP peer-to-peer"
}
native_preflight initial
install_apk "$SERVER" "$APK"
adb -s "$SERVER" shell settings put global hide_error_dialogs 1
adb -s "$SERVER" shell settings put secure location_mode 3
adb -s "$SERVER" shell cmd location set-location-enabled true || true
adb -s "$SERVER" shell appops set "$PKG" MANAGE_EXTERNAL_STORAGE allow || true
# Follow the existing CI fake-device configuration; enable treadmill and both network services.
cat > "$WORK/qz.conf" <<'CONF'
[General]
log_debug=true
applewatch_fakedevice=false
fakedevice_treadmill=true
bluetooth_lastdevice_name=Fake
skipLocationServicesDialog=true
ui_modern_new_install_checked=true
virtual_device_enabled=true
dircon_yes=true
rouvy_compatibility=false
wahoo_rgt_dircon=true
dircon_id=42
template_inner_QZWS_enabled=true
template_inner_QZWS_port=45595
CONF
adb -s "$SERVER" push "$WORK/qz.conf" /data/local/tmp/qz-mdns.conf
adb -s "$SERVER" shell "run-as $PKG mkdir -p 'files/.config/Roberto Viola'"
adb -s "$SERVER" shell "run-as $PKG cp /data/local/tmp/qz-mdns.conf 'files/.config/Roberto Viola/qDomyos-Zwift.conf'"
adb -s "$SERVER" shell am start -n "$PKG/$PKG.CustomQtActivity"
probe() {
  local phase="$1" ip="$2" serial
  for serial in "$SERVER" "$CLIENT"; do
    adb -s "$serial" shell log -t QzLanPhase "QZ_LAN_PHASE $phase"
  done
  if ! timeout 260 adb -s "$CLIENT" shell am instrument -w -e serverIp "$ip" "$PROBE/.LanProbe" | tee "$WORK/$phase.txt"; then
    return 1
  fi
  grep -Fq 'QZ_LAN_PASS:' "$WORK/$phase.txt" || return 1
  if grep -Fq 'QZ_LAN_FAIL:' "$WORK/$phase.txt"; then return 1; fi
}
if ! probe initial "$SERVER_IP"; then
  # The shared virtual AP can lose beacons during startup. Android then destroys
  # established TCP sockets, while the other guest waits on a stale connection.
  # Recover once ONLY for a read timeout with ordered, phase-local Wi-Fi evidence.
  # A protocol failure, missing evidence, or failed retry remains a hard failure.
  for serial in "$SERVER" "$CLIENT"; do
    timeout 20 adb -s "$serial" logcat -d > "$WORK/$serial-initial-failure.txt"
  done
  if ! grep -Fq 'java.net.SocketTimeoutException: Read timed out' "$WORK/initial.txt" ||
     ! python3 .github/scripts/android_lan_beacon_loss.py "QZ_LAN_PHASE initial" \
         "$WORK/$SERVER-initial-failure.txt" "$WORK/$CLIENT-initial-failure.txt"; then
    exit 1
  fi
  echo "INFRASTRUCTURE: initial read timed out after virtual Wi-Fi beacon loss; one recovery attempt"
  SERVER_IP=$(wait_wifi "$SERVER")
  CLIENT_IP=$(wait_wifi "$CLIENT")
  wait_peer_route "$CLIENT" "$SERVER_IP" "$CLIENT_IP" initial-recovery
  wait_peer_route "$SERVER" "$CLIENT_IP" "$SERVER_IP" initial-recovery
  native_preflight initial-recovery
  probe initial-retry "$SERVER_IP"
  cp "$WORK/initial-retry.txt" "$WORK/initial.txt"
fi
# Use exactly the discovered ports, not hardcoded ones, on the same Android device.
read -r WS_PORT DC_PORT < <(awk '$1=="QZ_PORTS" {print $2,$3;exit}' "$WORK/initial.txt")
timeout 100 adb -s "$SERVER" shell am instrument -w -e mode loopback -e wsPort "$WS_PORT" -e dcPort "$DC_PORT" "$PROBE/.LanProbe" | tee "$WORK/loopback.txt"
grep -Fq 'QZ_LAN_PASS: same-device IPv4 loopback protocols' "$WORK/loopback.txt"
if grep -Fq 'QZ_LAN_FAIL:' "$WORK/loopback.txt"; then exit 1; fi
# Exercise membership/socket recovery with QZ kept alive; no app restart.
adb -s "$SERVER" shell svc wifi disable
sleep 5
adb -s "$SERVER" shell svc wifi enable
SERVER_IP=$(wait_wifi "$SERVER")
CLIENT_IP=$(wait_wifi "$CLIENT")
wait_peer_route "$CLIENT" "$SERVER_IP" "$CLIENT_IP" reconnect
wait_peer_route "$SERVER" "$CLIENT_IP" "$SERVER_IP" reconnect
adb -s "$CLIENT" shell ping -c 2 -W 3 "$SERVER_IP" | tee "$WORK/reconnect-ping.txt" || echo "ICMP unavailable after reconnect"
adb -s "$SERVER" shell pidof "$PKG"
native_preflight reconnect
probe wifi-reconnect "$SERVER_IP"
# Experimental real Android dual-transport phase, opt-in and separate from the green baseline.
if [[ "$MODE" == multinet ]]; then
  adb -s "$SERVER" shell service check phone | tr -d '\r' | grep -Fxq 'Service phone: found' || {
    echo 'INFRASTRUCTURE_PREFLIGHT_FAIL: emulator has no phone service'; exit 1;
  }
  adb -s "$SERVER" shell svc data enable
  TOKEN=$(openssl rand -hex 8)
  adb -s "$SERVER" logcat -c
  timeout 410 adb -s "$SERVER" shell am instrument -w -e mode multinet-hold -e serverIp "$SERVER_IP" -e token "$TOKEN" "$PROBE/.LanProbe" > "$WORK/multinet-hold.txt" 2>&1 &
  HOLD_PID=$!
  for _ in $(seq 1 50); do
    if grep -Fq "QZ_PREFLIGHT_READY $TOKEN" "$WORK/multinet-hold.txt"; then break; fi
    if ! kill -0 "$HOLD_PID" 2>/dev/null; then break; fi
    sleep 2
  done
  cat "$WORK/multinet-hold.txt"
  grep -Fq 'QZ_MULTINET_READY wifi=' "$WORK/multinet-hold.txt" || {
    echo 'INFRASTRUCTURE_PREFLIGHT_FAIL: independent cellular and Wi-Fi IPv4 were not established'; exit 1;
  }
  grep -Fq "QZ_PREFLIGHT_READY $TOKEN" "$WORK/multinet-hold.txt"
  adb -s "$SERVER" shell dumpsys connectivity > "$WORK/multinet-connectivity-before.txt"
  timeout 125 adb -s "$CLIENT" shell am instrument -w -e mode preflight-client -e serverIp "$SERVER_IP" -e token "$TOKEN" "$PROBE/.LanProbe" | tee "$WORK/multinet-preflight-client.txt"
  grep -Fq 'QZ_PREFLIGHT_PASS: preflight-client' "$WORK/multinet-preflight-client.txt"
  if grep -Fq 'QZ_LAN_FAIL:' "$WORK/multinet-preflight-client.txt"; then exit 1; fi
  # Exercise startup with both transports already active, without binding QZ to Wi-Fi.
  adb -s "$SERVER" shell am force-stop "$PKG"
  adb -s "$SERVER" shell am start -n "$PKG/$PKG.CustomQtActivity"
  adb -s "$CLIENT" shell am force-stop "$PROBE"
  probe multinet "$SERVER_IP"
  kill -0 "$HOLD_PID"
  adb -s "$SERVER" shell dumpsys connectivity > "$WORK/multinet-connectivity-after.txt"
  adb -s "$SERVER" logcat -d -s QzLanProbe > "$WORK/multinet-network-monitor.txt"
  grep -Fq 'QZ_MULTINET_ACTIVE' "$WORK/multinet-network-monitor.txt"
  if grep -Fq 'QZ_MULTINET_LOST' "$WORK/multinet-network-monitor.txt"; then
    echo 'INFRASTRUCTURE_PREFLIGHT_FAIL: dual transport lost during QZ probe'; exit 1
  fi
  adb -s "$SERVER" shell am force-stop "$PROBE"
  wait "$HOLD_PID" || true
  echo 'QZ_MULTINET_PASS: independently verified dual transport, native DNS-SD/TCP and QZ LAN protocols'
fi
echo "QZ LAN regression passed on Android API $API ($MODE)"
