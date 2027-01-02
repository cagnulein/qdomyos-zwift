# Qt 5.15.2 iOS UIScene backport

This directory contains the Qt 5.15.2 iOS backports required by the Xcode 27
SDK when running the iPad target on macOS, and Qt's VoiceOver fixes listed
below. It changes only Qt's platform plugins; QDomyos-Zwift sources and
`Info.plist` are unchanged.

The source patch is based on Qt's UIScene work in commit
`76ebf51bc08f6af624a8540e7af88b9129b22ae1`.

The patches and their order are listed in `series`: the UIScene patch first,
then the VoiceOver fixes below. The device `libqios` archives are built from
this list, and the simulator Qt built in CI will use it too, so a new patch is
added there. Apply them from the Qt base source root (the loop stops with an
error at the first patch that fails):

```sh
(
while read -r p || [ -n "$p" ]; do
  case "$p" in ''|'#'*) continue ;; esac
  git apply -p1 "qt-patches/ios/5.15.2/$p" || { echo "failed: $p" >&2; exit 1; }
done < qt-patches/ios/5.15.2/series
)
```

The VoiceOver fixes (`qtbase-<hash>-…` is a Qt commit backported to 5.15.2,
`qtbase-qz-…` a QDomyos-Zwift change):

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
- `9a6c32bed1` (QTBUG-126622), with the nil check of `6689921b9d` and the
  `isValid()` checks of `279c891ddf` (QTBUG-132059): the elements of a window
  are kept between updates instead of made anew, so VoiceOver keeps its place
  when the page changes around it.
- `7a512d1267` (QTBUG-114608): a focus change posts LayoutChanged with the
  focused element, so VoiceOver follows the focus.
- `qtbase-qz-a11y-dialog-focus.patch` is a QDomyos-Zwift change on top of the
  two above: a dialog that is created posts no ScreenChanged; a dialog that is
  shown posts ScreenChanged with its checked or selected element, else its
  focused one, else its first one, so VoiceOver starts there and not at the top
  of the window; a dialog that is hidden posts no ScreenChanged but
  LayoutChanged with the element VoiceOver was on before the dialog was shown,
  so VoiceOver goes back there. A dialog counts as
  shown by its `visible` property, not by its accessible state: a Popup can fade
  in from opacity 0, and an item with opacity 0 has the invisible state.
- `qtbase-qz-a11y-native-subviews.patch` is a QDomyos-Zwift change
  (QTBUG-138406, not fixed in Qt): a shown `WKWebView` of QtWebView is listed
  after the elements of the window, so VoiceOver reaches the web content (the
  workout summary); adding or removing one posts LayoutChanged.
- `qtbase-qz-a11y-password-value.patch` is a QDomyos-Zwift change: a password
  field gives VoiceOver its `displayText` (the mask) instead of the password,
  as Qt does in qtdeclarative since `57c6168d00` (QTBUG-120097; Qt 6.8, and
  6.7.1 and 6.5.6 LTS by cherry-picks).
- `5c4766ce2d` (Qt 5.15 branch): VoiceOver gets more accessibility traits
  (Selected, Header, Image, Link and StaticText).
- `qtbase-qz-a11y-not-enabled.patch` is a QDomyos-Zwift change: a disabled
  Qt Quick item gets the NotEnabled trait, so VoiceOver reads it as "dimmed".
  Qt Quick 5.15 does not set the disabled state of an item; Qt 6 does since
  qtdeclarative `20fd2902a6`, so the patch reads the `enabled` property of the
  object instead.
- `3e8d6bd24e` (QTBUG-145849), with `e9da800428` (QTBUG-139676) before iOS 17:
  a checkable element has the toggle button trait and the value 1 or 0, which
  iOS reads as "on" or "off" in the language of the system, instead of the
  English "checked" or "unchecked"; after a toggle the element VoiceOver is on
  posts LayoutChanged, so VoiceOver reads its new value. Unlike Qt, every
  checkable element gets it, not only the check box, radio button and switch
  roles (Qt 5.15 has no switch role): a
  `SwitchDelegate` of Qt Quick Controls 2 has the list item role.
- `6d0c380ac1` (QTBUG-139275): when the name or description of the element
  VoiceOver is on changes, that element posts LayoutChanged, so VoiceOver reads
  its new name (the value of a tile's + or - button after a double tap). Qt 6
  tracks the focused element itself; here it is asked from UIKit with
  `UIAccessibilityFocusedElement`. Unlike Qt, a change is read only after the
  user acted on that element (activated it, or touched the screen while
  VoiceOver is on it), once, within 3 seconds: a name that changes on its own,
  such as the value in the name of a + or - button during a workout, which
  changes every second, is not read while VoiceOver stays on it. Changes
  within half a second are read as one; text, text fields and checkable
  elements are left out (the patch above reads a toggle).
- `qtbase-qz-a11y-page-order.patch` is a QDomyos-Zwift change (QTBUG-75042,
  fixed in qtquickcontrols2 `4b1acb290d` for 5.15.3 and 6.0.2): the children of
  a Qt Quick Controls `Page`, and so of a `Dialog`, are read from the header to
  the footer. Qt Quick 5.15 gives them in the order the parts became children
  of the page: the footer before the content and the header last, so VoiceOver
  read the buttons at the bottom of a dialog first and a dialog was shown with
  its first button. Unlike Qt, a child goes by the part of the page it is in,
  not only when it is that part: the buttons and texts of a header or footer
  that is a plain `Item` are children of the page one by one, which Qt 6 leaves
  as they are. The page and its parts are read through their properties
  (`header`, `footer`, and `parent` of an item), as qtbase does not know Qt
  Quick. The same order is used by the Android bridge in `src/main.cpp`.
- `095604c9af` (QTBUG-108848), on top of the patch above: the element of a
  container (a window, or a shown `Dialog` with a title) goes after its
  children, as Qt notes that iOS takes the order of the elements as their
  z-order. In 5.15 a shown dialog was the first element when the elements were
  made after it faded in, and VoiceOver was seen to start on its name rather
  than on the element `dialogElement()` chose; that function now no longer takes
  the dialog itself as its first element either. The check for an invisible
  container of Qt 6 (`c6f323f4d4`) is not taken: a dialog is invisible while it
  fades in.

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
