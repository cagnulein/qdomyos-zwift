# Qt 5.15.2 iOS UIScene backport

This directory contains the Qt 5.15.2 iOS backports required by the Xcode 27
SDK when running the iPad target on macOS, and Qt's VoiceOver fixes listed
below. It changes only Qt's platform plugins; QDomyos-Zwift sources and
`Info.plist` are unchanged.

The source patch is based on Qt's UIScene work in commit
`76ebf51bc08f6af624a8540e7af88b9129b22ae1`.

Apply the patch from the Qt base source root:

```sh
git apply -p1 qt-patches/ios/5.15.2/qios-uiscene.patch
```

Then the VoiceOver fixes, in this order (the first three are Qt commits,
backported to 5.15.2):

```sh
git apply -p1 qt-patches/ios/5.15.2/qtbase-743f4c7ca3-a11y-editable-text-traits.patch
git apply -p1 qt-patches/ios/5.15.2/qtbase-c5d381a592-a11y-text-last-character.patch
git apply -p1 qt-patches/ios/5.15.2/qtbase-b006d6d9de-a11y-layout-changed.patch
git apply -p1 qt-patches/ios/5.15.2/qtbase-qz-a11y-no-role-on-show.patch
```

- `743f4c7ca3` (QTBUG-93494): an editable text field has the text field traits
  for VoiceOver.
- `c5d381a592` (QTBUG-93494): VoiceOver gets the whole value of a text field
  instead of dropping its last character.
- `b006d6d9de` (QTBUG-100094): an element shown or hidden posts LayoutChanged
  instead of ScreenChanged, so VoiceOver should keep its focus; only a window or
  a dialog posts ScreenChanged (in Qt Quick Controls 2 a `Popup`, `Dialog` or
  `Drawer` has the dialog role, also a combo box list that is created but not
  shown).
- `qtbase-qz-a11y-no-role-on-show.patch` is not a Qt commit but a QDomyos-Zwift
  change on top of `b006d6d9de`: it does not read the role of an element on
  ObjectShow, which `~QQuickItem` can send for a half-destroyed control
  (QTBUG-139107 and QTBUG-144331 in Qt 6, fixed there in qtdeclarative). The
  role is read on ObjectCreated and ObjectHide; a window or a dialog is kept
  with its id and its object for ObjectShow (Qt can give the id of a deleted
  element to a new one; the entries of deleted objects are dropped when a new
  entry is added, as Qt 5.15.2 sends no ObjectDestroyed), so a window or a dialog
  seen on ObjectCreated or ObjectHide still posts ScreenChanged when shown.

Build the plugin with `tools/build_qios_uiscene.sh`. Set `BUILD_CONFIG=debug`
to create the debug variant. The script defaults to the local Qt 5.15.2 iOS
installation and the patched source directory used during development.

The resulting QPA archives are also versioned under `binary/` as
`libqios.a` and `libqios_debug.a` (Xcode 27.0, 27A266a; deployment target
15.0). `ci_post_clone.sh` copies `libqios.a` over `plugins/platforms/` of the
Qt iOS27 package, so Xcode Cloud and the TestFlight workflow link it, and a new
patch of the iOS platform plugin only needs new archives here. The package has
no debug libraries (`ci_pre_xcodebuild.sh` links the release ones), so
`libqios_debug.a` is for local Debug builds. A local build links libqios from
`plugins/platforms/` of the local Qt, so copy both archives there by hand.

The QtBluetooth backend also contains a small Xcode 27 compatibility guard in
`qtconnectivity/src/bluetooth/osx/osxbtcentralmanager.mm`: CoreBluetooth can
deliver a duplicate connection request while the manager is busy, which was a
fatal assertion in a Debug build on “My Mac (Designed for iPad)”. The matching
release and Debug archives are versioned under `binary/`.
