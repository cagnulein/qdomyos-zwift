#!/usr/bin/env bash
set -euo pipefail

arch=${1:?SDK architecture required}
sha256=${2:?SDK SHA-256 required}
test "$(uname -m)" = "$arch"

asset="qt5-macos-$arch.tar.zst"
release="https://github.com/cagnulein/qdomyos-zwift/releases/download/qt5-macos-sdk-5.15.19-r1"
sdk_parent=$(mktemp -d "$RUNNER_TEMP/qz-qt5-sdk.XXXXXX")
cd "$sdk_parent"
curl --fail --silent --show-error --location --retry 3 "$release/$asset" --output "$asset"
printf '%s  %s\n' "$sha256" "$asset" | shasum -a 256 -c -
python3 "$GITHUB_WORKSPACE/.github/scripts/macos-qt5-sdk/archive.py" extract "$asset" "$sdk_parent"

sdk=$(cd qt5-macos && pwd -P)
"$sdk/bin/qmake" -v
test "$("$sdk/bin/qmake" -query QT_VERSION)" = "$QT_MAC_VERSION"
test "$("$sdk/bin/qmake" -query QT_INSTALL_PREFIX)" = "$sdk"
test -x "$sdk/bin/macdeployqt"
lipo "$sdk/lib/QtCore.framework/QtCore" -verify_arch "$arch"
printf 'QT_ROOT_DIR=%s\n' "$sdk" >> "$GITHUB_ENV"
printf '%s\n' "$sdk/bin" >> "$GITHUB_PATH"
