# Qt 5.15.2 iOS simulator ARM64 SDK

This is **not** the macOS Qt SDK or the device/TestFlight Qt SDK.
The experimental Duo geometry patch is simulator-only; the baseline is built
from the same recipe with `QZ_DUO_SCENE_PATCH=0`.

The preparation workflow builds both candidates, records exact source and
toolchain information, and links QZ on independent runners. Baseline Duo uses
the same matrix and video recorder as the patched variant. A source build
remains the fallback only when no approved durable pin has been committed.

## Promotion checklist (no automatic publication)
1. Select the **patched** candidate from a successful independent validation.
2. Review static Qt/module and third-party license obligations, and provide
   the complete corresponding sources, exact module commits and local
   patches/build scripts as required before public redistribution.
3. Publish archive and manifest only to an authorized storage/release.
   The current consumer expects the same repository's release assets,
   `qt-ios-simulator-arm64.tar.gz` and `manifest.json`, with tag prefix
   `qt5-ios-simulator-arm64-sdk-`.
4. Record the reviewed tag, SHA-256 of archive and SHA-256 of manifest in
   `.github/ios-simulator-sdk-pin.json` (keys `release_tag`,
   `archive_sha256`, `manifest_sha256`). Do not commit a placeholder.
5. Verify the pinned archive on a clean runner, including exact recipe,
   Qt patches, QtHttpServer revision, SDK and Xcode; then confirm an actual
   app-cache hit for a test-only change.

A present pin with incompatible metadata or a failed digest check is fatal.
No release is created automatically, and no credentials are needed to build
a candidate. Do not mix the baseline artifact with a promoted patched SDK.
