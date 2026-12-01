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

### Rebuild the QtBluetooth device patch

On macOS with Xcode 27 selected, run this against a copy of the Qt 5.15.2 iOS SDK:

```sh
bash tools/build_qtbluetooth_ios.sh /path/to/Qt/5.15.2/ios
```

The script replaces the central manager and timer objects in the arm64 device
slice of the SDK's Release `libQt5Bluetooth.a`. It keeps the other objects and
architecture slices from that SDK. The archive workflow applies this during
`ci_post_clone.sh`. The app no longer compiles the old `SafeCache` category,
which overrode the QtBluetooth implementation in the Xcode target.
