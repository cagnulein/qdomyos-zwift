#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: bash $0 /path/to/Qt/5.15.2/ios" >&2
    exit 2
fi

qt_dir="$(cd "$1" && pwd)"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
patch_dir="$root/qt-patches/ios/5.15.2/qtconnectivity/src/bluetooth/osx"
archive="$qt_dir/lib/libQt5Bluetooth.a"
qmake="$qt_dir/bin/qmake"
[[ "$("$qmake" -query QT_VERSION)" == 5.15.2 && -f "$archive" ]]

work="$(mktemp -d "${TMPDIR:-/tmp}/qz-qtbluetooth.XXXXXX")"
trap 'rm -rf "$work"' EXIT

source="$work/qtconnectivity"
git clone --quiet --depth 1 --branch v5.15.2 https://github.com/qt/qtconnectivity.git "$source"
[[ "$(git -C "$source" rev-parse HEAD)" == ca6cc606d9fc0947ea6c27738a1ca8f12f3258ea ]]
cp "$patch_dir/osxbtcentralmanager.mm" "$patch_dir/osxbtgcdtimer.mm" "$source/src/bluetooth/osx/"

cd "$work"
cat > bluetooth-patch.pro <<'QMAKE'
TEMPLATE = lib
TARGET = qz_qtbluetooth_patch
CONFIG += staticlib release
CONFIG -= debug debug_and_release
OBJECTS_DIR = $OUT_PWD/objects
QT = core-private bluetooth-private
DEFINES += QT_IOS_BLUETOOTH QT_BUILD_BLUETOOTH_LIB QT_NO_FOREACH
QMAKE_CXXFLAGS += -fno-objc-arc
BT_SOURCE = $$PWD/qtconnectivity/src/bluetooth
INCLUDEPATH += $$BT_SOURCE $$BT_SOURCE/osx
OBJECTIVE_SOURCES += $$BT_SOURCE/osx/osxbtcentralmanager.mm $$BT_SOURCE/osx/osxbtgcdtimer.mm
QMAKE_IOS_DEPLOYMENT_TARGET = 15.0
QMAKE_APPLE_DEVICE_ARCHS = arm64
QMAKE_APPLE_SIMULATOR_ARCHS =
QMAKE_MAC_SDK = iphoneos
QMAKE
"$qmake" -spec macx-ios-clang bluetooth-patch.pro CONFIG+=device CONFIG-=simulator CONFIG+=iphoneos
make -j"$(sysctl -n hw.ncpu)"

objects=(osxbtcentralmanager.o osxbtgcdtimer.o)
archs="$(xcrun lipo -archs "$archive")"
if [[ "$archs" == arm64 ]]; then
    cp "$archive" device.a
else
    xcrun lipo "$archive" -thin arm64 -output device.a
fi

# Check the member names before replacing them. Adding alongside the originals
# could cause the linker to silently select the unpatched implementation.
xcrun ar -t device.a > members.before
for object in "${objects[@]}"; do
    [[ "$(awk -v name="$object" '$0 == name { n++ } END { print n+0 }' members.before)" == 1 ]]
    [[ -s "objects/$object" ]]
done
xcrun ar -r device.a "objects/${objects[0]}" "objects/${objects[1]}"
xcrun ranlib device.a
xcrun ar -t device.a > members.after
cmp members.before members.after

if [[ "$archs" == arm64 ]]; then
    cp device.a rebuilt.a
else
    xcrun lipo "$archive" -replace arm64 device.a -output rebuilt.a
fi
[[ "$(xcrun lipo -archs rebuilt.a)" == "$archs" ]]
cp rebuilt.a "$archive"
echo "Rebuilt the iOS arm64 QtBluetooth central manager and GATT timer in $archive"
