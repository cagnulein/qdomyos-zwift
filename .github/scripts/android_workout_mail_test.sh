#!/usr/bin/env bash
# End-to-end regression for workout email: real QZ APK, fake bike and actual
# accessibility actions, not a direct invocation of sendMail or its unit-test gate.
set -euo pipefail
PKG=org.cagnulen.qdomyoszwift
EVIDENCE=workout_mail_evidence
LOG="$EVIDENCE/logcat.txt"
mkdir -p "$EVIDENCE"
touch "$LOG"
log_pid=
cleanup() {
  local status=$?
  if [ -n "$log_pid" ]; then kill "$log_pid" 2>/dev/null || true; wait "$log_pid" 2>/dev/null || true; fi
  if [ "$status" -ne 0 ]; then
    echo "FAIL: workout mail E2E (status $status)"
    timeout 15 adb exec-out screencap -p > "$EVIDENCE/failure.png" || true
    tail -n 150 "$LOG"
  fi
  # Leave no test workout or fake-recipient process running.
  timeout 15 adb shell am force-stop "$PKG" || true
  exit "$status"
}
trap cleanup EXIT

press() {
  sh .github/scripts/android_accessibility_test.sh "$@"
}
wait_log() {
  local pattern=$1
  for ((i=0; i<45; i++)); do
    if grep -m1 -E "$pattern" "$LOG"; then return 0; fi
    sleep 1
  done
  echo "Timed out waiting for $pattern"
  return 1
}
assert_no_dispatch() {
  if grep -Eq 'QZ_WORKOUT_MAIL_TEST: dispatch reached|trying to send email #' "$LOG"; then
    echo "Unexpected transport dispatch before Stop"
    return 1
  fi
}

adb shell am force-stop "$PKG"
adb shell settings put system accelerometer_rotation 0 || true
adb shell settings put system user_rotation 0 || true
# Begin paused/stopped to explicitly exercise Start. The fake address is reserved
# for a no-network probe in debug Android builds; it is not a real recipient.
cat > "$EVIDENCE/qz.conf" <<'EOF'
[General]
applewatch_fakedevice=true
bluetooth_lastdevice_name=Fake
skipLocationServicesDialog=true
ui_modern_new_install_checked=true
ui_modern=false
app_language=en
pause_on_start=true
top_bar_enabled=true
confirm_stop_workout=false
rpe_feel_popup_enabled=false
log_debug=true
user_email=qz-workout-ci@example.invalid
EOF
adb push "$EVIDENCE/qz.conf" /data/local/tmp/qz-workout-mail.conf
adb shell "run-as $PKG mkdir -p 'files/.config/Roberto Viola'"
adb shell "run-as $PKG cp /data/local/tmp/qz-workout-mail.conf 'files/.config/Roberto Viola/qDomyos-Zwift.conf'"
adb shell monkey -p "$PKG" -c android.intent.category.LAUNCHER 1
sleep 20
pid=$(adb shell pidof "$PKG" | tr -d '\r' | awk '{print $1}')
test -n "$pid"
adb logcat --pid="$pid" -v threadtime > "$LOG" &
log_pid=$!

# Verify Start really enters an active workout (Pause is the next action).
press Start=Pause
wait_log 'Start pressed - paused.*true.*stopped.*true'
# The drawer's Charts ItemDelegate exposes its text but refuses ACTION_CLICK on Qt 5.15.
# Tap the actual visible label (as a user would), then require chart loading and the mail gate.
press ◄=Charts tap:Charts
wait_log 'chartjs/chart\.htm'
# The 10 s fallback must reach the production guard, not merely fail to open charts.
wait_log 'sendMail ignored: workout not stopped'
assert_no_dispatch
adb exec-out screencap -p > "$EVIDENCE/01_live_charts.png"

# Back to the workout and use the real Stop button.
adb shell input keyevent KEYCODE_BACK
press see:Pause
assert_no_dispatch
press Stop
wait_log 'Stop pressed - paused.*false.*stopped.*false'
wait_log 'QZ_WORKOUT_MAIL_TEST: dispatch reached \(SMTP suppressed\)'
# Give the chart image callbacks and the 10-second fallback time to both run.
sleep 15
test "$(grep -Fc 'QZ_WORKOUT_MAIL_TEST: dispatch reached (SMTP suppressed)' "$LOG")" -eq 1
if grep -Fq 'trying to send email #' "$LOG"; then
  echo "Unexpected real SMTP attempt"
  exit 1
fi
# Assert ordering in the same process, not just independent markers.
start=$(grep -nEm1 'Start pressed - paused.*true.*stopped.*true' "$LOG" | cut -d: -f1)
chart=$(grep -nEm1 'chartjs/chart\.htm' "$LOG" | cut -d: -f1)
reject=$(grep -nFm1 'sendMail ignored: workout not stopped' "$LOG" | cut -d: -f1)
stop=$(grep -nEm1 'Stop pressed - paused.*false.*stopped.*false' "$LOG" | cut -d: -f1)
dispatch=$(grep -nFm1 'QZ_WORKOUT_MAIL_TEST: dispatch reached (SMTP suppressed)' "$LOG" | cut -d: -f1)
test "$start" -lt "$chart"
test "$chart" -lt "$reject"
test "$reject" -lt "$stop"
test "$stop" -lt "$dispatch"
adb exec-out screencap -p > "$EVIDENCE/02_stopped_charts.png"
printf 'PASS: live Charts rejected before Stop; exactly one transport dispatch after Stop; SMTP suppressed\n' | tee "$EVIDENCE/results.txt"
