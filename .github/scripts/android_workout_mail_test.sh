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
# The fake bike produces zero speed without pedaling telemetry. The normal
# Continuous Moving setting lets the real training-program timer advance in
# that case; it still respects pause and must finish the genuine 25s XML.
cat > "$EVIDENCE/qz.conf" <<'EOF'
[General]
applewatch_fakedevice=true
bluetooth_lastdevice_name=Fake
skipLocationServicesDialog=true
ui_modern_new_install_checked=true
ui_modern=false
app_language=en
pause_on_start=true
continuous_moving=true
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

# Check the production startup settings log, not just the written fixture.
wait_after '"continuous_moving".*true' 0
wait_after '"trainprogram_stop_at_end".*true' 0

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
# On Android 14+ the default Documents/QZ folder is scoped storage. An
# adb-pushed XML there can be invisible to QZ despite a visible directory,
# and run-as does not have the live app's external-storage mount. Use the
# same real system file picker a user would use to import a downloaded XML.
adb shell mkdir -p /sdcard/Download
adb push "$EVIDENCE/000QzMailAuto.xml" /sdcard/Download/000QzMailAuto.xml
adb shell ls -l /sdcard/Download/000QzMailAuto.xml > "$EVIDENCE/training-fixture.txt"
adb shell am broadcast -a android.intent.action.MEDIA_SCANNER_SCAN_FILE \
  -d file:///sdcard/Download/000QzMailAuto.xml || true
before_auto=$(wc -l < "$LOG")
press ◄=Open_Train_Program tap:Open_Train_Program
sleep 5
adb exec-out screencap -p > "$EVIDENCE/training_folder_list.png"
test "$(adb shell wm size | tail -n 1 | tr -d '\r' | awk '{print $NF}')" = 1440x2560
# The classic Qt accessibility tree can be stale on this page. The Other
# folders button is visibly at bottom-left on the fixed Nexus 6 profile.
echo "UI tap: Other folders (normal Android document import)"
adb shell input tap 350 2390
sleep 3

# Interact with DocumentsUI/chooser using its native accessibility hierarchy,
# retaining the XML and screenshots from each decision for failed runs.
selected=false
for ((i=1; i<=15; i++)); do
  xml="$EVIDENCE/training-picker-$i.xml"
  adb exec-out screencap -p > "$EVIDENCE/training-picker-$i.png"
  adb shell rm -f /data/local/tmp/qz-training-picker.xml
  if ! timeout 15 adb shell uiautomator dump /data/local/tmp/qz-training-picker.xml; then
    sleep 2
    continue
  fi
  adb exec-out cat /data/local/tmp/qz-training-picker.xml > "$xml"
  action=$(python3 - "$xml" <<'PY'
import re
import sys
import xml.etree.ElementTree as ET

root = ET.parse(sys.argv[1]).getroot()
parents = {child: parent for parent in root.iter() for child in parent}
# A file name is allowed even if its TextView is not itself clickable;
# for navigation and chooser items require a clickable node/ancestor so a
# toolbar heading such as "Downloads" is not mistaken for a selectable root.
for label in ("000QzMailAuto.xml", "Just once", "Only this time", "Files",
              "Downloads", "Show roots", "Show navigation drawer",
              "Open navigation drawer"):
    for node in root.iter("node"):
        if (node.get("text") != label and node.get("content-desc") != label):
            continue
        if node.get("enabled") != "true":
            continue
        parent = node
        while parent is not None and parent.get("clickable") != "true":
            parent = parents.get(parent)
        if parent is None and label != "000QzMailAuto.xml":
            continue
        match = re.fullmatch(r"\[(\d+),(\d+)\]\[(\d+),(\d+)\]", node.get("bounds", ""))
        if match:
            left, top, right, bottom = map(int, match.groups())
            if right > left and bottom > top:
                print(f"{(left+right)//2} {(top+bottom)//2} {label}")
                sys.exit(0)
PY
  )
  if [ -z "$action" ]; then
    sleep 2
    continue
  fi
  read -r x y label <<< "$action"
  echo "Android picker tap: $label"
  adb shell input tap "$x" "$y"
  if [ "$label" = 000QzMailAuto.xml ]; then
    selected=true
    break
  fi
  sleep 2
done
test "$selected" = true
# The actual app copies the normal document URI into its training folder and
# loads the XML, returning to Home without autostart. Confirm that import,
# then reopen the real preview and select Start Workout explicitly.
wait_after 'trainprogram_open_clicked.*000QzMailAuto' "$before_auto"
press see:Start
if tail -n "+$((before_auto + 1))" "$LOG" | grep -E 'Start pressed|trainprogram_autostart_requested'; then
  echo "Unexpected start during document import"
  exit 1
fi
before_preview=$(wc -l < "$LOG")
press ◄=Open_Train_Program tap:Open_Train_Program
sleep 5
# Search by the unique imported name instead of scrolling past bundled
# folders. These are real touches/typing on the visible classic UI.
adb shell input tap 310 310
adb shell input text 000QzMailAuto
sleep 5
adb exec-out screencap -p > "$EVIDENCE/training_search_results.png"
adb shell input tap 500 510
wait_after 'trainprogram_preview.*000QzMailAuto' "$before_preview"
sleep 5
adb exec-out screencap -p > "$EVIDENCE/training_preview.png"
before_start_workout=$(wc -l < "$LOG")
press tap:Start_Workout
wait_after 'trainprogram_open_clicked.*000QzMailAuto' "$before_start_workout"
wait_after 'duration = 00:00:25.*resistance = 5' "$before_start_workout"
wait_after 'trainprogram_autostart_requested' "$before_start_workout"
wait_after 'Start pressed - paused.*stopped.*true' "$before_start_workout"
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
