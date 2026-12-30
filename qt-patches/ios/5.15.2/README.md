# Qt 5.15.2 iOS UIScene backport

This directory contains the Qt 5.15.2 iOS backports required by the Xcode 27
SDK when running the iPad target on macOS. It changes only Qt's platform
plugins; QDomyos-Zwift sources and `Info.plist` are unchanged.

The source patch is based on Qt's UIScene work in commit
`76ebf51bc08f6af624a8540e7af88b9129b22ae1`.

Apply the patch from the Qt base source root:

```sh
git apply -p1 qt-patches/ios/5.15.2/qios-uiscene.patch
```

Build the plugin with `tools/build_qios_uiscene.sh`. Set `BUILD_CONFIG=debug`
to create the debug variant. The script defaults to the local Qt 5.15.2 iOS
installation and the patched source directory used during development.

The resulting QPA archives are also versioned under `binary/` as
`libqios.a` and `libqios_debug.a`. Xcode Cloud normally gets the release
`libqios.a` from the Qt iOS27 package; keeping both archives here makes the
patch directory self-contained for local Debug and Release builds.

The QtBluetooth backend also contains a small Xcode 27 compatibility guard in
`qtconnectivity/src/bluetooth/osx/osxbtcentralmanager.mm`: CoreBluetooth can
deliver a duplicate connection request while the manager is busy, which was a
fatal assertion in a Debug build on “My Mac (Designed for iPad)”. The matching
release and Debug archives are versioned under `binary/`.

## HarfBuzz: spaces after a comma or a full stop

`harfbuzz-aat-trak.patch` is Qt commit
[6d306a0e3755](https://github.com/qt/qtbase/commit/6d306a0e3755258beb11d7f488c2bb1bf66bec19)
(QTBUG-88495, released in Qt 5.15.3). The system font of iOS 14 and newer has no
`mort`, `morx` or `kerx` table, so HarfBuzz of Qt 5.15.2 shaped it as a plain
OpenType font and gave a comma or a full stop before a space almost no width:
"on the bike.Five climbs at 70 rpm,each". Qt 6 is not affected.

`binary/libqtharfbuzz.a` (arm64 for the device, x86_64 for the simulator) is the
library of the Qt package with one object, `hb-coretext.o`, rebuilt by
`tools/build_qtharfbuzz_ios.sh`. `ci_post_clone.sh` copies it over the one from the
package. For a local Release build for a device, copy it into `lib/` of the Qt for
iOS installation; a Debug build links `libqtharfbuzz_debug.a`, which is not patched,
and there is no arm64 simulator object in this archive.
