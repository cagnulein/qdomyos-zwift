# QZ Support Diagnostics

This directory contains reusable diagnostic intake guidance for QZ support. It focuses on the evidence to collect before choosing a solution, using a progressive approach: start with the smallest high-value set of information, then request deeper diagnostics only when needed.

## Categories

- [Connection and device discovery, including protocol selection](connection-and-discovery.md)
- [Accessibility and screen-reader controls](accessibility.md)
- [Third-party app integration](third-party-apps.md), including [video-class integration goals](third-party-apps.md#a-video-class-app-integration-request-does-not-specify-what-should-connect) and [controller buttons shifting in the same direction](third-party-apps.md#two-controller-buttons-shift-in-the-same-direction)
- [Crashes and unexpected exits](crashes.md), including [iOS floating-window and background comparisons](crashes.md#ios-floating-metrics-picture-in-picture-freezes-or-qz-exits-when-switching-apps) and [iPhone heat and battery diagnostics](crashes.md#iphone-becomes-hot-or-drains-battery-rapidly-during-a-qz-workout)
- [Heart rate source diagnostics](heart-rate.md)
- [Android installation and embedded consoles](android-installation.md)
- [USB and serial-connected machines](usb-serial.md), including [Daum TCP initialization on iOS](usb-serial.md#daum-premium-tcp-settings-are-saved-but-qz-never-attempts-a-connection-on-ios)
- [External speed and cadence sensors](external-sensors.md), including [Garmin Companion inbound cadence](external-sensors.md#garmin-companion-displays-cadence-but-qz-receives-none)
- [Rower telemetry and protocol intake](rower-telemetry.md)
- [Test and beta build verification](test-builds.md), including [Peloton console live-metric acquisition before watch pairing](test-builds.md#an-embedded-peloton-bike-starts-qz-but-cannot-initialize-or-read-the-bike)
- [Profiles and settings storage](profiles.md)
- [GPX and training program control](training-programs.md), including [Garmin planned-workout download intake](training-programs.md#garmin-connect-login-succeeds-but-a-planned-workout-does-not-appear), [Peloton class timing and effort](training-programs.md#peloton-class-transitions-lag-or-effort-differs-from-the-displayed-target), and [GPX video playback](training-programs.md#a-gpx-route-loads-and-the-video-menu-appears-but-playback-is-blank)
- [Treadmill control diagnostics](treadmill-controls.md), including [Pause/Resume speed and console totals](treadmill-controls.md#qz-pause-preserves-local-totals-but-treadmill-resumes-at-minimum-speed-or-resets-its-console)
- [Virtual device settings diagnostics](virtual-device-settings.md)
- [Virtual profile diagnostic intake](virtual-profile-intake.md)
- [Workout recording and history](workout-recording.md), including [missing treadmill step counts and exported step/cadence mismatches](workout-recording.md#treadmill-step-count-stays-at-zero-while-other-metrics-work), [Apple Health/Fitness splits](workout-recording.md#apple-health-or-fitness-shows-a-completed-treadmill-workout-but-no-interval-splits), [missing warm-up laps](workout-recording.md#automatic-program-laps-omit-the-end-of-the-warm-up), and [average speed/pace mismatch](workout-recording.md#average-speed-or-pace-tiles-disagree-with-recorded-distance-and-time)
- [Power and training metrics](power-metrics.md)


## How to use these guides

Each entry is organized around a symptom and lists:

1. **Provide first** — the minimum information that usually separates the most likely causes.
2. **If still unclear** — additional settings, screenshots, or debug data to collect only when necessary.
3. **Why it matters** — what each item helps distinguish.

These guides complement the QZ FAQ. The FAQ documents known answers and solutions; support diagnostics documents what information is needed to determine which answer applies.

All examples must remain anonymous and should reflect current QZ behavior and documentation.
