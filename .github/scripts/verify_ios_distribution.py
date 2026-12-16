#!/usr/bin/env python3
"""Fail closed if a TestFlight build drops the QZ Watch or widget targets.

The simulator-only CI workaround intentionally removes the WatchKit embed step.
Never apply it to the signed distribution archive.
"""
import argparse
import plistlib
import re
import sys
import subprocess
import tempfile
import zipfile
from pathlib import Path


EXPECTED = {
    "Info.plist": "org.cagnulein.qdomyoszwift",
    "Watch/watchkit.app/Info.plist": "org.cagnulein.qdomyoszwift.watchkitapp",
    "Watch/watchkit.app/PlugIns/watchkit Extension.appex/Info.plist":
        "org.cagnulein.qdomyoszwift.watchkitapp.watchkitextension",
    "PlugIns/QZWidgetExtension.appex/Info.plist":
        "org.cagnulein.qdomyoszwift.QZWidget",
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def verify_project(path):
    project = Path(path).read_text(encoding="utf-8")
    native = project.split("/* Begin PBXNativeTarget section */", 1)[1].split(
        "/* End PBXNativeTarget section */", 1
    )[0]

    def target(name):
        match = re.search(
            r"/\* " + re.escape(name) + r" \*/ = \{(.*?)\n\s*\};",
            native, flags=re.S,
        )
        require(match is not None, f"Missing Xcode target: {name}")
        return match.group(1)

    app = target("qdomyoszwift")
    watch = target("watchkit")
    target("watchkit Extension")
    target("QZWidgetExtension")
    for phase in ("Embed Watch Content", "Embed Foundation Extensions"):
        require(f"/* {phase} */" in app,
                f"App target does not include build phase: {phase}")
    require("/* Embed App Extensions */" in watch,
            "Watch app does not embed its WatchKit extension")

    # The copy phase alone is not sufficient: the host must also depend on
    # the WatchKit app. The old simulator workaround removed both references.
    dep_section = project.split("/* Begin PBXTargetDependency section */", 1)[1].split(
        "/* End PBXTargetDependency section */", 1
    )[0]
    def require_dependency(parent, child):
        dependency = re.search(
            r"^\s*([A-F0-9]{24}) /\* PBXTargetDependency \*/ = "
            r"\{[^}]*target = [A-F0-9]{24} /\* "
            + re.escape(child) + r" \*/;",
            dep_section, flags=re.M,
        )
        require(dependency is not None, f"Missing target dependency: {child}")
        require(dependency.group(1) + " /* PBXTargetDependency */" in parent,
                f"Parent target no longer depends on {child}")

    require_dependency(app, "watchkit")
    require_dependency(watch, "watchkit Extension")
    require_dependency(app, "QZWidgetExtension")
    print("Xcode project: iOS, WatchKit app, WatchKit extension and widget preserved")


MINIMUM_IOS_SDK = 27
IOS_BUNDLES = ("Info.plist", "PlugIns/QZWidgetExtension.appex/Info.plist")


def sdk_major(version):
    match = re.fullmatch(r"(\d+)(?:\.\d+)*", version)
    return int(match.group(1)) if match else -1


def verify_ios_sdk_metadata(info, location):
    name = info.get("DTSDKName", "")
    require(isinstance(name, str) and name.startswith("iphoneos")
            and sdk_major(name.removeprefix("iphoneos")) >= MINIMUM_IOS_SDK,
            f"{location}: expected iPhoneOS SDK >= 27, got DTSDKName={name!r}")


def verify_ios_build_version(output, location):
    # vtool prints one build-version record per architecture. Reject missing
    # metadata, non-device platforms, and any slice linked against an old SDK.
    records = re.split(r"(?m)^\s*cmd LC_BUILD_VERSION\s*$", output)[1:]
    require(bool(records), f"{location}: missing LC_BUILD_VERSION")
    for record in records:
        platform = re.search(r"(?m)^\s*platform\s+(\S+)\s*$", record)
        sdk = re.search(r"(?m)^\s*sdk\s+(\S+)\s*$", record)
        require(platform is not None and platform.group(1) in ("IOS", "2")
                and sdk is not None and sdk_major(sdk.group(1)) >= MINIMUM_IOS_SDK,
                f"{location}: expected iOS device SDK >= 27; build metadata: {record.strip()}")


def verify_ios_executable(path, location):
    result = subprocess.run(
        ["xcrun", "vtool", "-show-build", str(path)],
        check=True, capture_output=True, text=True,
    )
    verify_ios_build_version(result.stdout, location)


def verify_bundles(read_plist, location, verify_executable):
    info = {}
    for relative, bundle_id in EXPECTED.items():
        try:
            info[relative] = plistlib.loads(read_plist(relative))
        except (FileNotFoundError, KeyError) as exc:
            raise ValueError(f"{location}: missing {relative}") from exc
        actual = info[relative].get("CFBundleIdentifier")
        require(actual == bundle_id,
                f"{location}: {relative}: expected {bundle_id}, got {actual}")

    for relative in IOS_BUNDLES:
        bundle = info[relative]
        label = f"{location}: {relative}"
        verify_ios_sdk_metadata(bundle, label)
        executable = bundle.get("CFBundleExecutable")
        require(isinstance(executable, str) and executable not in ("", ".", "..")
                and "/" not in executable, f"{label}: invalid CFBundleExecutable")
        executable_relative = str(Path(relative).parent / executable)
        verify_executable(executable_relative, label)
        print(f"{label}: {bundle['DTSDKName']}, Mach-O SDK verified")

    host = info["Info.plist"]
    watch = info["Watch/watchkit.app/Info.plist"]
    extension = info["Watch/watchkit.app/PlugIns/watchkit Extension.appex/Info.plist"]
    require(watch.get("WKCompanionAppBundleIdentifier") == host["CFBundleIdentifier"],
            f"{location}: Watch companion bundle ID mismatch")
    require(extension.get("NSExtension", {}).get("NSExtensionAttributes", {}).get(
        "WKAppBundleIdentifier") == watch["CFBundleIdentifier"],
        f"{location}: WatchKit extension/app bundle ID mismatch")
    versions = {entry.get("CFBundleVersion") for entry in info.values()}
    require(None not in versions and len(versions) == 1,
            f"{location}: targets have inconsistent build numbers: {versions}")
    print(f"{location}: all 4 bundles present, correctly associated, build {versions.pop()}")


def verify_archive(path):
    app = Path(path) / "Products/Applications/qdomyoszwift.app"
    verify_bundles(
        lambda rel: (app / rel).read_bytes(), str(path),
        lambda rel, label: verify_ios_executable(app / rel, label),
    )


def verify_ipa(path):
    with zipfile.ZipFile(path) as ipa:
        def verify_executable(relative, label):
            # Do not extract arbitrary ZIP paths; use a private temporary file.
            with tempfile.TemporaryDirectory() as directory:
                executable = Path(directory) / "executable"
                executable.write_bytes(ipa.read("Payload/qdomyoszwift.app/" + relative))
                verify_ios_executable(executable, label)

        verify_bundles(
            lambda rel: ipa.read("Payload/qdomyoszwift.app/" + rel),
            str(path), verify_executable,
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", help="Generated Xcode project.pbxproj")
    parser.add_argument("--archive", help="Signed .xcarchive")
    parser.add_argument("--ipa", help="Exported .ipa")
    args = parser.parse_args()
    if not (args.project or args.archive or args.ipa):
        parser.error("Provide --project, --archive and/or --ipa")
    try:
        if args.project:
            verify_project(args.project)
        if args.archive:
            verify_archive(args.archive)
        if args.ipa:
            verify_ipa(args.ipa)
    except (ValueError, OSError, KeyError, zipfile.BadZipFile, subprocess.CalledProcessError) as exc:
        print(f"iOS distribution verification failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
