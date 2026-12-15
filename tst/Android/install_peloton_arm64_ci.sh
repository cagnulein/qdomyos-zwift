#!/usr/bin/env bash
set -euo pipefail

package=org.cagnulen.qdomyoszwift
apk=apk-debug/android-debug.apk
{
    echo "Device ABIs:"
    adb shell getprop ro.product.cpu.abilist
    echo "Native bridge:"
    adb shell getprop ro.dalvik.vm.native.bridge
    echo "ARM64 native libraries in APK:"
    unzip -Z1 "$apk" | awk '/^lib\/arm64-v8a\/.*\.so$/'
    adb shell getprop ro.product.cpu.abilist | tr -d '\r' | tr ',' '\n' | grep -Fx arm64-v8a
    adb install --abi arm64-v8a "$apk"
    adb shell dumpsys package "$package" | tr -d '\r' | grep -E 'primaryCpuAbi=|secondaryCpuAbi=|nativeLibraryDir='
    adb shell dumpsys package "$package" | tr -d '\r' | grep -E '^[[:space:]]*primaryCpuAbi=arm64-v8a[[:space:]]*$'
    echo "ARM64_ABI_VERIFIED"
} 2>&1 | tee peloton-arm64-abi.txt
