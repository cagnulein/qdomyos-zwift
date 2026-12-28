#!/usr/bin/env bash
# Build the QZ Bluetooth JAR from the Qt bundle and the ordered source patches.
set -euo pipefail

patch_dir=$(cd "$(dirname "$0")" && pwd)

# The variant workflows install the checked-in JAR before calling this script
# with the same input and output path. Verify that installed copy in place.
if [ "$#" -eq 3 ] && [ "$1" = "$3" ]; then
    test -r "$2"
    (cd "$patch_dir/jar" && sha256sum --check ../QtAndroidBluetooth.sha256)
    cmp "$patch_dir/jar/QtAndroidBluetooth.jar" "$1"
    echo "Installed Qt Bluetooth JAR matches the committed JAR"
    exit 0
fi

if [ "$#" -lt 4 ] || [ "$#" -gt 5 ] || { [ "$#" -eq 5 ] && [ "$5" != "--verify" ]; }; then
    echo "Usage: $0 <base QtAndroidBluetooth.jar> <android.jar> <Qt Connectivity source tar.gz> <output.jar> [--verify]" >&2
    exit 1
fi

base_jar=$1
android_jar=$2
source_archive=$3
output_jar=$4
package=org/qtproject/qt5/android/bluetooth
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
source_tree="$work/qtconnectivity"
classes="$work/classes"
mkdir -p "$source_tree" "$classes"
tar -xzf "$source_archive" --strip-components=1 -C "$source_tree"

patches=(
    0002-Applied-BLE-peripheral-patch.patch
    0003-Enhanced-BLE-server-notifications.patch
    0004-Remove-automatic-LEServer-write-notifications.patch
    0006-Android-BluetoothScan-neverForLocation.patch
    0009-Android-support-Racer-S-characteristic-read.patch
    0010-Android-addresses-of-advertised-fitness-machines.patch
)
for patch in "${patches[@]}"; do
    git -C "$source_tree" apply --whitespace=nowarn "$patch_dir/$patch"
    while IFS=$'\t' read -r added deleted path; do
        case "$path" in
            src/android/bluetooth/src/*.java) printf '%s\n' "$source_tree/$path" ;;
        esac
    done < <(git apply --numstat "$patch_dir/$patch")
done > "$work/java-sources"
mapfile -t sources < <(LC_ALL=C sort -u "$work/java-sources")
test "${#sources[@]}" -ne 0
javac -source 8 -target 8 -Xlint:-options -bootclasspath "$android_jar" -cp "$base_jar" \
    -d "$classes" "${sources[@]}"

# Preserve the Java resource shipped by the verified Racer S build.
cp "$source_tree/src/android/bluetooth/src/$package/QtBluetoothLE.java" "$classes/$package/"
jar tf "$base_jar" > "$work/base-entries"
(cd "$classes" && find . -type f | cut -c3- | LC_ALL=C sort) > "$work/entries"
for source in "${sources[@]}"; do
    family="$package/$(basename "$source" .java)"
    while IFS= read -r entry; do
        case "$entry" in
            "$family.class"|"$family"\$*.class)
                if [ ! -f "$classes/$entry" ]; then
                    echo "Obsolete class in the base JAR: $entry" >&2
                    exit 1
                fi
                ;;
        esac
    done < "$work/base-entries"
done

cp "$base_jar" "$work/QtAndroidBluetooth.jar"
(cd "$classes" && jar --update --date=1980-01-01T00:00:02Z --file "$work/QtAndroidBluetooth.jar" @"$work/entries")

if [ "${5:-}" = "--verify" ]; then
    cmp "$work/QtAndroidBluetooth.jar" "$output_jar"
    echo "Rebuilt Qt Bluetooth JAR matches the committed JAR"
else
    cp "$work/QtAndroidBluetooth.jar" "$output_jar"
fi
