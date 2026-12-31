#!/usr/bin/env bash
# HarfBuzz of Qt 5.15.2 for iOS with qt-patches/ios/5.15.2/harfbuzz-aat-trak.patch (QTBUG-88495).
# Only hb-coretext.o is compiled again; every other object stays the one of the Qt package.
#   QT_IOS_DIR=<Qt 5.15.2 for iOS> HARFBUZZ_SOURCE_DIR=<qtbase 5.15.2>/src/3rdparty/harfbuzz-ng tools/build_qtharfbuzz_ios.sh
# QT_IOS_DIR must hold the libqtharfbuzz.a of the package, HARFBUZZ_SOURCE_DIR the source without the patch.
set -euo pipefail

if [[ "${OSTYPE:-}" != darwin* ]]; then
    echo "This script must run on macOS" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH_DIR="$(cd "$SCRIPT_DIR/.." && pwd)/qt-patches/ios/5.15.2"

QT_IOS_DIR="${QT_IOS_DIR:-/Users/cagnulein/Qt/5.15.2/ios}"
HARFBUZZ_SOURCE_DIR="${HARFBUZZ_SOURCE_DIR:-/tmp/qtbase-source-5.15.2/src/3rdparty/harfbuzz-ng}"
OUTPUT_DIR="${OUTPUT_DIR:-$PATCH_DIR/binary}"
PACKAGE_LIB="$QT_IOS_DIR/lib/libqtharfbuzz.a"
BUILD_DIR="$(mktemp -d /tmp/qz-harfbuzz-build.XXXXXX)"

for file in "$PACKAGE_LIB" "$HARFBUZZ_SOURCE_DIR/src/hb-coretext.cc" "$HARFBUZZ_SOURCE_DIR/config.h"; do
    if [[ ! -f "$file" ]]; then
        echo "Not found: $file" >&2
        exit 1
    fi
done

# The patch goes onto copies: the headers beside them are found through the include path
mkdir "$BUILD_DIR/src"
cp "$HARFBUZZ_SOURCE_DIR/src/hb-coretext.cc" "$HARFBUZZ_SOURCE_DIR/src/hb-coretext.h" "$BUILD_DIR/src/"
patch -p5 -d "$BUILD_DIR/src" < "$PATCH_DIR/harfbuzz-aat-trak.patch"

# The defines of harfbuzz-ng.pro for Apple platforms
DEFINES=(-DHAVE_CONFIG_H -DHB_NO_UNICODE_FUNCS -DHB_DISABLE_DEPRECATED -DHB_NDEBUG -DHB_EXTERN=
         -DHAVE_ATEXIT -DHAVE_PTHREAD -DHAVE_SCHED_H -DHAVE_SCHED_YIELD -DHAVE_OT -DHAVE_CORETEXT
         -DQT_NO_VERSION_TAGGING -DQT_NO_DEBUG)

replace_object() { # <architecture> <SDK> <target>
    local dir="$BUILD_DIR/$1"
    mkdir "$dir"
    xcrun --sdk "$2" clang++ -c -target "$3" -isysroot "$(xcrun --sdk "$2" --show-sdk-path)" \
        -Os -std=gnu++11 -stdlib=libc++ -fPIC -fno-exceptions -fno-rtti \
        -fvisibility=hidden -fvisibility-inlines-hidden -w "${DEFINES[@]}" \
        -I "$BUILD_DIR/src" -I "$HARFBUZZ_SOURCE_DIR" -I "$HARFBUZZ_SOURCE_DIR/src" \
        -I "$HARFBUZZ_SOURCE_DIR/include" -I "$QT_IOS_DIR/include" -I "$QT_IOS_DIR/include/QtCore" \
        -I "$QT_IOS_DIR/mkspecs/macx-ios-clang" \
        "$BUILD_DIR/src/hb-coretext.cc" -o "$dir/hb-coretext.o"
    xcrun lipo "$PACKAGE_LIB" -thin "$1" -output "$dir/libqtharfbuzz.a"
    xcrun ar -r "$dir/libqtharfbuzz.a" "$dir/hb-coretext.o"
    xcrun ranlib "$dir/libqtharfbuzz.a"
}

replace_object arm64 iphoneos arm64-apple-ios15.0
replace_object x86_64 iphonesimulator x86_64-apple-ios15.0-simulator

mkdir -p "$OUTPUT_DIR"
xcrun lipo -create "$BUILD_DIR/x86_64/libqtharfbuzz.a" "$BUILD_DIR/arm64/libqtharfbuzz.a" \
    -output "$OUTPUT_DIR/libqtharfbuzz.a"
echo "Created $OUTPUT_DIR/libqtharfbuzz.a"
