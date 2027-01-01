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

Upload the MP4s, screenshots, assertions, relevant logs and reproduction inputs to a named GitHub Actions artifact (for example `ui-before-after`). Preserve diagnostics on failure as well. Publish the evidence directly in the PR description as described below, and include a direct artifact/run link in the PR Testing section along with:

- baseline and candidate SHAs and the corresponding build runs;
- device/API, settings, scenario, expected old/new behavior;
- visual evidence, functional assertions and regression results;
- failures, skipped checks, platform limitations and any approved exception.

**Inline publication is required.** In the PR description (not just a comment), use GitHub's attachment uploader to attach the actual inspected before/after screenshots, relevant exported images, and the before/after videos or a labeled side-by-side comparison video. Use the same approach as other QZ visual PRs: for an uploaded image, use Markdown image syntax `![Before — scenario](actual-image-attachment-url)` (or a labeled paired image); for an uploaded video, place its actual native GitHub attachment URL alone on a separate line to render the embedded player, not inside a Markdown text link. The example image URL above is a placeholder for a real upload, not a URL to publish. Verify the saved PR description visibly renders the images and playable videos, with clear before/after labels and case names where relevant. Do not create fictitious attachment URLs or embed media containing private user data.

Artifacts may expire: keep the original recordings, full-quality screenshots and provenance linked as supplemental evidence, not as a substitute for inline images and video. If upload or rendered review is unavailable, explicitly report that blocker and keep visual validation pending; only an explicit maintainer-approved exception can waive it. Revalidate relevant evidence when the candidate changes, and state precisely which revision was tested. Do not report a passed comparison before inspecting its output and verifying its presentation.

The maintainer must be able to review the evidence before merging. If validation is blocked or pending, say why and keep the PR marked accordingly. An exception requires explicit maintainer approval. Non-UI changes do not require a video; state why visual validation is not applicable.

## CI rollout

Use the opt-in reusable [Android UI comparison workflow](../../.github/workflows/ui-comparison.yml) for same-repository CI APKs. It accepts both run IDs, the run head SHAs, the actual Android checkout SHAs, a scenario module name, an optional candidate fixture artifact name the API level (36 by default), and system font scale (1.0 by default; 1.7 for 170%). It does not rebuild either APK. The workflow downloads the exact artifacts, verifies the successful Android build job and its checkout log, records APK/fixture SHA256 hashes in builds.json, and fails closed if provenance is missing. For PR-triggered builds the actual checkout can be a synthetic merge commit, not the run head SHA. Use the actual target baseline for new comparisons; record any deliberate difference for historical reproductions.

Run it using workflow_dispatch from the workflow page after merge, or call it from an opt-in workflow in a temporary test branch:

```yaml
jobs:
  compare:
    uses: ./.github/workflows/ui-comparison.yml
    with:
      scenario: workout_history_6083
      before_run: '47079050414'
      before_sha: '734b4322500779ddcdbc2ef18b2833dcd6c5fd8e'
      before_source_sha: '734b4322500779ddcdbc2ef18b2833dcd6c5fd8e'
      after_run: '47150184948'
      after_sha: 'ea5b7ed5070ad63af2e0d8ae0f92514b9d7e493e'
      after_source_sha: 'c5fc2a8b18c6fa14855899fb2391d4283b9b081d'
      fixture_artifact: test_fit_files_and_db
      api_level: 36
      font_scale: 1.0
```

This example reproduces the historical #6083 evidence ([original run](https://github.com/cagnulein/qdomyos-zwift/actions/runs/47150554200)), not a generic assertion about future master: the candidate APK was built from a synthetic merge into cc3cede13c66aff2c5fa0a041162567c1b67580d, while the before APK is from the earlier pinned master revision. The artifacts may expire; do not silently substitute different APKs. No personal data should be used.

### Adding a scenario

Create a module in `.github/scripts/ui_scenarios/` with four functions:

