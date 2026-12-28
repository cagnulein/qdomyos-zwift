#!/usr/bin/env python3
"""Archive native simulator Qt deterministically; consume only explicitly pinned SDKs."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request

PREFIX = Path("/tmp/Qt-5.15.2/ios-simulator-arm64")
REPO = "https://github.com/cagnulein/qdomyos-zwift/releases/download/"
PIN = Path(".github/ios-simulator-sdk-pin.json")


def run(*cmd):
    return subprocess.check_output(cmd, text=True).strip()


def sha256(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def archive(output, prefix=PREFIX):
    # Stable archive of identical installed files, including modes and symlinks.
    # Normalize only archive metadata; never modify the installed prefix.
    if not prefix.is_dir():
        raise SystemExit(f"SDK prefix unavailable: {prefix}")
    def normalize(info):
        info.mtime = 0
        info.uid = info.gid = 0
        info.uname = info.gname = ""
        info.pax_headers = {}
        return info
    with Path(output).open("wb") as raw, gzip.GzipFile(
            filename="", fileobj=raw, mode="wb", mtime=0, compresslevel=3) as gz:
        with tarfile.open(fileobj=gz, mode="w|", format=tarfile.PAX_FORMAT,
                          dereference=False) as tar:
            tar.add(prefix, arcname="ios-simulator-arm64", filter=normalize)


def expected():
    return {
        "format": 1, "qt_version": "5.15.2", "architecture": "arm64",
        "platform": "iphonesimulator", "deployment_target": "15.0",
        "prefix": str(PREFIX), "duo_scene_patch": "1",
        "qt_source_commit": "9b43a43ee96198674060c6b9591e515e2d27c28f",
        "duo_patch_blob": run("git", "rev-parse", "HEAD:qt-patches/ios/5.15.2/qt-ios-simulator-duo-scene.patch"),
        "archive_recipe": run("git", "rev-parse", "HEAD:.github/scripts/ios_simulator_sdk.py"),
        "qthttpserver_commit": run("git", "rev-parse", "HEAD:src/qthttpserver"),
        "patch_tree": run("git", "rev-parse", "HEAD:qt-patches/ios/5.15.2"),
        "build_recipe": run("git", "rev-parse", "HEAD:.github/scripts/build_qt_ios_simulator_arm64.sh"),
        "verify_recipe": run("git", "rev-parse", "HEAD:.github/scripts/verify_qt_ios_simulator_arm64.sh"),
        "xcode": run("xcodebuild", "-version"),
        "sdk_version": run("xcrun", "--sdk", "iphonesimulator", "--show-sdk-version"),
        "sdk_build": run("xcrun", "--sdk", "iphonesimulator", "--show-sdk-build-version"),
    }


def acquire(output):
    # A missing pin means no approved durable SDK exists; caller may build.
    # A present but invalid/mismatched pin is fatal; never silently accept it.
    if not PIN.exists():
        print("No approved durable iOS simulator SDK pin; use source build.")
        return False
    pin = json.loads(PIN.read_text())
    tag = pin["release_tag"]
    if not re.fullmatch(r"qt5-ios-simulator-arm64-sdk-[A-Za-z0-9._-]+", tag):
        raise SystemExit("invalid release tag")
    for field in ("archive_sha256", "manifest_sha256"):
        if not re.fullmatch(r"[a-f0-9]{64}", pin[field]):
            raise SystemExit(f"invalid {field}")
    def download(name, target):
        with urllib.request.urlopen(REPO + tag + "/" + name, timeout=120) as response:
            with Path(target).open("wb") as f:
                shutil.copyfileobj(response, f)
    with tempfile.TemporaryDirectory() as tmp:
        manifest = Path(tmp) / "manifest.json"
        download("manifest.json", manifest)
        if sha256(manifest) != pin["manifest_sha256"]:
            raise SystemExit("SDK manifest digest mismatch")
        data = json.loads(manifest.read_text())
        for key, value in expected().items():
            if data.get(key) != value:
                raise SystemExit(f"SDK input mismatch: {key}: {data.get(key)!r} != {value!r}")
        if data.get("archive_sha256") != pin["archive_sha256"]:
            raise SystemExit("SDK archive digest not bound to manifest")
        candidate = Path(tmp) / "qt-ios-simulator-arm64.tar.gz"
        download(candidate.name, candidate)
        if sha256(candidate) != pin["archive_sha256"]:
            raise SystemExit("SDK archive digest mismatch")
        # A digest-pinned, reviewed archive from the repository's release.
        shutil.copyfile(candidate, output)
    return True


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=["archive", "acquire"])
    parser.add_argument("output")
    args = parser.parse_args()
    if args.command == "archive":
        archive(args.output)
    else:
        acquire(args.output)
