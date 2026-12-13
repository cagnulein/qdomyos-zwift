#!/usr/bin/env bash
# Training program import ("Other folders") of the installed debug APK: a program picked from the
# training folder itself must not be deleted (issue 5841), a file with the same name must not
# replace it. Runs the debug-only TrainingImportTestInstrumentation; no QZ UI is started.
set -euo pipefail
package=org.cagnulen.qdomyoszwift
evidence=training_import_evidence
mkdir -p "$evidence"
adb shell am instrument -w -r "$package/.TrainingImportTestInstrumentation" \
    | tee "$evidence/instrumentation.txt"
grep -Fq 'INSTRUMENTATION_RESULT: qz_training_import=PASS' "$evidence/instrumentation.txt"
grep -Fq 'INSTRUMENTATION_CODE: -1' "$evidence/instrumentation.txt"
echo "Training program import regression passed"
