#!/usr/bin/env python3
"""Regression checks for the iOS 27 TestFlight toolchain and iOS 15 minimum.

This is deliberately stdlib-only so it can run on Linux PR CI before
spending macOS runner time or accessing App Store Connect credentials.
The release workflow also checks the *actual* selected Xcode/iOS SDK.
"""

from pathlib import Path
import re
import runpy
import unittest

ROOT = Path(__file__).resolve().parent.parent
MINIMUM_IOS = (15, 0)


def assert_ios_targets_at_least(project_text: str, expected_count: int) -> None:
    targets = re.findall(
        r"\bIPHONEOS_DEPLOYMENT_TARGET\s*=\s*(\d+(?:\.\d+)?)\s*;",
        project_text,
    )
    if len(targets) != expected_count:
        raise AssertionError(
            f"Expected {expected_count} Xcode iOS deployment targets, got {len(targets)}"
        )
    for target in targets:
        version = tuple(int(part) for part in target.split("."))
        if version < MINIMUM_IOS:
            raise AssertionError(f"Found obsolete iOS deployment target {target}")


class IOSReleaseRequirementsTests(unittest.TestCase):
    def read(self, path: str) -> str:
        return (ROOT / path).read_text(encoding="utf-8")

    def test_qmake_and_qios_backport_target_ios_15(self) -> None:
        for path, expected in (
            ("qdomyos-zwift.pro", "QMAKE_IOS_DEPLOYMENT_TARGET = 15.0"),
            ("src/qdomyos-zwift.pro", "QMAKE_IOS_DEPLOYMENT_TARGET = 15.0"),
            (
                "build-qdomyos-zwift-Qt_5_15_2_for_iOS-Debug/ci_scripts/ci_pre_xcodebuild.sh",
                "export QMAKE_IOS_DEPLOYMENT_TARGET=15.0",
            ),
            ("tools/build_qios_uiscene.sh", "QMAKE_IOS_DEPLOYMENT_TARGET=15.0"),
        ):
            with self.subTest(path=path):
                self.assertIn(expected, self.read(path))

    def test_committed_xcode_project_has_no_older_ios_targets(self) -> None:
        project = self.read(
            "build-qdomyos-zwift-Qt_5_15_2_for_iOS-Debug/"
            "qdomyoszwift.xcodeproj/project.pbxproj"
        )
        # Main app (Debug/Release), generated target, and widget (Debug/Release).
        assert_ios_targets_at_least(project, expected_count=6)
        self.assertEqual(
            len(re.findall(r"IPHONEOS_DEPLOYMENT_TARGET = 15\.0;", project)), 4
        )
        # The widget intentionally keeps its existing iOS 26 minimum.
        self.assertEqual(
            len(re.findall(r"IPHONEOS_DEPLOYMENT_TARGET = 26\.0;", project)), 2
        )

    def test_older_ios_target_is_rejected(self) -> None:
        with self.assertRaisesRegex(AssertionError, "12.0"):
            assert_ios_targets_at_least(
                "IPHONEOS_DEPLOYMENT_TARGET = 12.0;", expected_count=1
            )

    def test_release_uses_xcode_27_and_checks_actual_sdk(self) -> None:
        workflow = self.read(".github/workflows/release-testflight.yml")
        self.assertIn("runs-on: xcode-27", workflow)
        self.assertIn("xcodebuild -version", workflow)
        self.assertIn("xcrun --sdk iphoneos --show-sdk-version", workflow)
        self.assertIn('"$IOS_SDK_VERSION" != 27.*', workflow)
        self.assertIn('"$XCODE_VERSION" != 27.*', workflow)
        self.assertIn('echo "DEVELOPER_DIR=$DEVELOPER_DIR" >> "$GITHUB_ENV"', workflow)
        self.assertIn("Archive iOS SDK:", workflow)

    def test_artifact_sdk_metadata(self) -> None:
        verifier = runpy.run_path(str(ROOT / ".github/scripts/verify_ios_distribution.py"))
        verify = verifier["verify_ios_sdk_metadata"]
        for name in ("iphoneos27.0", "iphoneos27.2", "iphoneos28.0"):
            with self.subTest(name=name):
                verify({"DTSDKName": name}, "test bundle")
        for info in ({}, {"DTSDKName": None}, {"DTSDKName": "iphoneos26.5"},
                     {"DTSDKName": "iphonesimulator27.0"}, {"DTSDKName": "iphoneos270bad"}):
            with self.subTest(info=info), self.assertRaises(ValueError):
                verify(info, "test bundle")

    def test_artifact_macho_sdk(self) -> None:
        verifier = runpy.run_path(str(ROOT / ".github/scripts/verify_ios_distribution.py"))
        verify = verifier["verify_ios_build_version"]

        def record(platform, sdk):
            return f"Load command 9\n      cmd LC_BUILD_VERSION\n  cmdsize 32\n platform {platform}\n    minos 15.0\n      sdk {sdk}\n   ntools 1\n"

        verify(record("IOS", "27.0"), "device executable")
        verify(record("2", "28.1"), "device executable")
        verify(record("IOS", "27.0") + record("IOS", "27.2"), "fat executable")
        for output in ("", record("IOS", "26.5"), record("IOSSIMULATOR", "27.0"),
                       record("IOS", "27.0") + record("IOS", "26.5")):
            with self.subTest(output=output), self.assertRaises(ValueError):
                verify(output, "invalid executable")

    def test_fastlane_has_altool_false_failure_fix(self) -> None:
        # Fastlane 2.240.0 includes fastlane/fastlane#30196. Older
        # versions reject a completed upload if altool prints a diagnostic.
        workflow = self.read(".github/workflows/release-testflight.yml")
        versions = [
            line.strip().split(" --version ", 1)[1].split()[0]
            for line in workflow.splitlines()
            if line.strip().startswith("gem install fastlane --version ")
        ]
        self.assertEqual(len(versions), 1)
        version = tuple(int(part) for part in versions[0].split("."))
        self.assertGreaterEqual(version, (2, 240, 0))

    def test_testflight_uploads_share_a_non_canceling_queue(self) -> None:
        workflow = self.read(".github/workflows/release-testflight.yml")
        group = (
            "group: ${{ ((github.event_name == 'pull_request' && "
            "github.event.label.name == 'testflight-upload') || inputs.publish) "
            "&& 'qz-testflight-upload' || "
            "format('qz-ios-archive-{0}-{1}', github.run_id, github.run_attempt) }}"
        )
        self.assertIn(
            "  release-ios:\n    concurrency:\n      " + group
            + "\n      cancel-in-progress: false\n      queue: max\n",
            workflow,
        )
        self.assertIn(
            "PUBLISH_TO_TESTFLIGHT: ${{ (github.event_name == 'pull_request' && "
            "github.event.label.name == 'testflight-upload') || inputs.publish }}",
            workflow,
        )

    def test_testflight_waits_for_processing_before_releasing_queue(self) -> None:
        fastfile = self.read("fastlane/Fastfile")
        lane = fastfile.split("lane :testflight do", 1)[1]
        self.assertIn("result = archive_release", lane)
        self.assertIn("skip_waiting_for_build_processing: false", lane)
        self.assertIn("distribute_external: false", lane)
        self.assertIn('changelog: ENV.fetch("TESTFLIGHT_CHANGELOG")', lane)

    def test_qt_bundle_is_the_xcode27_uiscene_build(self) -> None:
        setup = self.read(
            "build-qdomyos-zwift-Qt_5_15_2_for_iOS-Debug/"
            "ci_scripts/ci_post_clone.sh"
        )
        self.assertIn('qt-5.15.2-xcode27-uiscene.tar.xz', setup)


    def test_native_workout_session_is_opt_in_and_version_gated(self) -> None:
        self.assertIn("default_ios_native_workout_session = false;", self.read("src/qzsettings.h"))
        self.assertIn('QStringLiteral("ios_native_workout_session")', self.read("src/qzsettings.cpp"))
        self.assertIn("property bool ios_native_workout_session: false", self.read("src/settings.qml"))
        self.assertIn("setExperimentalLiveWorkoutEnabled:settings.value(", self.read("src/ios/lockscreen.mm"))
        swift = self.read("src/ios/WorkoutTracking.swift")
        self.assertIn("@objc var experimentalLiveWorkoutEnabled = false", swift)
        start = swift.split("@objc func startWorkOut(deviceType: UInt16) {", 1)[1].split("@objc func stopWorkOut()", 1)[0]
        self.assertIn("if #available(iOS 26.0, *), experimentalLiveWorkoutEnabled,", start)
        self.assertIn("(0...4).contains(WorkoutTracking.sport), startNativeWorkout()", start)
        self.assertLess(start.index("startNativeWorkout()"), start.index("startHeartRateStreamingQuery()"))
        self.assertIn("WorkoutTracking.workoutBuilder.beginCollection", start)

    def test_native_workout_all_sports_and_summary_metrics(self) -> None:
        swift = self.read("src/ios/WorkoutTracking.swift")
        for activity in ("walking", "running", "cycling", "rowing", "elliptical"):
            self.assertIn(f"activityType = HKWorkoutActivityType.{activity}", swift)
        finish = swift.split("private func finishNativeWorkout", 1)[1].split("func workoutSession(", 1)[0]
        self.assertIn("appendSummary(.activeEnergyBurned", finish)
        self.assertIn("if WorkoutTracking.sport == 0 || WorkoutTracking.sport == 1", finish)
        for metric in ("stepCount", "distanceWalkingRunning", "flightsClimbed"):
            self.assertIn(f"appendSummary(.{metric}", finish)
        for incremental_distance in ("distanceCycling", "distanceRowing"):
            self.assertNotIn(f"appendSummary(.{incremental_distance}", finish)
        self.assertLess(finish.index("builder.add(samples)"), finish.rindex("addMetadata()"))
        lockscreen = self.read("src/ios/lockscreen.mm")
        for function in ("startWorkout(", "stopWorkout(", "workoutTrackingUpdate("):
            body = lockscreen.split(f"void lockscreen::{function}", 1)[1].split("\n}", 1)[0]
            self.assertIn("!appleWatchAppInstalled()", body)

    def test_native_workout_hr_source_and_lifecycle_guards(self) -> None:
        # Source-level safety guards; the actual HealthKit callbacks require an iPhone.
        swift = self.read("src/ios/WorkoutTracking.swift")
        self.assertIn("for type in source.typesToCollect where type != heartRateType", swift)
        self.assertIn("source.disableCollection(for: type)", swift)
        self.assertIn("liveBuilder.dataSource?.disableCollection(for: heartRateType)", swift)
        self.assertIn("!WorkoutTracking.isUsingBluetoothHR,", swift)
        self.assertIn("WorkoutTracking.workoutBuilder === workoutBuilder", swift)
        self.assertIn("sampleDate <= last", swift)
        self.assertIn("if toState == .stopped", swift)
        self.assertIn("!nativeWorkoutStopping && !nativeWorkoutFinishing", swift)
        self.assertIn("!nativeWorkoutFinishing else { return }", swift)
        finish = swift.split("private func finishNativeWorkout", 1)[1].split("func workoutSession(", 1)[0]
        self.assertLess(finish.index("owner.endCollectionWithSegments"), finish.index("builder.finishWorkout"))
        segments = swift.split("private func endCollectionWithSegments", 1)[1].split("override init()", 1)[0]
        self.assertIn("builder.endCollection(withEnd: end, completion: completion)", segments)
        self.assertLess(segments.index("builder.addWorkoutEvents(events)"), segments.rindex("builder.endCollection"))
        self.assertLess(finish.index("builder.finishWorkout"), finish.index("session.end()"))


if __name__ == "__main__":
    unittest.main()
