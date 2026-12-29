#!/usr/bin/env bash
# The normal Gradle debug APK now contains the same optimized QZ native libraries as Play.
# Use an isolated emulator install with first-setup logging explicitly disabled.
set -euo pipefail
pkg=org.cagnulen.qdomyoszwift
evidence=debug_log_evidence
mkdir -p "$evidence"
work=$(mktemp -d)
config="files/.config/Roberto Viola/qDomyos-Zwift.conf"
list_logs() {
    (adb shell 'ls -1 /sdcard/Documents/QZ/debug-*.log 2>/dev/null' || true) | tr -d '\r' | sort -u
}
cleanup() {
    adb shell am force-stop "$pkg" >/dev/null 2>&1 || true
    if [ -f "$work/before" ]; then
        list_logs > "$work/after"
        comm -13 "$work/before" "$work/after" | while IFS= read -r log; do
            adb shell rm -f "$log" >/dev/null 2>&1 || true
        done
    fi
    adb uninstall "$pkg" >/dev/null 2>&1 || true
    adb shell rm -f /data/local/tmp/qz-debug-log-test.conf >/dev/null 2>&1 || true
    rm -rf "$work"
}
trap cleanup EXIT
# Set up a completely new install for EACH case. Force-stop alone leaves a
# permission/Health Connect activity above QZ in the old task on API 31/36.
# A cold install also prevents settings cached by the first process from
# affecting the second case. -g grants declared runtime permissions up front.
adb uninstall "$pkg" >/dev/null 2>&1 || true
list_logs > "$work/before"
install_case() {
    adb shell input keyevent KEYCODE_HOME
    adb install -g --no-streaming "$1"
    adb shell appops set "$pkg" MANAGE_EXTERNAL_STORAGE allow
    adb shell cmd location set-location-enabled true || true
    adb shell "run-as $pkg mkdir -p 'files/.config/Roberto Viola'"
    printf '[General]\nlog_debug=%s\nlog_debug_first_setup=false\nandroid_documents_folder=true\nskipLocationServicesDialog=true\n' "$2" > "$work/qz.conf"
    adb push "$work/qz.conf" /data/local/tmp/qz-debug-log-test.conf
    adb shell "run-as $pkg cp /data/local/tmp/qz-debug-log-test.conf '$config'"
    # Verify the exact settings before starting the process.
    adb shell "run-as $pkg cat '$config'" | tr -d '\r' > "$evidence/settings-$2.txt"
    grep -Fxq "log_debug=$2" "$evidence/settings-$2.txt"
    grep -Fxq 'log_debug_first_setup=false' "$evidence/settings-$2.txt"
}
install_case "$1" false
sh .github/scripts/android_app_start_test.sh
list_logs > "$work/off"
test -z "$(comm -13 "$work/before" "$work/off")" || { echo "Debug file created with explicit logging off"; exit 1; }
echo "PASS: explicit debug logging off" | tee "$evidence/result.txt"
adb shell am force-stop "$pkg"
adb uninstall "$pkg"
install_case "$1" true
sh .github/scripts/android_app_start_test.sh
# The worker writes asynchronously; allow a short bounded wait for the real file.
for attempt in $(seq 1 15); do
    list_logs > "$work/on"
    while IFS= read -r log; do
        adb exec-out cat "$log" > "$work/log"
        if awk 'index($0, "Debug:") && index($0, "main.cpp") && index($0, "main(") && index($0, "applicationState at start") { print; found=1 } END { exit !found }' "$work/log" > "$evidence/qdebug-marker.txt"; then
            echo "PASS: qDebug reached the support log with source and function context" | tee -a "$evidence/result.txt"
            exit 0
        fi
    done < <(comm -13 "$work/off" "$work/on")
    sleep 2
done
echo "FAIL: no expected qDebug line with file/function context in a new support log" | tee -a "$evidence/result.txt"
exit 1
