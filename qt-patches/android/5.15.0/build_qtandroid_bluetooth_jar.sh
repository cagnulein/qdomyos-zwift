#!/usr/bin/env bash
# Rebuild the manifest helper and BLE server, preserving all other classes
# in the custom QtAndroidBluetooth.jar.
#
# Usage: build_qtandroid_bluetooth_jar.sh <original QtAndroidBluetooth.jar> <android.jar> <output jar>
# The Android platform jar can be API 21 or newer.
set -euo pipefail

if [ $# -ne 3 ]; then
    echo "Usage: $0 <original QtAndroidBluetooth.jar> <android.jar> <output jar>" >&2
    exit 1
fi

here=$(cd "$(dirname "$0")" && pwd)
orig=$1
androidjar=$2
out=$3
src="$here/qtconnectivity/src/android/bluetooth/src/org/qtproject/qt5/android/bluetooth/QtBluetoothUtility.java"
server_src="$here/qtconnectivity/src/android/bluetooth/src/org/qtproject/qt5/android/bluetooth/QtBluetoothLEServer.java"
cls=org/qtproject/qt5/android/bluetooth/QtBluetoothUtility.class
pkg=org/qtproject/qt5/android/bluetooth

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

javac -source 8 -target 8 -Xlint:-options -bootclasspath "$androidjar" -cp "$orig" \
    -d "$work/classes" "$src" "$server_src"

cp "$orig" "$work/QtAndroidBluetooth.jar"
# Do not leave stale nested server classes or replace unrelated Qt classes.
jar tf "$orig" | grep -F "$pkg/QtBluetoothLEServer" | grep -F '.class' | sort > "$work/old-server-classes"
(cd "$work/classes" && printf '%s\n' "$pkg"/QtBluetoothLEServer*.class | sort) > "$work/new-server-classes"
diff -u "$work/old-server-classes" "$work/new-server-classes"
(cd "$work/classes" && jar uf "$work/QtAndroidBluetooth.jar" "$cls" "$pkg"/QtBluetoothLEServer*.class)
jar tf "$work/QtAndroidBluetooth.jar" | grep -Fqx "$cls"

cp "$work/QtAndroidBluetooth.jar" "$out"
echo "Written $out"
