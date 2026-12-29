#!/usr/bin/env bash
set -euo pipefail
: "${ANDROID_HOME:?Set ANDROID_HOME}"
tools=$ANDROID_HOME/build-tools/37.0.0
base=$1
candidate=$2
for file in "$base" "$candidate"; do
    unzip -tq "$file"
done
metadata() {
    "$tools/aapt2" dump badging "$1" | sed -n '/^package: /p'
}
certificates() {
    "$tools/apksigner" verify --verbose --print-certs "$1" |
        awk -F ': ' '/certificate SHA-256 digest:/ {print $NF}' | sort -u
}
base_cert=$(certificates "$base")
candidate_cert=$(certificates "$candidate")
test -n "$base_cert"
test "$base_cert" = "$candidate_cert"
base_metadata=$(metadata "$base")
candidate_metadata=$(metadata "$candidate")
app_id() { sed -n "s/^package: name='\([^']*\)'.*/\1/p"; }
version() { sed -n "s/.*versionCode='\([0-9]*\)'.*/\1/p"; }
base_app=$(app_id <<< "$base_metadata")
candidate_app=$(app_id <<< "$candidate_metadata")
test "$base_app" = org.cagnulen.qdomyoszwift
test "$base_app" = "$candidate_app"
base_version=$(version <<< "$base_metadata")
candidate_version=$(version <<< "$candidate_metadata")
test "$candidate_version" -ge "$base_version"
test "$candidate_version" -ge 21138
"$tools/aapt2" dump xmltree "$candidate" --file AndroidManifest.xml |
    grep 'org.afferfree.QzBikePlusService'
unzip -p "$candidate" assets/licenses/AfferFree.txt | cmp - licenses/AfferFree-MIT.txt
printf 'Application: %s\nBaseline versionCode: %s\nCandidate versionCode: %s\nCertificate SHA-256: %s\n' \
    "$candidate_app" "$base_version" "$candidate_version" "$candidate_cert"
sha256sum "$base" "$candidate"
