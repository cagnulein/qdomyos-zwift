#!/usr/bin/env bash
set -euo pipefail

sdk=$(cd "${1:?SDK directory required}" && pwd -P)
arch=${2:?Native architecture required}
repo=$(pwd -P)
scripts="$repo/.github/scripts"
support="$scripts/macos-qt5-sdk"
evidence="$repo/macos-sdk-evidence"
mkdir -p "$evidence"

test "$(uname -m)" = "$arch"
xcodebuild -version | tee "$evidence/xcode.log"
test "$("$sdk/bin/qmake" -query QT_VERSION)" = 5.15.19
test "$("$sdk/bin/qmake" -query QT_INSTALL_PREFIX)" = "$sdk"
for tool in moc uic rcc macdeployqt; do
  test -x "$sdk/bin/$tool"
done
test -d "$sdk/qml"
test -d "$sdk/include"
lipo "$sdk/lib/QtCore.framework/QtCore" -verify_arch "$arch"

python=$(command -v python3)
export MACOSX_DEPLOYMENT_TARGET=11.0
export PATH="$sdk/bin:/usr/bin:/bin:/usr/sbin:/sbin"
jobs=$(sysctl -n hw.logicalcpu)

cp qHttpServerBin/5.15.2/headers/* src/qthttpserver/src/3rdparty/http-parser/
(
  cd src/qthttpserver
  qmake "QMAKE_APPLE_DEVICE_ARCHS=$arch"
  make -j"$jobs"
  make install
)
lipo "$sdk/lib/QtHttpServer.framework/Versions/5/QtHttpServer" -verify_arch "$arch"

# Match the nightly trial build without packaging CI credentials in the probe DMG.
for macro in STRAVA_SECRET_KEY PELOTON_SECRET_KEY SMTP_USERNAME SMTP_PASSWORD SMTP_SERVER INTERVALSICU_CLIENT_ID INTERVALSICU_CLIENT_SECRET; do
  printf '#define %s ""\n' "$macro"
done > src/secret.h
printf '#define LICENSE\n' >> src/secret.h
touch src/inner_templates/googlemaps/cesium-key.js

app="$repo/src/qdomyos-zwift.app"
(
  cd src
  qmake qdomyos-zwift.pro "QMAKE_APPLE_DEVICE_ARCHS=$arch" "QMAKE_RPATHDIR+=$sdk/lib" \
    'CONFIG-=debug' 'CONFIG+=release' 'CONFIG-=static'
  make -j"$jobs"
  lipo "$app/Contents/MacOS/qdomyos-zwift" -verify_arch "$arch"
  otool -L "$app/Contents/MacOS/qdomyos-zwift" | tee "$evidence/qz-linkage.log"
  grep -Fq 'QtHttpServer.framework/Versions/5/QtHttpServer' "$evidence/qz-linkage.log"
  macdeployqt qdomyos-zwift.app -qmldir="$repo/src" "-libpath=$sdk/lib" -verbose=2
)

probe=$(mktemp -d)
trap 'rm -rf "$probe"' EXIT
(
  cd "$probe"
  cp "$support/probe.cpp" .
  printf '%s\n' 'QT += core bluetooth network multimedia' 'CONFIG -= app_bundle' \
    'TARGET = qt-sdk-probe' 'SOURCES += probe.cpp' > probe.pro
  qmake probe.pro "QMAKE_APPLE_DEVICE_ARCHS=$arch"
  make -j"$jobs"
  cp qt-sdk-probe "$app/Contents/MacOS/"
)

"$python" "$support/check_bundle.py" "$app" "$sdk"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict --verbose=2 "$app"
dmg="$repo/qz-sdk-validation.dmg"
bash "$scripts/macos_hdiutil_create_with_retry.sh" \
  hdiutil create -srcfolder "$app" -volname 'QZ SDK Validation' -format UDZO -ov "$dmg"
codesign --sign - "$dmg"
codesign --verify --verbose=2 "$dmg" 2>&1 | tee "$evidence/dmg-signature.log"

# Remove the extracted SDK from its original location before starting the image.
export PATH="${PATH#"$sdk/bin:"}"
moved_sdk="$sdk-before-smoke"
mv "$sdk" "$moved_sdk"
trap 'mv "$moved_sdk" "$sdk"; rm -rf "$probe"' EXIT
QZ_TEST_QT_SDK_BACKENDS=1 bash "$scripts/macos_intel_dmg_smoke_test.sh" "$dmg" "$evidence" "$arch"
