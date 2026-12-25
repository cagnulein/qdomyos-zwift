#!/bin/bash
# Replace only the two lifecycle-related objects, preserving the other QZ Qt patches.
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: bash $0 /path/to/Qt/5.15.2/ios [all|device|simulator]" >&2
    exit 2
fi
qt_dir="$(cd "$1" && pwd)"
platform="${2:-all}"
case "$platform" in all|device|simulator) ;; *) exit 2 ;; esac
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
patch_dir="$root/qt-patches/ios/5.15.2/qtconnectivity/src/bluetooth/osx"
qmake="$qt_dir/bin/qmake"
[[ "$("$qmake" -query QT_VERSION)" == 5.15.2 ]]
[[ -f "$qt_dir/lib/libQt5Bluetooth.a" ]]
work="$(mktemp -d "${TMPDIR:-/tmp}/qz-qtbluetooth.XXXXXX")"
trap 'rm -rf "$work"' EXIT
source_dir="$work/qtconnectivity"
git clone --quiet --depth 1 --branch v5.15.2 https://github.com/qt/qtconnectivity.git "$source_dir"
[[ "$(git -C "$source_dir" rev-parse HEAD)" == ca6cc606d9fc0947ea6c27738a1ca8f12f3258ea ]]
cp "$patch_dir/osxbtcentralmanager.mm" "$patch_dir/osxbtgcdtimer.mm" "$patch_dir/qzgattregistry_p.h" "$source_dir/src/bluetooth/osx/"

for config in release debug; do
    archive="$qt_dir/lib/libQt5Bluetooth.a"
    [[ "$config" == release ]] || archive="$qt_dir/lib/libQt5Bluetooth_debug.a"
    # Some Qt distributions provide only the release archive for both app configs.
    [[ -f "$archive" ]] || continue
    for target in device simulator; do
        [[ "$platform" == all || "$platform" == "$target" ]] || continue
        arch=arm64
        sdk=iphoneos
        [[ "$target" == device ]] || { arch=x86_64; sdk=iphonesimulator; }
        archs="$(xcrun lipo -archs "$archive")"
        case " $archs " in *" $arch "*) ;; *) echo "ERROR: $archive has no $target $arch slice" >&2; exit 1 ;; esac
        device_arch=
        simulator_arch=
        if [[ "$target" == device ]]; then device_arch=arm64; else simulator_arch=x86_64; fi
        build="$work/$config-$target"
        mkdir -p "$build"
        cd "$build"
        cat > bluetooth-patch.pro <<QMAKE
TEMPLATE = lib
TARGET = qz_qtbluetooth_patch
CONFIG -= debug release debug_and_release
# The Qt central manager uses return type deduction. Keep this at C++14 or later.
CONFIG += staticlib $config c++14
OBJECTS_DIR = objects
QT = core-private bluetooth-private
DEFINES += QT_IOS_BLUETOOTH QT_BUILD_BLUETOOTH_LIB QT_NO_FOREACH
QMAKE_CXXFLAGS += -fno-objc-arc
BT_SOURCE = $source_dir/src/bluetooth
INCLUDEPATH += \$\$BT_SOURCE \$\$BT_SOURCE/osx
OBJECTIVE_SOURCES += \$\$BT_SOURCE/osx/osxbtcentralmanager.mm \$\$BT_SOURCE/osx/osxbtgcdtimer.mm
QMAKE_IOS_DEPLOYMENT_TARGET = 15.0
QMAKE_APPLE_DEVICE_ARCHS = $device_arch
QMAKE_APPLE_SIMULATOR_ARCHS = $simulator_arch
QMAKE_MAC_SDK = $sdk
QMAKE
        if [[ "$target" == device ]]; then
            "$qmake" -spec macx-ios-clang bluetooth-patch.pro CONFIG-=debug CONFIG-=release "CONFIG+=$config" CONFIG+=device CONFIG-=simulator CONFIG+=iphoneos QMAKE_APPLE_DEVICE_ARCHS=arm64
        else
            "$qmake" -spec macx-ios-clang bluetooth-patch.pro CONFIG-=debug CONFIG-=release "CONFIG+=$config" CONFIG+=simulator CONFIG-=device CONFIG+=iphonesimulator QMAKE_APPLE_SIMULATOR_ARCHS=x86_64
        fi
        make -j"$(sysctl -n hw.ncpu)"
        if [[ "$archs" == "$arch" ]]; then
            cp "$archive" slice.a
        else
            xcrun lipo "$archive" -thin "$arch" -output slice.a
        fi
        xcrun ar -t slice.a > members.before
        for object in osxbtcentralmanager.o osxbtgcdtimer.o; do
            [[ "$(awk -v name="$object" '$0 == name { n++ } END { print n+0 }' members.before)" == 1 ]]
            # qmake uses config-specific object subdirectories in some Qt packages.
            object_path="$(find objects -name "$object" -type f)"
            [[ -f "$object_path" ]]
            xcrun ar -r slice.a "$object_path"
        done
        xcrun ranlib slice.a
        xcrun ar -t slice.a > members.after
        cmp members.before members.after
        xcrun strings slice.a > strings.txt
        grep -Fq 'QZ-GATT-SESSION-v2 backend active' strings.txt
        if [[ "$archs" == "$arch" ]]; then
            cp slice.a rebuilt.a
        else
            xcrun lipo "$archive" -replace "$arch" slice.a -output rebuilt.a
        fi
        [[ "$(xcrun lipo -archs rebuilt.a)" == "$archs" ]]
        cp rebuilt.a "$archive"
        echo "QZ-GATT-SESSION-v2 verified in $archive ($config $target $arch)"
    done
done
