# Accessibility and screen-reader diagnostics

These checks identify whether a control is discoverable, can be activated through the screen reader, and actually reaches the fitness machine. Do not ask a user to turn off assistive technology just to make a report. Test treadmill controls only with the belt stopped and nobody standing on it.

## VoiceOver announces Start or Stop, but activating it does nothing

### Provide first

- QZ version/build, iPhone or iPad model, iOS version, and whether VoiceOver is enabled.
- The exact screen and control name VoiceOver announces. Can focus reach **Start** and **Stop**? What happens with a normal VoiceOver double-tap: no response, a QZ confirmation dialog, or a command without physical machine movement?
- Check separately whether QZ's speed/incline controls respond and whether the treadmill's **physical** Start/Stop controls work. Report each result; do not infer that a silent QZ button means Bluetooth is disconnected.

### If still unclear

- Report the exact gesture and outcome of a second activation attempt. In one confirmed test, a **double long-press** activated Start/Stop when a normal double-tap did not; this distinguishes gesture handling from missing treadmill control.
- If feasible, provide a short screen recording or a step-by-step description of VoiceOver focus, announcements, and whether a QZ confirmation prompt appears.
- Only request a QZ debug log if the button seems to activate but the machine fails to respond; a purely inaccessible gesture may leave no device-control event in the log.

### Why it matters

- QZ's Start and Stop are declared as accessible buttons in the QML interface, but being announced is not proof that the screen-reader activation triggers their click handlers.
- A working speed/incline command with nonfunctional Start/Stop activation points to a different layer than a complete loss of treadmill communication.

## VoiceOver focus moves through settings, but controls cannot be edited

### Provide first

- QZ version, iOS version, iPhone/iPad model, and the exact QZ settings page.
- Name the control (checkbox, text field, dropdown), what VoiceOver announces, and whether a normal double-tap changes its value or opens an editor.
- Say whether VoiceOver focus moves to an off-screen option while the **visible settings page fails to scroll**, jumps back to the top, or whether the page scrolls but the control still cannot be activated. For a long expanded section, compare one-finger sequential focus navigation and three-finger vertical scrolling separately.

- For a dropdown, report the saved value, whether the list opens at that value, whether VoiceOver focus enters the list or returns to the Back button, and whether a different value can be selected. A click sound is not proof that the list opened.

### If still unclear

- Provide a short sequence of gestures, the initial and final control value, and—if possible—a screen recording showing visible scrolling versus VoiceOver focus movement.
- For a text or numeric field, report whether double-tap opens the correct keyboard or moves focus elsewhere; compare what is announced before editing, inside the editor, when deleting/typing characters, and when invoking the VoiceOver Edit rotor. Use non-sensitive sample text.
- Check whether the same type of control behaves differently on another settings page or the other device used for testing. Do not send credentials or personal data from text fields.
- Collect a QZ debug log only if a setting appears to save but the resulting machine behavior is wrong; UI focus/scrolling defects may not be represented in Bluetooth logs.

- Compare the same gestures in the existing interface and the affected interface where accessible. Test one-finger sequential navigation, three-finger page scrolling (including spoken page number and first item), and dropdown activation independently; report the exact announcement and focus destination.

### Why it matters

- VoiceOver navigation, scrolling a QML settings view, and activating a checkbox/text field are distinct interactions.
- Identifying which step fails is more useful for reproducing an accessibility defect than collecting unrelated fitness-machine logs.
- A reviewed Modern-interface test confirmed stable scrolling and page announcements while tile-order and gender dropdowns still returned focus to Back and never opened. Validate each interaction independently rather than treating improved scrolling as confirmation that all editors work.

## Android settings switches appear disabled or do not respond in right-to-left layouts

### Provide first

- QZ build, Android version, device model, and the **system display language and layout direction** (left-to-right or right-to-left).
- Identify the exact settings page and switch that cannot be changed. Describe whether the switch itself is unresponsive or only the surrounding row/label does not respond; include a screenshot without account details.
- Check whether other switches on the same page respond, and whether the problem appeared after changing phones or language. Do not assume a purchase or license problem based on an icon beside a setting.

### If still unclear

- Without changing other QZ options, compare the same switch with Android's system language temporarily set to English (left-to-right), then restore the original language. Report whether tapping the **switch thumb/track itself** works in each layout.
- If the difference is repeatable, provide a short screen recording showing the exact tap location and resulting switch state in both layouts. Record QZ and Android versions; a Bluetooth debug log is not the first diagnostic for a UI hit-target issue.

### Why it matters

- Android right-to-left layout can mirror the position of a switch, so its visual position and touch target must be distinguished from an unavailable setting or failed license restoration.
- In a confirmed support comparison, a setting that seemed inaccessible after changing phones became usable when the system language was switched to English. That isolates a possible layout/touch interaction; it does **not** establish which QML component causes it.

## Android TalkBack or Voice Access cannot edit or search settings reliably

### Provide first

- Device and Android version, exact QZ build (including test APK if relevant), Classic or Modern interface if known, and the assistive technologies in use (TalkBack, Voice Access, or both).
- Name the exact field or screen (settings search, a text field, or a confirmation button). State the spoken label and announcement before and after activation with TalkBack's double-tap; distinguish silence from an announced editable field.
- Identify the input method: onscreen keyboard, Voice Access commands, or a physical Bluetooth keyboard. For a physical keyboard, report its model, language/layout and whether the field was activated before typing.
- Describe separately whether text enters correctly, search results update, editing can be ended, and Save/OK produces audible confirmation or a persistent setting change. Use harmless sample text rather than account details.

