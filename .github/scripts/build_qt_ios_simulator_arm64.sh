#!/usr/bin/env bash
# Build the Qt 5.15.2 iOS SDK for the *native simulator*, never for iphoneos.
# This SDK is isolated from the device/TestFlight and x86_64 simulator builds.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PREFIX=/tmp/Qt-5.15.2/ios-simulator-arm64
WORK="$RUNNER_TEMP/qt-5.15.2-duo-source"
LOG="$ROOT/ios-test/qt-arm64"
JOBS="$(sysctl -n hw.ncpu)"
mkdir -p "$LOG" "$(dirname "$PREFIX")"
test "$(uname -m)" = arm64
xcodebuild -version
xcrun --sdk iphonesimulator --show-sdk-version

# The supermodule pins the individual Qt module revisions (including QtLocation's
# vendored Mapbox sources). Do not build unrelated modules such as QtWebEngine.
git clone --depth 1 --branch v5.15.2 https://github.com/qt/qt5.git "$WORK"
git -C "$WORK" submodule update --init --recursive --depth 1 --jobs 4 \
  qtbase qtdeclarative qtsvg qtimageformats qtgraphicaleffects \
  qtquickcontrols qtquickcontrols2 qtcharts qtconnectivity qtlocation \
  qtmultimedia qtnetworkauth qtwebsockets qtwebview qtspeech qtwebchannel

# Use the same source backports as the device QPA, not its precompiled archive.
PATCHES="$ROOT/qt-patches/ios/5.15.2"
git -C "$WORK/qtbase" apply --check "$PATCHES/qios-uiscene.patch"
git -C "$WORK/qtbase" apply "$PATCHES/qios-uiscene.patch"
# These are present on the VoiceOver branch; apply only if present in this checkout.
for patch in qtbase-743f4c7ca3-a11y-editable-text-traits.patch \
             qtbase-c5d381a592-a11y-text-last-character.patch \
             qtbase-b006d6d9de-a11y-layout-changed.patch \
             qtbase-qz-a11y-no-role-on-show.patch; do
  if [[ -f "$PATCHES/$patch" ]]; then
    git -C "$WORK/qtbase" apply "$PATCHES/$patch"
  fi
done

# Duo's active UIWindow scene changes size independently of UIScreen.bounds.
# Restrict this experimental QPA change to the native simulator SDK. The
# device/TestFlight archive and the normal simulator SDK remain untouched.
python3 - "$WORK/qtbase/src/plugins/platforms/ios" <<'PY'
import pathlib, sys
root = pathlib.Path(sys.argv[1])
def replace(path, old, new):
    p = root / path
    s = p.read_text()
    assert s.count(old) == 1, (path, old)
    p.write_text(s.replace(old, new))
# The pinned Duo simulator reports these two real display sizes in points,
# in either orientation. Do not apply to ordinary iPhones or iPads.
helper = """static bool qzDuoSceneBounds(CGRect bounds)
{
    const int shortSide = qRound(qMin(bounds.size.width, bounds.size.height));
    const int longSide = qRound(qMax(bounds.size.width, bounds.size.height));
    return (shortSide == 466 && longSide == 678)
        || (shortSide == 669 && longSide == 951);
}

"""
replace("qiosscreen.mm", "void QIOSScreen::updateProperties()", helper + "void QIOSScreen::updateProperties()")
replace("qiosscreen.mm",
        "    m_geometry = QRectF::fromCGRect(m_uiScreen.bounds).toRect();",
        """    m_geometry = QRectF::fromCGRect(m_uiScreen.bounds).toRect();
    UIView *sceneRoot = rootViewForScreen(this);
    if (sceneRoot.window && qzDuoSceneBounds(sceneRoot.bounds)) {
        // Use the active scene, not the stale geometry of the cover panel.
        m_geometry = QRectF::fromCGRect(sceneRoot.bounds).toRect();
        if (m_geometry != previousGeometry)
            NSLog(@"QZ Duo QPA screen: %@", NSStringFromCGRect(sceneRoot.bounds));
    }""")
replace("qioswindow.mm", "void QIOSWindow::setWindowState(Qt::WindowStates state)",
        helper + "void QIOSWindow::setWindowState(Qt::WindowStates state)")
replace("qioswindow.mm",
        "        if (NSProcessInfo.processInfo.iOSAppOnMac) {",
        """        UIView *sceneRoot = m_view.window.rootViewController.view;
        if (sceneRoot && m_view.superview == sceneRoot && qzDuoSceneBounds(sceneRoot.bounds)) {
            // QIOSDesktopManagerView reapplies this state on each UIKit
            // layout. Never intersect with the old panel's QScreen size.
            const CGRect bounds = (state & Qt::WindowFullScreen)
                ? sceneRoot.bounds : sceneRoot.safeAreaLayoutGuide.layoutFrame;
            const QRect desired = QRectF::fromCGRect(bounds).toRect();
            if (!desired.isEmpty() && m_view.frame.size.width > 0) {
                if (geometry() != desired)
                    NSLog(@"QZ Duo QPA window: %@", NSStringFromCGRect(bounds));
                applyGeometry(desired);
                return;
            }
        }
        if (NSProcessInfo.processInfo.iOSAppOnMac) {""")
PY

# Preserve QZ's existing Bluetooth discovery switch and duplicate-connect guard.
# This is the versioned QtConnectivity source used for the patched iOS SDK.
BT_SOURCE="$PATCHES/qtconnectivity/src/bluetooth/osx/osxbtcentralmanager.mm"
test -s "$BT_SOURCE"
grep -q 'quint8 QZ_EnableDiscoveryCharsAndDescripttors = false;' "$BT_SOURCE"
cp "$BT_SOURCE" "$WORK/qtconnectivity/src/bluetooth/osx/osxbtcentralmanager.mm"

