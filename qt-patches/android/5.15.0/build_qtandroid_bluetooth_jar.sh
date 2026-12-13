#!/usr/bin/env bash
# Compile the maintained Bluetooth client and permission helper on top of
# the cumulative QZ JAR. Existing server classes and resources are carried over.
set -euo pipefail

if [ "$#" -ne 3 ]; then
    echo "Usage: $0 <base QtAndroidBluetooth.jar> <android.jar> <output jar>" >&2
    echo "       $0 --verify <android.jar> <QtAndroidBluetooth.jar>" >&2
    exit 1
fi

here=$(cd "$(dirname "$0")" && pwd)
source_dir="$here/qtconnectivity/src/android/bluetooth/src"
package=org/qtproject/qt5/android/bluetooth
android_jar=$2
output=$3
base_jar=$1
if [ "$1" = "--verify" ]; then
    base_jar=$output
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
classes="$work/classes"
javac -source 8 -target 8 -Xlint:-options -bootclasspath "$android_jar" -cp "$base_jar" \
    -d "$classes" "$source_dir/$package/QtBluetoothLE.java" "$source_dir/$package/QtBluetoothUtility.java"
# This source is also a resource in the field-tested JAR.
cp "$source_dir/$package/QtBluetoothLE.java" "$classes/$package/"

python3 - "$base_jar" "$classes" "$package" > "$work/changes" <<'PY'
from pathlib import Path
import re
import sys
import zipfile

jar_path, classes, package = sys.argv[1:]
classes = Path(classes)
generated = {path.relative_to(classes).as_posix(): path for path in classes.rglob("*") if path.is_file()}
compiled_class = re.compile(rf"{package}/(?:QtBluetoothLE|QtBluetoothUtility)(?:\$[^/]+)?\.class")
with zipfile.ZipFile(jar_path) as jar:
    entries = set(jar.namelist())
    obsolete = sorted(name for name in entries - generated.keys() if compiled_class.fullmatch(name))
    if obsolete:
        sys.exit("Remove obsolete compiled classes from the base JAR first: " + ", ".join(obsolete))
    for name in sorted(generated):
        if name not in entries or jar.read(name) != generated[name].read_bytes():
            print(name)
PY
mapfile -t changes < "$work/changes"

if [ "$1" = "--verify" ]; then
    if [ "${#changes[@]}" -ne 0 ]; then
        printf 'JAR entries differ from the sources:\n' >&2
        printf '  %s\n' "${changes[@]}" >&2
        exit 1
    fi
    echo "Qt Bluetooth client and permission helper match the committed JAR"
    exit 0
fi

cp "$base_jar" "$work/QtAndroidBluetooth.jar"
if [ "${#changes[@]}" -ne 0 ]; then
    (
        cd "$classes"
        jar --update --date=1980-01-01T00:00:02Z --file "$work/QtAndroidBluetooth.jar" "${changes[@]}"
    )
fi
cp "$work/QtAndroidBluetooth.jar" "$output"
echo "Written $output"
