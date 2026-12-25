#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
gradle --no-daemon -p "$project" :provider:assembleDebug :provider:assembleDebugAndroidTest :clientA:assembleDebug :clientB:assembleDebug :sensor:assembleDebug :standalone:assembleDebug
for module in provider clientA clientB sensor standalone; do
    adb install -r "$project/$module/build/outputs/apk/debug/$module-debug.apk"
done
# If a normal permission was declared by a later-installed fixture, refresh its grant on old Android.
adb install -r "$project/clientA/build/outputs/apk/debug/clientA-debug.apk"
adb install -r "$project/clientB/build/outputs/apk/debug/clientB-debug.apk"
adb install -r "$project/provider/build/outputs/apk/debug/provider-debug.apk"
adb install -r "$project/provider/build/outputs/apk/androidTest/debug/provider-debug-androidTest.apk"
adb logcat -c
adb shell am instrument -w org.cagnulen.qdomyoszwift.test/androidx.test.runner.AndroidJUnitRunner | tee "$project/instrumentation.txt"
adb shell dumpsys package org.afferfree > "$project/discovery-diagnostics.txt"
adb shell dumpsys activity services >> "$project/discovery-diagnostics.txt"
if ! grep -Fq 'OK (4 tests)' "$project/instrumentation.txt"; then
    adb logcat -d > "$project/logcat.txt"
    exit 1
fi
adb logcat -d > "$project/logcat.txt"

# A passing assertion suite must also leave no Android service binding leaks.
if grep -Fq 'ServiceConnectionLeaked' "$project/logcat.txt"; then
    exit 1
fi
