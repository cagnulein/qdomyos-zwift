#!/usr/bin/env bash
set -euo pipefail
PREFIX=/tmp/Qt-5.15.2/ios-simulator-arm64
test "$("$PREFIX/bin/qmake" -query QT_VERSION)" = 5.15.2
for archive in lib/libQt5Core.a lib/libQt5Gui.a lib/libQt5Qml.a \
  lib/libQt5Quick.a lib/libQt5Bluetooth.a lib/libQt5HttpServer.a \
  plugins/platforms/libqios.a; do
  path="$PREFIX/$archive"
  test -s "$path"
  test "$(xcrun lipo -archs "$path")" = arm64
  echo "ARM64: $archive"
done
# lipo alone cannot distinguish arm64 iphoneos from arm64 iphonesimulator.
# Check the Mach-O build version of a representative object from QtCore.
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$TMP"
ARCHIVE="$PREFIX/lib/libQt5Core.a"
MEMBER="$(ar -t "$ARCHIVE" | awk '/\.o$/ && !found {print; found=1}')"
test -n "$MEMBER"
ar -x "$ARCHIVE" "$MEMBER"
xcrun vtool -show-build "$MEMBER" | tee platform.txt
grep -Eq 'platform[[:space:]]+IOSSIMULATOR([[:space:]]|$)' platform.txt
