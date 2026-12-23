#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
test -s "$QZ_TRIAL_APK"
evidence="$project/qt-quit-evidence"
mkdir -p "$evidence"
collect_evidence() {
    adb logcat -d > "$project/qt-quit-logcat.txt" || true
    adb shell dumpsys activity activities > "$evidence/activities.txt" || true
    adb shell dumpsys window > "$evidence/windows.txt" || true
    adb pull /sdcard/Android/data/qz.classic.client.a/files/quit-timeout.xml "$evidence/quit-timeout.xml" || true
    adb pull /sdcard/Android/data/qz.classic.client.a/files/quit-timeout.png "$evidence/quit-timeout.png" || true
    adb pull /sdcard/Android/data/qz.classic.client.a/files "$evidence/client-files" || true
    adb exec-out screencap -p > "$evidence/final-screen.png" || true
}
trap collect_evidence EXIT
gradle --no-daemon -p "$project" :clientA:assembleDebug :clientA:assembleDebugAndroidTest :clientB:assembleDebug
adb install --no-streaming "$QZ_TRIAL_APK"
for module in clientA clientB; do
    adb install -r "$project/$module/build/outputs/apk/debug/$module-debug.apk"
done
adb install -r "$project/clientA/build/outputs/apk/androidTest/debug/clientA-debug-androidTest.apk"
python3 - <<'PYSETTINGS'
import sys
from pathlib import Path
sys.path.insert(0, '.github/scripts')
from android_ui_test import AndroidUI
ui = AndroidUI('qt-quit', Path('tools/peloton-classic-tests/android/qt-quit-evidence'), '1080x1920')
ui.configure('[General]\nskipLocationServicesDialog=true\napp_language=en\napplewatch_fakedevice=true\nbluetooth_lastdevice_name=Fake\nui_modern=false\nui_modern_new_install_checked=true\n')
PYSETTINGS
for permission in ACCESS_FINE_LOCATION ACCESS_COARSE_LOCATION BLUETOOTH_CONNECT BLUETOOTH_SCAN BLUETOOTH_ADVERTISE POST_NOTIFICATIONS; do
    adb shell pm grant org.cagnulen.qdomyoszwift "android.permission.$permission"
done
adb shell wm size 1080x1920
adb shell wm density 320
adb shell input keyevent KEYCODE_WAKEUP
adb shell wm dismiss-keyguard
adb logcat -c
adb shell am instrument -w qz.classic.client.a.test/androidx.test.runner.AndroidJUnitRunner | tee "$project/qt-quit-instrumentation.txt"
adb logcat -d > "$project/qt-quit-logcat.txt"
grep -Fq 'OK (1 test)' "$project/qt-quit-instrumentation.txt"
if grep -Fq 'ServiceConnectionLeaked' "$project/qt-quit-logcat.txt"; then exit 1; fi
