#!/bin/bash
set -euo pipefail

LOG_PATH="${1:-ios-test/xcodebuild.log}"
mkdir -p "$(dirname "$LOG_PATH")"
ARCH="${QZ_IOS_SIMULATOR_ARCH:-x86_64}"
QT_ARGS=()
case "$ARCH" in
  x86_64) ;; # unchanged standard iOS simulator build
  arm64)
    QT_ROOT=/tmp/Qt-5.15.2/ios-simulator-arm64
    bash .github/scripts/verify_qt_ios_simulator_arm64.sh
    PROJECT=build-qdomyos-zwift-Qt_5_15_2_for_iOS-Debug/qdomyoszwift.xcodeproj/project.pbxproj
    # The Cloud scripts generate sources with the existing device SDK, then
    # rewrite the committed project to use that SDK. Only in this job, switch
    # every such library/header path to the separately built simulator SDK.
    python3 - "$PROJECT" "$QT_ROOT" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
for old in ("/private/tmp/Qt-5.15.2/ios/", "/tmp/Qt-5.15.2/ios/",
            "/Users/cagnulein/Qt/5.15.2/ios/"):
    s = s.replace(old, sys.argv[2] + "/")
for old in ('"/private/tmp/Qt-5.15.2/ios"', '"/tmp/Qt-5.15.2/ios"',
            '"/Users/cagnulein/Qt/5.15.2/ios"'):
    s = s.replace(old, '"' + sys.argv[2] + '"')
p.write_text(s)
PY
    QT_ARGS=("QZ_QT_ROOT=$QT_ROOT" "QT_LIBRARY_SUFFIX=")
    ;;
  *) echo "Unsupported simulator architecture: $ARCH" >&2; exit 1 ;;
esac

# Remove the WatchKit dependency that this CI setup cannot resolve for iOS builds.
python3 .github/scripts/ios_simulator_project.py \
  build-qdomyos-zwift-Qt_5_15_2_for_iOS-Debug/qdomyoszwift.xcodeproj/project.pbxproj

# TestFlight needs a signed device archive, which Fastlane builds separately.
if xcodebuild -project src/qdomyoszwift.xcodeproj -scheme qdomyoszwift -configuration Release \
  -sdk iphonesimulator -destination 'generic/platform=iOS Simulator' -derivedDataPath dd \
  ARCHS="$ARCH" ${QT_ARGS[@]+"${QT_ARGS[@]}"} ONLY_ACTIVE_ARCH=NO CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO \
  build > "$LOG_PATH" 2>&1; then
  grep -F "** BUILD" "$LOG_PATH"
else
  grep -F -e "error:" -e "** BUILD" "$LOG_PATH" | tail -n 50 || true
  exit 1
fi

if [[ "$ARCH" == arm64 ]]; then
  APP=dd/Build/Products/Release-iphonesimulator/qdomyoszwift.app
  EXE="$APP/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$APP/Info.plist")"
  test "$(xcrun lipo -archs "$EXE")" = arm64
  xcrun vtool -show-build "$EXE" | tee "$(dirname "$LOG_PATH")/duo-binary-platform.txt"
  grep -Eq 'platform[[:space:]]+IOSSIMULATOR([[:space:]]|$)' "$(dirname "$LOG_PATH")/duo-binary-platform.txt"
fi
