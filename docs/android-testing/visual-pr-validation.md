# Visual PR validation (required for UI changes)

Use this procedure for every user-visible change to QZ, whether the change is in QML, C++, native views, translations, or WebView charts. The aim is to demonstrate the actual user experience before and after the change, not merely that the project compiles.

## 1. Define the comparison

- Record the exact target-branch baseline SHA and candidate PR SHA. Use the same build configuration and architecture for both.
- Write down the user scenario, expected old and new behavior, and relevant regression checks. For a new feature, the baseline may show that the feature is absent.
- Use the same Android device/emulator, API level, screen size, orientation, settings, language, units, fake device and synthetic/sanitized workout data for both builds. Prefer Android API 36 when available; choose additional API levels when the change is version-specific.
- Exercise classic and modern looks, dark/light modes, portrait/landscape, metric/imperial, locales and accessibility when affected. For iOS-only changes, use the actual iOS app on a simulator/device instead; cover other platforms when the implementation or risk warrants it.
- Reuse the APK artifacts for the exact commits from existing CI runs when possible. Check the run's source revision, including whether the APK represents a PR head or a synthetic merge commit. If the artifact is missing or expired, build the revision rather than silently substituting another one.

## 2. Run the actual application

Use the existing Android emulator CI, [adb automation](automation.md), accessibility scripts under `.github/scripts/`, or a separate temporary test branch for the scenario. Keep any test-only instrumentation out of production code. Reset or restore the same controlled app state between runs. On a shared physical device, do not erase app data without explicit authorization.

Example: capture the same navigation and interaction for the two APKs, recording real emulator output. These are building blocks for a scenario-specific test, not a complete test of every UI.

```bash
adb shell getprop ro.build.version.sdk
adb shell getprop ro.product.cpu.abi
adb shell wm size
adb shell wm density

# In one terminal (repeat for before and after):
adb shell screenrecord --time-limit 120 /sdcard/before.mp4

# In another terminal, perform the scenario via adb/UI Automator,
# checking the expected state and capturing relevant checkpoints.
adb exec-out screencap -p > before.png

# Stop screenrecord cleanly with Ctrl+C, then retrieve the recording.
adb pull /sdcard/before.mp4 before.mp4
```

Record the candidate in the same way as `after.mp4` and `after.png`. For unattended recording, ensure the recorder is stopped cleanly, use timeouts and retain diagnostic logs on failure. Never treat a timed-out navigation or an empty recording as a passed test.

Use Android UI Automator/accessibility assertions, actual WebView state where available, or native test assertions to verify the functional outcome and nearby regressions. Use stable locators and wait for actual UI states. Compare values, units, visibility, navigation, persistence and other behavior relevant to the change. The baseline must exhibit the expected old behavior; a deliberately failing baseline regression assertion is valid evidence when documented. The candidate must satisfy the new assertion. A screenshot is not an assertion by itself.

Browser-only tests using mocked data are useful supplemental coverage of web charts, but are not evidence of the native Android experience. Do not manufacture before/after recordings or replace the real UI with an HTML simulation. Document rendering limitations of the environment (including known Waydroid limitations).

## 3. Prepare the visual evidence

Keep both original recordings and the important screenshots. Prefer a single side-by-side video, with before on the left and after on the right, clearly labeled. Align the recordings at the same interaction and retain the full relevant sequence, including the final changed screen. If the durations differ, hold the shorter recording's last frame rather than cutting off the longer one.

Example FFmpeg composition for two portrait recordings (requires FFmpeg with drawtext support):

```bash
duration=$(for video in before.mp4 after.mp4; do
  ffprobe -v error -show_entries format=duration -of csv=p=0 "$video"
done | sort -n | tail -1)

ffmpeg -y -i before.mp4 -i after.mp4 -filter_complex \
"[0:v]setpts=PTS-STARTPTS,fps=24,scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,drawtext=text='BEFORE':fontcolor=white:fontsize=30:box=1:boxcolor=black@0.8:x=12:y=12,tpad=stop_mode=clone:stop_duration=$duration[a];\
[1:v]setpts=PTS-STARTPTS,fps=24,scale=720:1280:force_original_aspect_ratio=decrease,pad=720:1280:(ow-iw)/2:(oh-ih)/2,drawtext=text='AFTER':fontcolor=white:fontsize=30:box=1:boxcolor=black@0.8:x=12:y=12,tpad=stop_mode=clone:stop_duration=$duration[b];\
[a][b]hstack=inputs=2[v]" -map '[v]' -t "$duration" \
-c:v libx264 -pix_fmt yuv420p -crf 22 before-after.mp4
```

Adapt the dimensions for landscape or other aspect ratios, and position labels so they do not obscure the changed UI. Inspect the videos and screenshots: verify the app actually reached the intended screen in both builds, the relevant values are visible and the comparison shows the expected result.

Use synthetic data whenever possible. Do not upload personal workout files, support emails, credentials or sensitive logs.

## 4. Publish and review

Upload the MP4s, screenshots, assertions, relevant logs and reproduction inputs to a named GitHub Actions artifact (for example `ui-before-after`). Preserve diagnostics on failure as well. Attach the comparison to the PR when possible, and include a direct artifact/run link in the PR Testing section along with:

- baseline and candidate SHAs and the corresponding build runs;
- device/API, settings, scenario, expected old/new behavior;
- visual evidence, functional assertions and regression results;
- failures, skipped checks, platform limitations and any approved exception.

Artifacts may expire: use a PR attachment for durable visual evidence when available and permitted. Revalidate relevant evidence when the candidate changes, and state precisely which revision was tested. Do not report a passed comparison before inspecting its output.

The maintainer must be able to review the evidence before merging. If validation is blocked or pending, say why and keep the PR marked accordingly. An exception requires explicit maintainer approval. Non-UI changes do not require a video; state why visual validation is not applicable.

## CI rollout

Start with targeted, scenario-specific tests using existing APK artifacts, not a full extra build matrix for every PR. PR #6083 is an initial native Android before/after pilot. Once the pilot is verified, extract its shared APK retrieval, emulator setup, recording, composition and artifact-upload steps into a reusable workflow; individual UI PRs supply the scenario and assertions. A reusable harness cannot replace selecting and inspecting the correct scenario.

This policy and PR template establish the review requirement. They do not yet install a mandatory GitHub status check or change branch protection.