# Qt 5.15.2 defaults to x86_64 for the simulator. Set the simulator architecture
# in the mkspec before configure so the config tests and all submodules agree.
SPEC="$WORK/qtbase/mkspecs/macx-ios-clang/qmake.conf"
grep -q '^QMAKE_APPLE_SIMULATOR_ARCHS = x86_64$' "$SPEC"
sed -i '' -e 's/^QMAKE_APPLE_SIMULATOR_ARCHS = x86_64$/QMAKE_APPLE_SIMULATOR_ARCHS = arm64/' \
          -e 's/^QMAKE_IOS_DEPLOYMENT_TARGET = 12.0$/QMAKE_IOS_DEPLOYMENT_TARGET = 15.0/' "$SPEC"

# Modern Apple SDKs define TARGET_OS_MAC but no longer ship the classic
# Mac compiler header fp.h. The bundled libpng already uses math.h on
# other modern compilers; select that branch for Clang as well.
python3 - "$WORK/qtbase/src/3rdparty/libpng/pngpriv.h" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = "defined(THINK_C) || defined(__SC__) || defined(TARGET_OS_MAC)"
new = "defined(THINK_C) || defined(__SC__) || (defined(TARGET_OS_MAC) && !defined(__clang__))"
assert s.count(old) == 1
p.write_text(s.replace(old, new))
PY

# Recent iOS SDKs expose IOKit headers but mark desktop registry APIs
# unavailable. Restrict both the header and machine UUID implementation to
# macOS; iOS uses Qt's existing platform fallback.
python3 - "$WORK/qtbase/src/corelib/global/qglobal.cpp" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = "#if defined(Q_OS_DARWIN) && __has_include(<IOKit/IOKitLib.h>)"
new = "#if defined(Q_OS_MACOS) && __has_include(<IOKit/IOKitLib.h>)"
assert s.count(old) == 2
p.write_text(s.replace(old, new))
PY

# Modern libc++ removed unary_function; remove the unused legacy base class.
python3 - "$WORK/qtmultimedia/src/plugins/avfoundation/camera/avfcamerautility.mm" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = "struct FormatHasNoFPSRange : std::unary_function<AVCaptureDeviceFormat *, bool>"
assert s.count(old) == 1
p.write_text(s.replace(old, "struct FormatHasNoFPSRange"))
PY

# Boost 1.65 MPL instantiates next/prior even at enum boundaries.
# Explicit signed underlying types make those constant expressions valid
# with modern Clang, without changing the enumerator values or map features.
python3 - "$WORK/qtlocation/src/3rdparty/mapbox-gl-native/deps/boost/1.65.1/include/boost/numeric/conversion" <<'PY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
for name in ("udt_builtin_mixture_enum", "int_float_mixture_enum"):
    matches = []
    pattern = r"\benum\s+" + name + r"\s*(?=\{)"
    for p in root.rglob("*.hpp"):
        s = p.read_text()
        if re.search(pattern, s):
            matches.append((p, s))
    assert len(matches) == 1, (name, matches)
    p, s = matches[0]
    p.write_text(re.sub(pattern, "enum " + name + " : int ", s))
PY

# Mapbox's ProjectedPoint stores the perspective w component as float.
# Make the existing narrowing explicit for modern Clang, just as for x/y.
python3 - "$WORK/qtlocation/src/3rdparty/mapbox-gl-native/src/mbgl/layout/symbol_projection.cpp" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = "return {{ static_cast<float>(pos[0] / pos[3]), static_cast<float>(pos[1] / pos[3]) }, pos[3] };"
new = "return {{ static_cast<float>(pos[0] / pos[3]), static_cast<float>(pos[1] / pos[3]) }, static_cast<float>(pos[3]) };"
assert s.count(old) == 1
p.write_text(s.replace(old, new))
PY

# A fixed prefix lets the two CI jobs transfer/cache the SDK without relocating
# qmake's generated metadata. A single SDK avoids the device/simulator arm64 collision.
rm -rf "$PREFIX"
mkdir -p "$WORK/build"
cd "$WORK/build"
"$WORK/configure" -opensource -confirm-license -release -static \
  -xplatform macx-ios-clang -sdk iphonesimulator -prefix "$PREFIX" \
  -nomake examples -nomake tests -no-icu \
  QMAKE_APPLE_SIMULATOR_ARCHS=arm64 QMAKE_IOS_DEPLOYMENT_TARGET=15.0 \
  2>&1 | tee "$LOG/configure.log"
make -j"$JOBS" 2>&1 | tee "$LOG/build.log"
make install 2>&1 | tee "$LOG/install.log"

# QZ links the Qt Labs HTTP Server submodule, not a Qt 6 HTTP Server.
# Build exactly the source revision checked out by QZ, using the new qmake.
mkdir -p "$WORK/httpserver-build"
cd "$WORK/httpserver-build"
"$PREFIX/bin/qmake" "$ROOT/src/qthttpserver/qthttpserver.pro" \
  -spec macx-ios-clang CONFIG+=release CONFIG+=simulator CONFIG-=device \
  QMAKE_MAC_SDK=iphonesimulator QMAKE_APPLE_SIMULATOR_ARCHS=arm64 \
  2>&1 | tee "$LOG/httpserver-configure.log"
make -j"$JOBS" 2>&1 | tee "$LOG/httpserver-build.log"
make install 2>&1 | tee "$LOG/httpserver-install.log"
