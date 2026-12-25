# AfferFree attribution

Copyright (c) 2026 Anthony Doud. Licensed under the MIT License.

Source: https://github.com/doudar/AfferFree
Pinned revision, original file checksums and recorded adaptations: `tools/afferfree/upstream.json` (0.3.0 client contract).

The full, unmodified upstream license is in `AfferFree-MIT.txt` and packaged
in every QZ Android APK at `assets/licenses/AfferFree.txt`.

Included source files: `SensorDataLink`, `PassiveBikeBinding`, `V1`, `V1Status`,
`V1Session`, `AfferFree`, `AfferFreeProviders` (adapted from the upstream client discovery helper), `IAfferFree.aidl` and `IMetricsListener.aidl`.
QZ adapts model parsing, local visibility, binding lifecycle, and error handling.
`V1Session` contains only the complete telemetry round reader. Direct serial
transport, factory calibration reading, motor commands, vendor binaries,
desktop dependencies and the upstream Gradle wrapper are not incorporated.

The SensorData fixture tests are adapted from the same upstream revision and
retain their MIT attribution.

The QZ integration and its private reader and public AfferFree service share one reader at a time.
They do not change AfferFree's license or remove its copyright or warranty notice.
