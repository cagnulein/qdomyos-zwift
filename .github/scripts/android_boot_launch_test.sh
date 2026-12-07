#!/usr/bin/env bash
set -euo pipefail

PKG=org.cagnulen.qdomyoszwift
ACTIVITY="$PKG/$PKG.CustomQtActivity"
CONF="files/.config/Roberto Viola/qDomyos-Zwift.conf"
mkdir -p boot-launch-evidence
phase=setup
capture() {
  adb logcat -d -b all > "boot-launch-evidence/${phase}-logcat.txt" 2>&1 || true
  adb shell dumpsys activity activities > "boot-launch-evidence/${phase}-activities.txt" 2>&1 || true
  adb shell dumpsys alarm > "boot-launch-evidence/${phase}-alarms.txt" 2>&1 || true
  adb exec-out screencap -p > "boot-launch-evidence/${phase}.png" || true
  adb shell "run-as $PKG cat files/qz-boot-launch.txt" > "boot-launch-evidence/${phase}-diagnostics.txt" 2>&1 || true
}
trap capture EXIT

reboot_device() {
  adb reboot
  sleep 10
  timeout 120 adb wait-for-device
  for i in $(seq 1 90); do
    if [ "$(adb shell getprop sys.boot_completed | tr -d '\r')" = 1 ]; then
      adb shell input keyevent 82
      return 0
    fi
    sleep 2
  done
  echo "Android did not boot"; return 1
}
wait_for_log() {
  local message=$1
  for i in $(seq 1 90); do
    if adb logcat -d -s QZBoot:I | grep -F "$message" > /dev/null; then return 0; fi
    sleep 3
  done
  echo "Missing QZBoot log: $message"; return 1
}
focused() {
  adb shell dumpsys activity activities | grep -E 'mResumedActivity|topResumedActivity' | grep -F "$PKG" > /dev/null
}
write_settings() {
  local value=$1
  adb shell am force-stop "$PKG"
  printf '[General]\nskipLocationServicesDialog=true\nandroid_launch_on_boot=%s\n' "$value" > boot-launch-evidence/settings.conf
  adb push boot-launch-evidence/settings.conf /data/local/tmp/qz-boot-settings.conf
  adb shell "run-as $PKG mkdir -p 'files/.config/Roberto Viola'"
  adb shell "run-as $PKG cp /data/local/tmp/qz-boot-settings.conf '$CONF'"
  # A force-stopped package does not receive BOOT_COMPLETED until a manual launch.
  adb shell am start -W -n "$ACTIVITY"
  sleep 25
  adb shell "run-as $PKG cat '$CONF'" | grep -F "android_launch_on_boot=$value"
  adb shell input keyevent KEYCODE_HOME
}

adb install --no-streaming apk-debug/android-debug.apk
for permission in BLUETOOTH_ADVERTISE BLUETOOTH_CONNECT BLUETOOTH_SCAN POST_NOTIFICATIONS; do
  adb shell pm grant "$PKG" "android.permission.$permission" || true
done
# This permission is already used by QZ and is a documented Android background-launch exception.
# Test the supported path with the permission granted; do not grant it in production code.
adb shell appops set "$PKG" SYSTEM_ALERT_WINDOW allow
adb shell settings put global hide_error_dialogs 1
adb shell cmd location set-location-enabled true || true

phase=disabled
write_settings false
reboot_device
wait_for_log "Boot received; disabled"
sleep 45
if focused; then echo "QZ unexpectedly in foreground with opt-in off"; exit 1; fi
if adb logcat -d -s QZBoot:I | grep -F "Launch attempt;" > /dev/null; then
  echo "Unexpected launch attempt with opt-in off"; exit 1
fi
capture

phase=enabled
write_settings true
reboot_device
wait_for_log "Boot received; scheduling dashboard launch"
wait_for_log "Launch requested"
for i in $(seq 1 30); do
  if focused; then break; fi
  sleep 3
done
focused || { echo "Android did not allow QZ to open in foreground"; exit 1; }
pid=$(adb shell pidof "$PKG" | tr -d '\r')
test -n "$pid"
sleep 15
test "$(adb shell pidof "$PKG" | tr -d '\r')" = "$pid"
focused
echo "QZ boot launch passed on Android 13 with overlay permission"
