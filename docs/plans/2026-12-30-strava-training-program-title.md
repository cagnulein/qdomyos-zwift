# Strava training program title implementation plan

**Goal:** Offer a default-off option beside the Strava suffix to include the loaded training program name in the Strava activity title only.

**Approach:** Trace workout loading, replacement, resume and manual FIT upload separately. Preserve the existing title and Peloton precedence when disabled; do not attach the current program to an unrelated historical FIT upload. Reuse an authoritative program name tied to the workout, not an unrelated saved-file path. Do not change other integrations.

1. Add focused regression tests for default-off, enabled with and without a loaded named program, program replacement/clear, and unrelated historical uploads; run the tests red before implementation.
2. Implement the smallest lifecycle-safe naming change at the Strava upload boundary; preserve existing suffix, date and Peloton title behavior.
3. Append the new persisted property, add its C++ setting/default and catalog mappings, and place a switch beside the Strava suffix.
4. Run focused tests and all three settings validators; use a single-core shadow build. Audit the final diff and obtain independent review if available.
5. Create a draft PR if native before/after visual evidence cannot be captured; document the blocker, exact testing and `Reference: customer support request`. Never publish private correspondence. Verify remote metadata and CI. Do not merge or send email.

## Lifecycle findings

- `homeform::trainprogram_open_clicked` replaces the program and assigns `stravaWorkoutName` from the filename even if a FIT is rejected. That name is also cleared on a new workout in `Start_inner`, although the loaded program is restarted there. It is therefore not a sufficient source of truth by itself.
- `gpx_open_clicked` also assigns `stravaWorkoutName`; `trainprogram_zwo_loaded` instead assigns `stravaPelotonActivityName`. Other paths replace `trainProgram`, including Peloton and recovery. Avoid stale name leakage across replacements and preserve existing Peloton handling.
- `strava_upload_file` handles both the current workout (`strava_upload_file_prepare`) and arbitrary historical FIT uploads (near line 15185). A live program name must never be attached unconditionally to the latter.
- Recovery serializes a `WorkoutSnapshot` and its `trainprogram::State`; investigate how to associate the name with restored program state before making claims about restart support.

## Implementation evidence (local, incomplete)

- Worktree base `cdb6b4a70ded6a9fe7b277d188a9e0924fa1ce83`; no commit or push.
- Added default-off setting, current-upload-only title, program-object title and optional snapshot field. Stop captures the title before rows are cleared for deferred RPE uploads. Peloton branch and historical FIT call keep their previous title path.
- `python3 tst/ToolTests/test_strava_program_title.py`: 1 test passed; compiles the formatter extracted verbatim from production with Qt Core. Red run failed because formatter was absent. This is not an end-to-end lifecycle test.
- `python3 tools/check_settings_catalog.py origin/master`: 1157 settings validated; `python3 tools/check_settings_property_order.py origin/master`: pass; `python3 tools/check_settings_fields.py`: 196 fields, 0 errors; `git diff --check`: pass.
- One-core shadow build blocked at qmake: `Project ERROR: Unknown module(s) in QT: serialport`. The snapshot round-trip test was extended but could not be built or run. Lifecycle replacement/clear, delayed upload and resume still need automated integration coverage; no native Android before/after visual validation was performed. Do not treat this patch as verified or ready to merge.
