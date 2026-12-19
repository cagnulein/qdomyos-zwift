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
worker_log='Workout email worker started'
assert_no_dispatch() {
  if grep -Eq 'Workout mail chart image received|Workout email worker started|trying to send email #' "$LOG"; then
    echo "Unexpected workout email image or dispatch from manual Charts"
    return 1
  fi
}
wait_after() {
  local pattern=$1 after=$2
  for ((i=0; i<45; i++)); do
    if awk -v after="$after" -v pattern="$pattern" 'NR > after && $0 ~ pattern { print; found=1; exit } END { if (!found) exit 1 }' "$LOG"; then
      return 0
    fi
    sleep 1
  done
  echo "Timed out waiting for $pattern after log line $after"
  return 1
}

# Deny all non-loopback traffic for the QZ UID, IPv4 and IPv6, on this dedicated
# emulator. The app uses its normal SMTP code but cannot reach a real server.
# Fail closed: never launch QZ unless both rules have been installed and checked.
adb shell am force-stop "$PKG"
adb root
sleep 2
timeout 30 adb wait-for-device
test "$(adb shell id -u | tr -d '\r')" = 0
app_uid=$(adb shell "run-as $PKG id -u" | tr -d '\r')
[[ "$app_uid" =~ ^[0-9]+$ && "$app_uid" -ge 10000 ]]
for firewall in iptables ip6tables; do
  adb shell "$firewall -I OUTPUT 1 -m owner --uid-owner $app_uid ! -o lo -j REJECT"
  adb shell "$firewall -C OUTPUT -m owner --uid-owner $app_uid ! -o lo -j REJECT"
  adb shell "$firewall -S OUTPUT" >> "$EVIDENCE/network-isolation.txt"
done
printf 'QZ UID %s: IPv4 and IPv6 non-loopback output rejected\n' "$app_uid" | tee -a "$EVIDENCE/network-isolation.txt"
adb shell settings put system accelerometer_rotation 0 || true
adb shell settings put system user_rotation 0 || true
# Begin paused/stopped to explicitly exercise Start. The recipient is fake;
# the emulator firewall independently prevents all real transport traffic.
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

# The UI uses the identical Charts page in both contexts. A chart opened before
# Start (stopped=true) must not send either: this catches a stopped-only guard.
manual_charts() {
  local count=$1 action=$2 before
  before=$(wc -l < "$LOG")
  press ◄=Charts tap:Charts
  wait_after 'Workout charts opened; mail enabled: false' "$before"
  wait_after 'chartjs/chart\\.htm' "$before"
  # Wait longer than the old unconditional 10-second fallback.
  sleep 13
  assert_no_dispatch
  adb exec-out screencap -p > "$EVIDENCE/manual_charts_${count}.png"
  adb shell input keyevent KEYCODE_BACK
  press "see:$action"
}
manual_charts 1 Start
before=$(wc -l < "$LOG")
press Start=Pause
wait_after 'Start pressed - paused.*true.*stopped.*true' "$before"
manual_charts 2 Pause
before=$(wc -l < "$LOG")
press Pause=Start
wait_after 'Start pressed - paused.*false.*stopped.*false' "$before"
manual_charts 3 Start
before=$(wc -l < "$LOG")
press Start=Pause
wait_after 'Start pressed - paused.*true.*stopped.*false' "$before"
assert_no_dispatch

# Stop opens the real final summary. Observe the normal production diagnostic
# at the start of MailSenderThread::run, not a hook or mock in the APK.
before=$(wc -l < "$LOG")
press Stop
wait_after 'Stop pressed - paused.*false.*stopped.*false' "$before"
wait_after 'Workout charts opened; mail enabled: true' "$before"
wait_after 'chartjs/chart\\.htm' "$before"
wait_after 'Workout mail chart image received' "$before"
wait_after "$worker_log" "$before"
# Chart completion and fallback may both request the mail; exactly one worker
# must run. Transport retries/errors are not grounds for failing this test.
sleep 15
test "$(grep -Fc "$worker_log" "$LOG")" -eq 1
idle=$(grep -nFm1 'Workout charts opened; mail enabled: false' "$LOG" | cut -d: -f1)
start=$(grep -nEm1 'Start pressed - paused.*true.*stopped.*true' "$LOG" | cut -d: -f1)
live=$(grep -nF 'Workout charts opened; mail enabled: false' "$LOG" | sed -n '2p' | cut -d: -f1)
paused=$(grep -nF 'Workout charts opened; mail enabled: false' "$LOG" | sed -n '3p' | cut -d: -f1)
stop=$(grep -nEm1 'Stop pressed - paused.*false.*stopped.*false' "$LOG" | cut -d: -f1)
final=$(grep -nFm1 'Workout charts opened; mail enabled: true' "$LOG" | cut -d: -f1)
dispatch=$(grep -nFm1 "$worker_log" "$LOG" | cut -d: -f1)
test "$idle" -lt "$start"
test "$start" -lt "$live"
test "$live" -lt "$paused"
test "$paused" -lt "$stop"
test "$stop" -lt "$final"
test "$final" -lt "$dispatch"
for firewall in iptables ip6tables; do
  adb shell "$firewall -C OUTPUT -m owner --uid-owner $app_uid ! -o lo -j REJECT"
done
adb exec-out screencap -p > "$EVIDENCE/stopped_charts.png"
printf 'PASS: manual Charts before Start, live and paused never dispatch; final Charts after Stop starts exactly one normal email worker; IPv4/IPv6 egress blocked\n' | tee "$EVIDENCE/results.txt"
