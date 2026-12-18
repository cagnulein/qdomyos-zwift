#!/usr/bin/env bash
# Rebuild the release QPA archive from the installed Qt 5.15.2 SDK.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_IOS_DIR="${1:?Pass the installed Qt iOS SDK path}"
PATCH_DIR="$ROOT/qt-patches/ios/5.15.2"
DUO_PATCH=qt-ios-simulator-duo-scene.patch
QTBASE_COMMIT=40143c189b7c1bf3c2058b77d00ea5c4e3be8b28
test -x "$QT_IOS_DIR/bin/qmake"
test -f "$QT_IOS_DIR/plugins/platforms/libqios.a"

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/qz-duo-qios.XXXXXX")"
trap 'rm -rf "$WORK_DIR"' EXIT
QTBASE="$WORK_DIR/qtbase"
git clone --depth 1 --branch v5.15.2 --filter=blob:none --sparse \
    https://github.com/qt/qtbase.git "$QTBASE"
test "$(git -C "$QTBASE" rev-parse HEAD)" = "$QTBASE_COMMIT"
git -C "$QTBASE" sparse-checkout set src/plugins/platforms/ios

if [[ -f "$PATCH_DIR/series" ]]; then
    while IFS= read -r patch || [[ -n "$patch" ]]; do
        case "$patch" in ''|'#'*) continue ;; esac
        git -C "$QTBASE" apply -p1 "$PATCH_DIR/$patch"
    done < "$PATCH_DIR/series"
else
    git -C "$QTBASE" apply -p1 "$PATCH_DIR/qios-uiscene.patch"
fi
git -C "$QTBASE" apply --check "$PATCH_DIR/$DUO_PATCH"
git -C "$QTBASE" apply -p1 "$PATCH_DIR/$DUO_PATCH"
git hash-object "$PATCH_DIR/$DUO_PATCH"

QT_IOS_DIR="$QT_IOS_DIR" QTBASE_SOURCE_DIR="$QTBASE" \
    BUILD_CONFIG=release OUTPUT_DIR="$WORK_DIR" \
    bash "$ROOT/tools/build_qios_uiscene.sh"

ARCHIVE="$WORK_DIR/libqios.a"
architectures="$(xcrun lipo -archs "$ARCHIVE")"
echo "Duo QPA archive architectures: $architectures"
for arch in arm64 x86_64; do
    if [[ " $architectures " != *" $arch "* ]]; then
        echo "Missing $arch slice in $ARCHIVE" >&2
        exit 1
    fi
    platform=IOS
    if [[ "$arch" == x86_64 ]]; then
        platform=IOSSIMULATOR
    fi
    mkdir "$WORK_DIR/$arch"
    (
        cd "$WORK_DIR/$arch"
        xcrun lipo "$ARCHIVE" -thin "$arch" -output libqios.a
        xcrun ar -x libqios.a qiosscreen.o qioswindow.o
        for object in qiosscreen.o qioswindow.o; do
            xcrun vtool -show-build "$object" > "$object.platform"
            grep -Eq "platform[[:space:]]+$platform([[:space:]]|$)" "$object.platform"
            xcrun strings "$object" > "$object.strings"
        done
        grep -Fq 'QZ Duo QPA screen:' qiosscreen.o.strings
        grep -Fq 'QZ Duo QPA window:' qioswindow.o.strings
    )
    echo "Verified Duo QPA: $arch $platform"
done

install -m 644 "$ARCHIVE" "$QT_IOS_DIR/plugins/platforms/libqios.a"
shasum -a 256 "$QT_IOS_DIR/plugins/platforms/libqios.a"
