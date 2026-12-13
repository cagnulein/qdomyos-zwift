# Qt Bluetooth Android patches

All Android workflows install `jar/QtAndroidBluetooth.jar`. This is the cumulative QZ JAR. It carries the BLE server changes in patches 0002, 0003 and 0004, the permission helper from 0006, and the Racer S client change from 0009. The Qt 5.15.0 native Android bundle also carries the native part of 0006.

For an incremental Java change, start with the cumulative JAR from the target branch. Update the relevant numbered patch and the corresponding source under `qtconnectivity/`. Build the client, its inner classes and the permission helper together. The script replaces only changed entries from these sources and preserves the existing BLE server classes.

```bash
./build_qtandroid_bluetooth_jar.sh jar/QtAndroidBluetooth.jar \
  "$ANDROID_HOME/platforms/android-37.0/android.jar" jar/QtAndroidBluetooth.jar
(cd jar && sha256sum QtAndroidBluetooth.jar > ../QtAndroidBluetooth.sha256)
```

Android CI compiles these sources again to verify the committed class bytes. The field-tested build was reproduced using [Temurin 17.0.21.1+2](https://github.com/adoptium/temurin17-binaries/releases/tag/jdk-17.0.21.1%2B2) and Android platform 37.0 revision 2. When updating Qt itself, apply patches 0002, 0003, 0004, 0006 and 0009 in that order to the new Qt Connectivity source, resolve any conflicts and regenerate the native bundle and the JAR. Review the BLE server changes as part of that update.

Patches 0005, 0007 and 0008 are carried independently in `jar/QtAndroid.jar` and use `build_qtandroid_jar.sh`.
