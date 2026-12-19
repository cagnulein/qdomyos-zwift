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
trainprogram_stop_at_end=true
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
if awk -v stop="$stop" 'NR < stop' "$LOG" | grep -E 'Workout mail chart image received|Workout email worker started|trying to send email #'; then
  echo "Unexpected dispatch before manual Stop"
  exit 1
fi
adb exec-out screencap -p > "$EVIDENCE/stopped_charts.png"

# Opening the same Charts page again from the menu after Stop must not dispatch
# or even produce mail images (the workout is stopped but this is not a summary).
after_manual_stop=$(wc -l < "$LOG")
adb shell input keyevent KEYCODE_BACK
press see:Start
press ◄=Charts tap:Charts
wait_after 'Workout charts opened; mail enabled: false' "$after_manual_stop"
wait_after 'chartjs/chart\\.htm' "$after_manual_stop"
sleep 13
if tail -n "+$((after_manual_stop + 1))" "$LOG" | grep -E 'Workout mail chart image received|Workout email worker started|trying to send email #'; then
  echo "Unexpected dispatch after reopening manual Charts after Stop"
  exit 1
fi
test "$(grep -Fc "$worker_log" "$LOG")" -eq 1
adb exec-out screencap -p > "$EVIDENCE/manual_charts_4.png"
adb shell input keyevent KEYCODE_BACK
press see:Start

# Second real workout in the SAME app process: import a short local bike
# program via the normal training folder, then use the real program screen.
# Its timer must expire and call StopFromTrainProgram; do not press Stop.
cat > "$EVIDENCE/000QzMailAuto.xml" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<rows>
  <row duration="00:00:25" resistance="5"/>
</rows>
EOF
# The default training library puts all folders before files; a root-level
# fixture would be below the scroll area even with a name beginning with 000.
# Use an ordinary first-sorted folder so both taps are visible in the list.
training=/storage/emulated/0/Documents/QZ/training
fixture_dir="$training/000MailRegression"
# Android scoped storage can show a shell-created folder while hiding its
# non-media XML from QZ. Create the fixture with QZ's own UID instead of
# adb-pushing directly into shared storage, and prove that UID can read it.
adb push "$EVIDENCE/000QzMailAuto.xml" /data/local/tmp/000QzMailAuto.xml
adb shell "run-as $PKG mkdir -p '$fixture_dir'"
adb shell "run-as $PKG cp /data/local/tmp/000QzMailAuto.xml '$fixture_dir/000QzMailAuto.xml'"
adb shell "run-as $PKG ls -l '$fixture_dir'" > "$EVIDENCE/training-fixture.txt"
adb exec-out run-as "$PKG" cat "$fixture_dir/000QzMailAuto.xml" > "$EVIDENCE/training-fixture-readback.xml"
cmp "$EVIDENCE/000QzMailAuto.xml" "$EVIDENCE/training-fixture-readback.xml"
echo "Training fixture read back successfully as QZ UID $app_uid" | tee -a "$EVIDENCE/training-fixture.txt"
before_auto=$(wc -l < "$LOG")
# Qt's accessibility tree for this classic list can remain stale ("No
# workouts here") even when the screenshots show all the rows. Use actual
# touches on the first row of the CI's fixed portrait Nexus 6 profile.
# The unique folder sorts first and contains exactly one file; also require the
# production preview log to prove that the correct file was selected.
press ◄=Open_Train_Program tap:Open_Train_Program
sleep 10
adb exec-out screencap -p > "$EVIDENCE/training_folder_list.png"
test "$(adb shell wm size | tail -n 1 | tr -d '\r' | awk '{print $NF}')" = 1440x2560
echo "UI tap: first training folder (000MailRegression)"
adb shell input tap 500 530
sleep 10
adb exec-out screencap -p > "$EVIDENCE/training_file_list.png"
echo "UI tap: first workout (000QzMailAuto)"
adb shell input tap 500 530
wait_after 'trainprogram_preview.*000QzMailAuto' "$before_auto"
sleep 5
adb exec-out screencap -p > "$EVIDENCE/training_preview.png"
press tap:Start_Workout
wait_after 'trainprogram_open_clicked.*000QzMailAuto' "$before_auto"
wait_after 'trainprogram_autostart_requested' "$before_auto"
wait_after 'Start pressed - paused.*stopped.*true' "$before_auto"
wait_after 'trainprogram ends!' "$before_auto"
wait_after 'Training program completed - stopping app' "$before_auto"
wait_after 'Stop pressed - paused.*false.*stopped.*false' "$before_auto"
wait_after 'Workout charts opened; mail enabled: true' "$before_auto"
wait_after 'chartjs/chart\\.htm' "$before_auto"
wait_after 'Workout mail chart image received' "$before_auto"
wait_after "$worker_log" "$before_auto"
sleep 15

# Check order and negative assertions against this session's log interval, not
# previous successful workout lines. A new Start must reset the duplicate gate.
line_after() {
  local pattern=$1 after=$2
  awk -v after="$after" -v pattern="$pattern" 'NR > after && $0 ~ pattern { print NR; found=1; exit } END { if (!found) exit 1 }' "$LOG"
}
auto_start=$(line_after 'Start pressed - paused.*stopped.*true' "$before_auto")
program_end=$(line_after 'trainprogram ends!' "$before_auto")
auto_callback=$(line_after 'Training program completed - stopping app' "$before_auto")
auto_stop=$(line_after 'Stop pressed - paused.*false.*stopped.*false' "$before_auto")
auto_final=$(line_after 'Workout charts opened; mail enabled: true' "$before_auto")
auto_image=$(line_after 'Workout mail chart image received' "$before_auto")
auto_dispatch=$(line_after "$worker_log" "$before_auto")
test "$auto_start" -lt "$program_end"
test "$program_end" -lt "$auto_callback"
test "$auto_callback" -lt "$auto_stop"
test "$auto_stop" -lt "$auto_final"
test "$auto_final" -lt "$auto_image"
test "$auto_image" -lt "$auto_dispatch"
if awk -v after="$after_manual_stop" -v stop="$auto_stop" 'NR > after && NR < stop' "$LOG" | grep -E 'Workout mail chart image received|Workout email worker started|trying to send email #'; then
  echo "Unexpected dispatch before automatic Stop"
  exit 1
fi
test "$(grep -Fc 'Workout charts opened; mail enabled: false' "$LOG")" -eq 4
test "$(grep -Fc 'Workout charts opened; mail enabled: true' "$LOG")" -eq 2
test "$(grep -Fc "$worker_log" "$LOG")" -eq 2
test "$(grep -Ec 'Stop pressed - paused.*false.*stopped.*false' "$LOG")" -eq 2
test "$(adb shell pidof "$PKG" | tr -d '\r' | awk '{print $1}')" = "$pid"
adb exec-out screencap -p > "$EVIDENCE/automatic_stop_charts.png"

for firewall in iptables ip6tables; do
  adb shell "$firewall -C OUTPUT -m owner --uid-owner $app_uid ! -o lo -j REJECT"
done
printf 'PASS: four manual Charts before Start, live, paused and after Stop never dispatch; manual Stop and natural program completion in consecutive workouts start exactly one normal email worker each; IPv4/IPv6 egress blocked\n' | tee "$EVIDENCE/results.txt"