### If still unclear

- Compare the same input method in one other QZ field, if accessible, and report the exact action or spoken command and the observed result. Do not assume a keyboard failure in one field occurs in all fields.
- For unidentified elements, report their spoken label, role, and the preceding/following controls in TalkBack focus order. Check whether a spoken switch label corresponds to the focused control, whether double-tap changes the announced state, and whether Save persists that state after reopening. For top-bar actions and workout Start/Delete buttons, record the labels, focus order and any confirmation or feedback; do not require a potentially destructive action just to identify a control. If a test APK download is itself inaccessible, offer an accessible direct download of the same verified artifact where available. A step-by-step account is sufficient; do not require screenshots or require assistive technology to be disabled.
- If already back on a working build, identify the earlier test build and describe the behavior from memory rather than requiring reinstallation solely to answer intake questions.
- If settings search finds a field that sequential TalkBack focus skips, report the exact search term, spoken result and neighboring focus targets separately. If a startup dialog obscures Start, record its title, button selected, focus order and whether it returns after fully restarting QZ. A recurring Peloton authentication prompt was reported even when Peloton was not used; the proposed dismissal/persistence comparison was not yet verified.

### Why it matters

- Focus, editable-field accessibility semantics, physical keyboard input, Voice Access actions, search filtering and spoken save confirmation are separate stages. QZ's QML UI exposes accessible roles and actions, so the exact control and activation method matter more than a Bluetooth fitness-machine log.
- In a reviewed Android case, the search and text-field problems were reproduced by another tester; the physical keyboard issue still needed a separate comparison. The reported keyboard layout, interface and activation gesture made that investigation more specific without assuming a fix. A subsequent TalkBack/Voice Access report identified non-activating switches and unnamed toolbar actions; development changes were available but had not yet been validated by that tester.
- A later Android comparison reported that direct traversal in both Modern and Classic failed before reaching useful General Options fields; Voice Access editing could not even be tested. Support verified the distributed APK but the reported installed version differed from the intended manifest. Check installed build/package identity and installer outcome before attributing the new focus regression to that revision (see [test-build verification](test-builds.md#the-downloaded-android-apk-matches-but-qz-still-behaves-like-an-older-build)). Do not request repeated editing tests until focus navigation and actual version are established.
- In a follow-up, the tester reported top-level controls were missing from sequential TalkBack focus in the Modern UI but usable in the previous interface. Record that distinction separately from unavailable XML files. Support reproduced reading version/build information in its own Modern menu by scrolling the menu with a two-finger gesture after the last visible item, then continuing sequential focus; the same navigation on the affected device and exact installed build were still unconfirmed. Keep an accessible fallback interface for the workout workflow rather than requiring further reinstallations or disabling TalkBack.

## VoiceOver accepts a text edit, but the setting reverts after saving

### Provide first

- Give the exact QZ build, interface language, iOS/iPadOS version, settings page and field type (numeric or text).
- Report what VoiceOver announces when focusing the field, activating it, and focusing the individual Save/OK button and the section-level Save button. Distinguish the two buttons.
- Describe whether the keyboard actually opens, whether the existing value is announced, whether the replacement can be entered, and whether the keyboard offers Done or Return. Do not assume a numeric keypad has either key.
- After saving, leave Settings and reopen the same page **without restarting QZ**. Report whether the new value is already lost or is lost only after a full restart.

### If still unclear

- Compare the field's individual Save action with the section Save action, using a reversible, non-sensitive test value. If the keyboard has Done/Return, report the result of using it before Save; if it does not, skip that step rather than requiring keyboard confirmation.
- Check whether a toggle switch in another settings section persists after leaving and reopening Settings. Restore any test settings afterward.
- Report actual persistence separately from audible or visual save feedback. A spoken confirmation alone is not proof that the new value was stored.

### Why it matters

- A field can open a keyboard without committing its edited value. Losing the value immediately on reopening a page is different from losing it only after restarting the app.
- A reviewed iOS test found that a numeric field reverted even after both save buttons were activated, whereas toggle changes persisted. The numeric keypad had no Done/Return key. A subsequent test build was confirmed to retain the numeric value after either save action and reopening Settings. Editing announcements, rotor actions and scrolling still needed separate validation; persistence does not prove that the entire control is accessible.

## VoiceOver can stop a workout, but cannot read the summary

### Provide first

- Exact QZ build, iOS/iPadOS version, interface language and VoiceOver state.
- Report whether Stop is announced, activates correctly, and opens the summary. Identify which elements VoiceOver can focus (Back/Close, statistics, charts) and which are visually present but skipped.
- If speech language is also wrong, identify whether this affects periodic workout announcements, interactive button labels or the selected voice/accent; report the interface and system language separately.

### If still unclear

- Use a short safe session and describe the focus order on the resulting summary. If possible, provide a cropped screen recording or a gesture-by-gesture description. Do not require the user to disable VoiceOver to reproduce the issue.
- When testing an accessibility update, compare the affected summary with the preceding build and separately verify the working Stop action, any removed inactive controls, numeric-setting persistence, and spoken language.

### Why it matters

- Successfully activating Stop and opening a visually populated summary does not prove its content is exposed to the accessibility tree.
- A reviewed iOS beta fixed French speech and numeric saving, and Stop worked, but only Back was accessible on the resulting summary. This is separate evidence of a remaining summary-navigation issue, not a failure of workout recording or all speech functions.
