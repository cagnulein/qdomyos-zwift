# Qt Bluetooth Android patches

Android builds install the shared `jar/QtAndroidBluetooth.jar` and check its SHA-256. To regenerate it, extract the unmodified QtAndroidBluetooth.jar from the [Qt 5.15.0 Android page16k bundle 1.0.1](https://github.com/cagnulein/qt-5.15.0-android-page16k/releases/tag/1.0.1) before installing the QZ overlays. Use Android platform 37.0 revision 2 and Temurin 17. The tested compiler is [Temurin 17.0.21.1+2](https://github.com/adoptium/temurin17-binaries/releases/tag/jdk-17.0.21.1%2B2). Obtain [Qt Connectivity v5.15.0](https://codeload.github.com/qt/qtconnectivity/tar.gz/refs/tags/v5.15.0) as a source archive.

```bash
./build_qtandroid_bluetooth_jar.sh /path/to/QtAndroidBluetooth-base.jar \
  "$ANDROID_HOME/platforms/android-37.0/android.jar" /path/to/qtconnectivity-5.15.0.tar.gz \
  jar/QtAndroidBluetooth.jar
(cd jar && sha256sum QtAndroidBluetooth.jar > ../QtAndroidBluetooth.sha256)
```

The script reapplies patches 0002, 0003, 0004, 0006, 0009 and 0010 in order. It compiles the patched Java sources together and replaces their class entries, including inner classes, in the Qt bundle JAR. The Qt 5.15.0 native Android bundle carries the native part of 0006. For a new Java fix, add its patch to the ordered list, update the source mirror if used elsewhere, then commit the regenerated JAR and checksum. Android CI rebuilds and compares the entire JAR.

Patches 0005, 0007 and 0008 use `build_qtandroid_jar.sh` for `jar/QtAndroid.jar`.