- `cases(fixtures)`: yield unique (case_name, case_data) pairs, checking required fixtures exist.
- `prepare(ui, case)`: configure the freshly installed app, load synthetic input files; do not launch the app here.
- `run(ui, case)`: drive the real app and assert expected states for `ui.variant` (before/after); take named screenshots with `ui.shot(name)`. Use `ui.tap`, `ui.node_point`, `wait_for` and `ui.webview` as appropriate. Record identical, unique checkpoint names in the same order on both builds; names use ASCII letters, digits, underscores or hyphens (maximum 64 characters). Return only after asserting the actual result.
- `compare(root)`: check invariants across variants using the captured results; do not omit meaningful regression checks.

The harness resets the app only on a disposable Android emulator, launches it, captures original ADB recordings and diagnostic screenshots/logcat, and runs all cases even when one fails. The compositor retains full recordings and pairs screenshots. Each `ui.shot()` during recording also records an estimated capture time on the host's monotonic clock. Android screenrecord uses variable frame timing, and its media timeline can differ from host elapsed time. The compositor therefore matches the actual decoded video frames to the native screenshot content in checkpoint order; the host timestamp is only a tie-breaker among visually matching frames. Missing, unmatched or out-of-order content fails closed. It aligns segments at those matched frames, holds the shorter side's real final frame, labels the checkpoint outside the app area and records match scores, media times and the segment plan in `alignment.json`. For each checkpoint it also records the contiguous matching frame span and the best alternative outside that span (within the order-constrained search range), including its time, error delta and whether it falls within the selection tolerance. A null alternative means no separate moment was available. These diagnostics do not affect frame selection or pass/fail criteria. Original videos remain unchanged. This is visual-state alignment, not exact device-clock synchronization: inspect both original recordings and paired screenshots. The optional `before-after-pr.mp4` copy is sized below 10 MB for PR uploads while retaining the full-quality comparison and raw recordings. The workflow currently uses portrait 720x1280 and density 320; other orientations and iOS need separate validated coverage.

The first scenario is the treadmill/cycling FIT history regression from #6083. Future PRs can add dashboard, settings and classic/modern scenarios without duplicating emulator setup or recording code. Do not copy the history-specific expectations into unrelated scenarios. The scenario and logs must contain only synthetic or sanitized data. This workflow is opt-in and has read-only GitHub permissions; no automatic native runs for unrelated PRs and no branch-protection changes. Use trusted same-repository branches to execute scenario code. For a fork PR, contributors may propose scenario modules with their changes. Review the scenario, fixtures and any helper imports before copying the approved code into a trusted temporary test branch; download the fork PR's APK from its same-repository CI run, without executing unreviewed fork workflow code in a privileged context. Do not use `pull_request_target` to execute fork code. Keep the token read-only and do not provide secrets. Real-device before/after recordings remain valid evidence when documented with exact versions and matched settings; use a phone for animation, snapping and scrolling behavior that the emulator with animations disabled cannot reproduce. The harness must never reset a physical phone.

For accessibility, run the same scenario with `font_scale: 1.0` and `font_scale: 1.7` when relevant, or use `ui.set_font_scale()` in a case before launch. The runner verifies the actual Android system setting and saves it with API, resolution and density per variant. Case-specific configurations may vary classic/modern (`ui_modern`) and light/dark (`ui_theme_mode`). Distinct APK run IDs, API levels and font scales do not cancel each other's comparisons.

Attach `before-after-pr.mp4` and the relevant paired screenshots inline in the PR description using GitHub's attachment UI as required above; the 30-day artifact is supplemental and contains full quality originals, checkpoint data and `builds.json`. There is no automatic attachment upload in the workflow, so the contributor must complete and verify publication or report the blocker explicitly. A later, separate change to the main Android build can publish its checkout SHA directly in the APK artifact to avoid reliance on log formatting; until then the log verification fails closed.

Unit checks run when the infrastructure changes. A passing harness check or job alone is not a substitute for inspecting the real recordings. Keep the Testing section and review requirement described above.
