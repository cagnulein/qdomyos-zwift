#!/usr/bin/env bash
# Profile and settings import (document picker) of the installed debug APK: a file picked from the
# QZ folder itself must not be deleted, a file with other content still replaces the old one.
# Runs the debug-only ProfileImportTestInstrumentation; no QZ UI is started.
set -euo pipefail
package=org.cagnulen.qdomyoszwift
evidence=profile_import_evidence
mkdir -p "$evidence"
adb shell am instrument -w -r "$package/.ProfileImportTestInstrumentation" \
    | tee "$evidence/instrumentation.txt"
grep -Fq 'INSTRUMENTATION_RESULT: qz_profile_import=PASS' "$evidence/instrumentation.txt"
grep -Fq 'INSTRUMENTATION_CODE: -1' "$evidence/instrumentation.txt"
echo "Profile and settings import regression passed"
