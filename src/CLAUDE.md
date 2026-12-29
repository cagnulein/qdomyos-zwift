when you add a setting remember:
- you have to add always as the last settings declared in the settings.qml
- if you have to add a setting also on another qml file, you need also to declare it there always putting as the last one
- in the qzsettings.cpp there is a allsettingscount that must be updated if you add a setting
- in settings-catalog.json the "settingCount" field must match the number of entries in the "settings" array (the pre-commit hook updates it automatically, but verify if committing without the hook)

For every user-visible UI change (including changes in C++ to displayed values), follow the root [AGENTS.md](../AGENTS.md) requirement for native before/after visual validation and the [visual PR validation guide](../docs/android-testing/visual-pr-validation.md). Include inspected real-app recordings, screenshots and functional assertions in the PR; do not claim readiness when the evidence is pending or blocked.
