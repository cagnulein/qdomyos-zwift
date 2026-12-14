#!/usr/bin/env bash
set -euo pipefail

package=org.cagnulen.qdomyoszwift
activity="$package/$package.CustomQtActivity"
sha=$(cat apk-debug/peloton-replay-sha.txt)
checkout=$(git rev-parse HEAD)
if [[ "$sha" != "$checkout" ]]; then
    echo "Artifact SHA $sha differs from checkout $checkout"
    exit 1
fi
adb shell am force-stop "$package"
adb logcat -c
adb logcat -v threadtime > peloton-cadence-full-logcat.txt &
logcat_pid=$!
trap 'kill "$logcat_pid" 2>/dev/null || true' EXIT
adb shell am start -W -n "$activity" --ez qz_peloton_cadence_ci true
for attempt in $(seq 1 60); do
    adb logcat -d -s QZPelotonV1CI:I > peloton-cadence-ci.log
    if grep -Fq 'FAIL ' peloton-cadence-ci.log; then
        cat peloton-cadence-ci.log
        exit 1
    fi
    if grep -Fq "PASS sha=$sha" peloton-cadence-ci.log; then
        cat peloton-cadence-ci.log
        grep -Fq 'JAVA_ENTRY' peloton-cadence-ci.log
        grep -Fq 'NATIVE_ENTRY' peloton-cadence-ci.log
        grep -Fq 'CORE_READY' peloton-cadence-ci.log
        grep -Fq 'JNI_READY' peloton-cadence-ci.log
        grep -Fq 'REPLAY_OK samples=85' peloton-cadence-ci.log
        grep -Fq 'TIMER_OK' peloton-cadence-ci.log
        adb shell am force-stop "$package"
        exit 0
    fi
    sleep 2
done
cat peloton-cadence-ci.log
kill "$logcat_pid" 2>/dev/null || true
wait "$logcat_pid" 2>/dev/null || true
# Keep the first startup failure, even if later system messages fill the buffer.
grep -F -e QZPelotonV1CI -e AndroidRuntime -e UnsatisfiedLinkError -e QtLoader -e QtActivity -e 'dlopen failed' peloton-cadence-full-logcat.txt || true
echo "No matching PASS for $sha"
exit 1
