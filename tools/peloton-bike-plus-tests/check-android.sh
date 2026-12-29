#!/usr/bin/env bash
set -euo pipefail
: "${ANDROID_HOME:?Set ANDROID_HOME to an Android SDK with platform 36 and build tools 37 installed}"
classes=$(mktemp -d)
generated=$(mktemp -d)
trap 'rm -rf "$classes" "$generated"' EXIT
source_dir=src/android/src
aidl_dir=src/android/aidl
platform=$ANDROID_HOME/platforms/android-36
tools=$ANDROID_HOME/build-tools/37.0.0
for file in "$aidl_dir"/org/afferfree/client/*.aidl; do
    "$tools/aidl" --lang=java --min_sdk_version=21 -I "$aidl_dir" -p "$platform/framework.aidl" -o "$generated" "$file"
done
javac -source 8 -target 8 -cp "$platform/android.jar" -d "$classes" \
    "$generated"/org/afferfree/client/*.java "$source_dir"/org/afferfree/{*.java,client/*.java,protocol/*.java} \
    "$source_dir"/{AfferFreeEndpoint,AfferFreeReading,BikeData,BikePlusProvider,PelotonSensorHelper,PelotonSensorBinder,QLog}.java \
    tools/peloton-bike-plus-tests/{ProviderPolicyTest,TitanTelemetryTest}.java
java -cp "$classes" org.cagnulen.qdomyoszwift.ProviderPolicyTest
java -cp "$classes" org.afferfree.protocol.TitanTelemetryTest
cmp licenses/AfferFree-MIT.txt src/android/assets/licenses/AfferFree.txt
