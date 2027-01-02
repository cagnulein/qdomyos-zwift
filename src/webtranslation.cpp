#include "webtranslation.h"

#include <QCoreApplication>
#include <QLocale>

namespace {
struct WebTranslationEntry {
    const char *key;
    const char *source;
};

// An entry with a disambiguation: QT_TRANSLATE_NOOP3 gives {source, disambiguation} - the plural forms of a
// spoken unit share one English text. A table of its own: the entries above stay {key, source}
struct WebTranslationText {
    const char *source;
    const char *disambiguation;
};

struct WebTranslationEntryWithComment {
    const char *key;
    WebTranslationText text;
};

constexpr const char *context = "WebTranslations";

const WebTranslationEntry entries[] = {
    {"common.ok", QT_TRANSLATE_NOOP("WebTranslations", "OK")},
    {"common.cancel", QT_TRANSLATE_NOOP("WebTranslations", "Cancel")},
    {"common.confirm", QT_TRANSLATE_NOOP("WebTranslations", "Confirm")},
    {"common.input", QT_TRANSLATE_NOOP("WebTranslations", "Input")},
    {"common.alert", QT_TRANSLATE_NOOP("WebTranslations", "Alert")},
    {"common.save", QT_TRANSLATE_NOOP("WebTranslations", "Save")},
    {"common.delete", QT_TRANSLATE_NOOP("WebTranslations", "Delete")},
    {"common.load", QT_TRANSLATE_NOOP("WebTranslations", "Load")},
    {"common.refresh", QT_TRANSLATE_NOOP("WebTranslations", "Refresh")},
    {"common.clear", QT_TRANSLATE_NOOP("WebTranslations", "Clear")},
    {"common.new", QT_TRANSLATE_NOOP("WebTranslations", "New")},
    {"common.back", QT_TRANSLATE_NOOP("WebTranslations", "Back")},
    {"common.copy", QT_TRANSLATE_NOOP("WebTranslations", "Copy")},
    {"common.copyLower", QT_TRANSLATE_NOOP("WebTranslations", "copy")},
    {"common.del", QT_TRANSLATE_NOOP("WebTranslations", "Del")},
    {"common.decrease", QT_TRANSLATE_NOOP("WebTranslations", "Decrease")},
    {"common.increase", QT_TRANSLATE_NOOP("WebTranslations", "Increase")},
    {"common.yes", QT_TRANSLATE_NOOP("WebTranslations", "Yes")},
    {"common.no", QT_TRANSLATE_NOOP("WebTranslations", "No")},
    {"device.bike", QT_TRANSLATE_NOOP("WebTranslations", "Bike")},
    {"device.treadmill", QT_TRANSLATE_NOOP("WebTranslations", "Treadmill")},
    {"device.elliptical", QT_TRANSLATE_NOOP("WebTranslations", "Elliptical")},
    {"device.rower", QT_TRANSLATE_NOOP("WebTranslations", "Rower")},
    {"device.jumprope", QT_TRANSLATE_NOOP("WebTranslations", "Jump Rope")},
    {"device.stairclimber", QT_TRANSLATE_NOOP("WebTranslations", "Stair Climber")},
    {"workoutEditor.title", QT_TRANSLATE_NOOP("WebTranslations", "Workout Editor")},
    {"workoutEditor.name", QT_TRANSLATE_NOOP("WebTranslations", "Name")},
    {"workoutEditor.newWorkoutPlaceholder", QT_TRANSLATE_NOOP("WebTranslations", "New workout")},
    {"workoutEditor.device", QT_TRANSLATE_NOOP("WebTranslations", "Device")},
    {"workoutEditor.pasteXml", QT_TRANSLATE_NOOP("WebTranslations", "Paste XML")},
    {"workoutEditor.saveStart", QT_TRANSLATE_NOOP("WebTranslations", "Save & Start")},
    {"workoutEditor.advanced", QT_TRANSLATE_NOOP("WebTranslations", "Advanced")},
    {"workoutEditor.addInterval", QT_TRANSLATE_NOOP("WebTranslations", "Add Interval")},
    {"workoutEditor.repeatSelection", QT_TRANSLATE_NOOP("WebTranslations", "Repeat Selection")},
    {"workoutEditor.repeatHint", QT_TRANSLATE_NOOP("WebTranslations", "Select consecutive rows to repeat them quickly.")},
    {"workoutEditor.workoutPreview", QT_TRANSLATE_NOOP("WebTranslations", "Workout Preview")},
    {"workoutEditor.total", QT_TRANSLATE_NOOP("WebTranslations", "Total:")},
    {"workoutEditor.intervals", QT_TRANSLATE_NOOP("WebTranslations", "Intervals:")},
    {"workoutEditor.offlineModeChangesNotSaved", QT_TRANSLATE_NOOP("WebTranslations", "Offline mode: changes not saved")},
    {"workoutEditor.selectSavedWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Select saved workout")},
    {"workoutEditor.noSavedWorkouts", QT_TRANSLATE_NOOP("WebTranslations", "No saved workouts")},
    {"workoutEditor.label", QT_TRANSLATE_NOOP("WebTranslations", "Label")},
    {"workoutEditor.duration", QT_TRANSLATE_NOOP("WebTranslations", "Duration")},
    {"workoutEditor.distance", QT_TRANSLATE_NOOP("WebTranslations", "Distance")},
    {"workoutEditor.speed", QT_TRANSLATE_NOOP("WebTranslations", "Speed")},
    {"workoutEditor.pace", QT_TRANSLATE_NOOP("WebTranslations", "Pace")},
    {"workoutEditor.incline", QT_TRANSLATE_NOOP("WebTranslations", "Incline")},
    {"workoutEditor.resistance", QT_TRANSLATE_NOOP("WebTranslations", "Resistance")},
    {"workoutEditor.cadence", QT_TRANSLATE_NOOP("WebTranslations", "Cadence")},
    {"workoutEditor.power", QT_TRANSLATE_NOOP("WebTranslations", "Power")},
    {"workoutEditor.forceSpeed", QT_TRANSLATE_NOOP("WebTranslations", "Force Speed")},
    //: Workout editor field (treadmill): what the machine changes to keep the heart rate in the target zone during this interval.
    {"workoutEditor.pidHrMode", QT_TRANSLATE_NOOP("WebTranslations", "HR PID actuator")},
    //: Workout editor, "HR PID actuator" option: use the global "PID HR actuator" setting.
    {"workoutEditor.pidHrModeDefault", QT_TRANSLATE_NOOP("WebTranslations", "Default")},
    {"workoutEditor.pidHrModeSpeed", QT_TRANSLATE_NOOP("WebTranslations", "Speed")},
    {"workoutEditor.pidHrModeInclination", QT_TRANSLATE_NOOP("WebTranslations", "Inclination")},
    {"workoutEditor.fan", QT_TRANSLATE_NOOP("WebTranslations", "Fan")},
    {"workoutEditor.pelotonResistance", QT_TRANSLATE_NOOP("WebTranslations", "Peloton Res.")},
    //: Workout editor field: interval in seconds between heart-rate based adjustments of the machine (1-60 s). Avoid technical words like "loop".
    {"workoutEditor.hrLoop", QT_TRANSLATE_NOOP("WebTranslations", "HR Loop (s)")},
    {"workoutEditor.hrZone", QT_TRANSLATE_NOOP("WebTranslations", "HR Zone")},
    {"workoutEditor.hrMin", QT_TRANSLATE_NOOP("WebTranslations", "HR Min")},
    {"workoutEditor.hrMax", QT_TRANSLATE_NOOP("WebTranslations", "HR Max")},
    {"workoutEditor.minSpeed", QT_TRANSLATE_NOOP("WebTranslations", "Min Speed")},
    {"workoutEditor.maxSpeed", QT_TRANSLATE_NOOP("WebTranslations", "Max Speed")},
    {"workoutEditor.maxInclination", QT_TRANSLATE_NOOP("WebTranslations", "Max Incline")},
    {"workoutEditor.maxResistance", QT_TRANSLATE_NOOP("WebTranslations", "Max Resistance")},
    {"workoutEditor.ramp", QT_TRANSLATE_NOOP("WebTranslations", "Ramp")},
    {"workoutEditor.powerRampUnit", QT_TRANSLATE_NOOP("WebTranslations", "Ramp Unit")},
    //: Workout editor, caption of the first of two fields: the target ("Speed", "Incline"...) changes from this value to another one during the interval. The second field is "to".
    {"workoutEditor.rampFrom", QT_TRANSLATE_NOOP("WebTranslations", "{name}, from")},
    //: Workout editor, caption of the second of two fields, after "Speed, from": the value at the end of the interval. A unit follows: "to (km/h)".
    {"workoutEditor.rampTo", QT_TRANSLATE_NOOP("WebTranslations", "to")},
    //: Workout editor, tooltip of a button next to a target, after its name: "Speed: change gradually" (from one value to another during the interval).
    {"workoutEditor.rampToggle", QT_TRANSLATE_NOOP("WebTranslations", "change gradually")},
    //: Workout editor, shown under a target after a tap on its button "change gradually" in an interval without a duration (it has a distance or waits for the Lap button). "Duration" is a field of the interval.
    {"workoutEditor.rampNeedsDuration", QT_TRANSLATE_NOOP("WebTranslations", "Needs a duration: the value changes over time")},
    {"workoutEditor.strokeRate", QT_TRANSLATE_NOOP("WebTranslations", "Stroke Rate")},
    {"workoutEditor.strokesPerMinute", QT_TRANSLATE_NOOP("WebTranslations", "Strokes/min")},
    {"workoutEditor.speedMph", QT_TRANSLATE_NOOP("WebTranslations", "Speed (mph)")},
    {"workoutEditor.speedKmh", QT_TRANSLATE_NOOP("WebTranslations", "Speed (km/h)")},
    {"workoutEditor.inclinePercent", QT_TRANSLATE_NOOP("WebTranslations", "Incline (%)")},
    {"workoutEditor.cadenceRpm", QT_TRANSLATE_NOOP("WebTranslations", "Cadence (rpm)")},
    {"workoutEditor.powerW", QT_TRANSLATE_NOOP("WebTranslations", "Power (W)")},
    {"workoutEditor.rampPercent", QT_TRANSLATE_NOOP("WebTranslations", "Ramp (%)")},
    {"workoutEditor.offlineLoadSaveStartDisabled", QT_TRANSLATE_NOOP("WebTranslations", "Offline mode: load/save/start disabled")},
    {"workoutEditor.intervalAdded", QT_TRANSLATE_NOOP("WebTranslations", "Interval added")},
    {"workoutEditor.removeAllIntervals", QT_TRANSLATE_NOOP("WebTranslations", "Remove all intervals?")},
    {"workoutEditor.offlineCannotDelete", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot delete workouts")},
    {"workoutEditor.offlineCannotLoad", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot load workouts")},
    {"workoutEditor.offlineCannotSave", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot save workouts")},
    {"workoutEditor.offlineCannotStart", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot start workouts")},
    {"workoutEditor.offlineCannotReadClipboard", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot read clipboard")},
    {"workoutEditor.selectWorkoutLoad", QT_TRANSLATE_NOOP("WebTranslations", "Select a workout to load")},
    {"workoutEditor.selectWorkoutDelete", QT_TRANSLATE_NOOP("WebTranslations", "Select a workout to delete")},
    {"workoutEditor.offlineCannotRefresh", QT_TRANSLATE_NOOP("WebTranslations", "Offline: cannot refresh list")},
    {"workoutEditor.environmentNotAvailable", QT_TRANSLATE_NOOP("WebTranslations", "Environment not available")},
    {"workoutEditor.cannotLoadProgramList", QT_TRANSLATE_NOOP("WebTranslations", "Cannot load program list")},
    {"workoutEditor.cannotFindWorkoutFile", QT_TRANSLATE_NOOP("WebTranslations", "Cannot find workout file")},
    {"workoutEditor.newWorkoutReady", QT_TRANSLATE_NOOP("WebTranslations", "New workout ready")},
    {"workoutEditor.workoutEmptyCannotRead", QT_TRANSLATE_NOOP("WebTranslations", "Workout is empty or cannot be read")},
    {"workoutEditor.unableLoadWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Unable to load workout")},
    {"workoutEditor.unablePasteClipboard", QT_TRANSLATE_NOOP("WebTranslations", "Unable to paste XML from clipboard")},
    {"workoutEditor.clipboardXmlEmpty", QT_TRANSLATE_NOOP("WebTranslations", "Clipboard XML is empty or cannot be read")},
    {"workoutEditor.workoutPastedClipboard", QT_TRANSLATE_NOOP("WebTranslations", "Workout pasted from clipboard")},
    {"workoutEditor.deleteWorkoutConfirm", QT_TRANSLATE_NOOP("WebTranslations", "Are you sure you want to delete \"{name}\"? This cannot be undone.")},
    {"workoutEditor.deleteWorkoutTitle", QT_TRANSLATE_NOOP("WebTranslations", "Delete Workout")},
    {"workoutEditor.failedDeleteWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Failed to delete workout")},
    {"workoutEditor.unableDeleteWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Unable to delete workout")},
    {"workoutEditor.selectInterval", QT_TRANSLATE_NOOP("WebTranslations", "Select interval")},
    {"workoutEditor.intervalNumber", QT_TRANSLATE_NOOP("WebTranslations", "Interval {number}")},
    {"workoutEditor.cannotRemoveOnlyInterval", QT_TRANSLATE_NOOP("WebTranslations", "Cannot remove the only interval")},
    {"workoutEditor.saveFailed", QT_TRANSLATE_NOOP("WebTranslations", "Save failed")},
    {"workoutEditor.savedName", QT_TRANSLATE_NOOP("WebTranslations", "Saved {name}")},
    {"workoutEditor.workoutFileNotReady", QT_TRANSLATE_NOOP("WebTranslations", "Workout file not ready, please try again")},
    {"workoutEditor.unableSaveWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Unable to save workout")},
    {"workoutEditor.workoutStarted", QT_TRANSLATE_NOOP("WebTranslations", "Workout started")},
    {"workoutEditor.addAtLeastOneInterval", QT_TRANSLATE_NOOP("WebTranslations", "Add at least one interval")},
    {"workoutEditor.invalidDuration", QT_TRANSLATE_NOOP("WebTranslations", "Invalid duration in intervals")},
    {"workoutEditor.enableDurationOrDistance", QT_TRANSLATE_NOOP("WebTranslations", "Enable duration or enter a valid distance")},
    {"workoutEditor.selectConsecutiveFirst", QT_TRANSLATE_NOOP("WebTranslations", "Select one or more consecutive intervals first")},
    {"workoutEditor.selectionMustBeConsecutive", QT_TRANSLATE_NOOP("WebTranslations", "Selection must be consecutive")},
    {"workoutEditor.repeatBlockPrompt", QT_TRANSLATE_NOOP("WebTranslations", "Repeat block how many times (total cycles)?")},
    {"workoutEditor.repeatCancelled", QT_TRANSLATE_NOOP("WebTranslations", "Repeat cancelled")},
    {"workoutEditor.enterNumberGreaterThanOne", QT_TRANSLATE_NOOP("WebTranslations", "Enter a number greater than 1")},
    {"workoutEditor.errorRepeatingSelection", QT_TRANSLATE_NOOP("WebTranslations", "Error repeating selection: {message}")},
    {"workoutEditor.blockRepeatedTimes", QT_TRANSLATE_NOOP("WebTranslations", "Block repeated {times} times")},
    {"workoutEditor.loadedName", QT_TRANSLATE_NOOP("WebTranslations", "Loaded {name}")},
    {"workoutEditor.deletedName", QT_TRANSLATE_NOOP("WebTranslations", "Deleted {name}")},
    {"workoutEditor.untitledWorkout", QT_TRANSLATE_NOOP("WebTranslations", "Untitled Workout")},
    {"workoutEditor.time", QT_TRANSLATE_NOOP("WebTranslations", "Time")},
    {"workoutEditor.durationValue", QT_TRANSLATE_NOOP("WebTranslations", "Duration {value}")},
    {"workoutEditor.intervalsCount", QT_TRANSLATE_NOOP("WebTranslations", "{count} intervals")},
    // Names read by a screen reader (TalkBack, VoiceOver) in the workout editor, not shown on screen
    {"workoutEditor.workoutNameLabel", QT_TRANSLATE_NOOP("WebTranslations", "Workout name")},
    {"workoutEditor.deviceTypeLabel", QT_TRANSLATE_NOOP("WebTranslations", "Workout device type")},
    {"workoutEditor.newWorkoutLabel", QT_TRANSLATE_NOOP("WebTranslations", "Create a new workout")},
    {"workoutEditor.pasteXmlLabel", QT_TRANSLATE_NOOP("WebTranslations", "Paste XML from the Clipboard to the Workout Editor")},
    {"workoutEditor.saveWorkoutLabel", QT_TRANSLATE_NOOP("WebTranslations", "Save workout")},
    {"workoutEditor.saveStartLabel", QT_TRANSLATE_NOOP("WebTranslations", "Save workout and start it")},
    {"workoutEditor.advancedLabel", QT_TRANSLATE_NOOP("WebTranslations", "Show advanced interval fields")},
    {"workoutEditor.controlsLabel", QT_TRANSLATE_NOOP("WebTranslations", "Workout editor controls")},
    {"workoutEditor.addIntervalLabel", QT_TRANSLATE_NOOP("WebTranslations", "Add interval")},
    {"workoutEditor.repeatSelectionLabel", QT_TRANSLATE_NOOP("WebTranslations", "Repeat selected intervals")},
    {"workoutEditor.clearIntervalsLabel", QT_TRANSLATE_NOOP("WebTranslations", "Clear all intervals")},
    {"workoutEditor.chartLabel", QT_TRANSLATE_NOOP("WebTranslations", "Workout preview chart")},
    {"workoutEditor.legendLabel", QT_TRANSLATE_NOOP("WebTranslations", "Chart legend")},
    {"workoutEditor.programsLabel", QT_TRANSLATE_NOOP("WebTranslations", "Saved workout programs")},
    {"workoutEditor.loadProgramLabel", QT_TRANSLATE_NOOP("WebTranslations", "Load selected workout program")},
    {"workoutEditor.deleteProgramLabel", QT_TRANSLATE_NOOP("WebTranslations", "Delete selected workout program")},
    {"workoutEditor.refreshProgramsLabel", QT_TRANSLATE_NOOP("WebTranslations", "Refresh workout program list")},
    //: Screen reader name; {number} is the interval number (1, 2, ...)
    {"workoutEditor.selectIntervalLabel", QT_TRANSLATE_NOOP("WebTranslations", "Select interval {number}")},
    //: Screen reader name; {number} is the interval number (1, 2, ...)
    {"workoutEditor.moveIntervalUpLabel", QT_TRANSLATE_NOOP("WebTranslations", "Move interval {number} up")},
    //: Screen reader name; {number} is the interval number (1, 2, ...)
    {"workoutEditor.moveIntervalDownLabel", QT_TRANSLATE_NOOP("WebTranslations", "Move interval {number} down")},
    //: Screen reader name; {number} is the interval number (1, 2, ...)
    {"workoutEditor.copyIntervalLabel", QT_TRANSLATE_NOOP("WebTranslations", "Copy interval {number}")},
    //: Screen reader name; {number} is the interval number (1, 2, ...)
    {"workoutEditor.deleteIntervalLabel", QT_TRANSLATE_NOOP("WebTranslations", "Delete interval {number}")},
    //: Screen reader name of a field checkbox; {field} is the field name (Duration, Power (W)...), {number} the interval number
    {"workoutEditor.enableFieldLabel", QT_TRANSLATE_NOOP("WebTranslations", "Enable {field} for interval {number}")},
    //: Screen reader name of a field; {field} is the field name (Duration, Power (W)...), {number} the interval number
    {"workoutEditor.fieldLabel", QT_TRANSLATE_NOOP("WebTranslations", "{field} for interval {number}")},
    //: Screen reader name of the - button; {field} is the field name (Duration, Power (W)...), {number} the interval number
    {"workoutEditor.decreaseFieldLabel", QT_TRANSLATE_NOOP("WebTranslations", "Decrease {field} for interval {number}")},
    //: Screen reader name of the + button; {field} is the field name (Duration, Power (W)...), {number} the interval number
    {"workoutEditor.increaseFieldLabel", QT_TRANSLATE_NOOP("WebTranslations", "Increase {field} for interval {number}")},
    //: Screen reader description of the chart; {name} is the workout name, {count} the number of intervals, {duration} like 0:45:00
    {"workoutEditor.chartDescription", QT_TRANSLATE_NOOP("WebTranslations", "{name} preview chart. {count} intervals. Total duration {duration}.")},
    {"common.dialogInputLabel", QT_TRANSLATE_NOOP("WebTranslations", "Dialog input")},
    {"trainingBrowser.title", QT_TRANSLATE_NOOP("WebTranslations", "Training Programs Browser")},
    {"trainingBrowser.filter", QT_TRANSLATE_NOOP("WebTranslations", "Filter:")},
    {"trainingBrowser.searchPlaceholder", QT_TRANSLATE_NOOP("WebTranslations", "Search...")},
    {"trainingBrowser.selectWorkoutPreview", QT_TRANSLATE_NOOP("WebTranslations", "Select a workout to preview")},
    {"trainingBrowser.otherFolders", QT_TRANSLATE_NOOP("WebTranslations", "Other Folders")},
    {"trainingBrowser.startWorkoutQuestion", QT_TRANSLATE_NOOP("WebTranslations", "Start Workout?")},
    {"trainingBrowser.autoStartQuestion", QT_TRANSLATE_NOOP("WebTranslations", "Do you want to automatically start this workout?")},
    {"chart.title", QT_TRANSLATE_NOOP("WebTranslations", "Line Chart")},
    {"chart.timeSeconds", QT_TRANSLATE_NOOP("WebTranslations", "Time (seconds)")},
    {"chart.value", QT_TRANSLATE_NOOP("WebTranslations", "Value")},
    {"chart.cadenceRpmUpper", QT_TRANSLATE_NOOP("WebTranslations", "Cadence (RPM)")},
    {"chart.inclinationPercent", QT_TRANSLATE_NOOP("WebTranslations", "Inclination (%)")},
    {"chart.totalElevationGain", QT_TRANSLATE_NOOP("WebTranslations", "Total Elevation Gain")},
    //: Workout charts: before the chips that put the selected metrics together on one chart.
    {"chart.onOneChart", QT_TRANSLATE_NOOP("WebTranslations", "On one chart:")},
    //: Chart summary: average power during the workout, in watts.
    {"chart.avgOutput", QT_TRANSLATE_NOOP("WebTranslations", "Avg Output")},
    //: Chart summary: maximum power during the workout, in watts.
    {"chart.maxOutput", QT_TRANSLATE_NOOP("WebTranslations", "Max Output")},
    //: Chart summary: total work done during the workout, shown in kJ (energy), not power in watts.
    {"chart.totalOutput", QT_TRANSLATE_NOOP("WebTranslations", "Total Output")},
    {"chart.calories", QT_TRANSLATE_NOOP("WebTranslations", "Calories")},
    {"chart.avgCadence", QT_TRANSLATE_NOOP("WebTranslations", "AVG Cadence")},
    {"chart.maxCadence", QT_TRANSLATE_NOOP("WebTranslations", "Max Cadence")},
    {"chart.avgResistance", QT_TRANSLATE_NOOP("WebTranslations", "AVG Resistance")},
    {"chart.avgHeartRate", QT_TRANSLATE_NOOP("WebTranslations", "AVG Heart Rate")},
    {"chart.maxHeartRate", QT_TRANSLATE_NOOP("WebTranslations", "Max Heart Rate")},
    {"chart.avgSpeed", QT_TRANSLATE_NOOP("WebTranslations", "AVG Speed")},
    {"chart.maxSpeed", QT_TRANSLATE_NOOP("WebTranslations", "Max Speed")},
    {"chart.watts", QT_TRANSLATE_NOOP("WebTranslations", "Watts")},
    {"chart.requestedWatts", QT_TRANSLATE_NOOP("WebTranslations", "Req. Watts")},
    {"chart.targetResistanceShort", QT_TRANSLATE_NOOP("WebTranslations", "Target R.")},
    {"chart.targetCadenceShort", QT_TRANSLATE_NOOP("WebTranslations", "Target C.")},
    {"chart.targetSpeedKmh", QT_TRANSLATE_NOOP("WebTranslations", "Target Speed (km/h)")},
    {"chart.targetSpeedMph", QT_TRANSLATE_NOOP("WebTranslations", "Target Speed (mph)")},
    {"chart.targetIncline", QT_TRANSLATE_NOOP("WebTranslations", "Target Incline")},
    {"chart.heartRate", QT_TRANSLATE_NOOP("WebTranslations", "Heart Rate")},
    {"chart.resistanceVsTarget", QT_TRANSLATE_NOOP("WebTranslations", "Resistance vs Target Resistance")},
    {"chart.pelotonResistanceVsTarget", QT_TRANSLATE_NOOP("WebTranslations", "Peloton Resistance vs Target Peloton Resistance")},
    {"chart.cadenceVsTarget", QT_TRANSLATE_NOOP("WebTranslations", "Cadence vs Target Cadence")},
    {"chart.powerDistribution", QT_TRANSLATE_NOOP("WebTranslations", "Power Distribution")},
    {"chart.speedAndInclination", QT_TRANSLATE_NOOP("WebTranslations", "Speed and Inclination")},
    {"chart.heartDistribution", QT_TRANSLATE_NOOP("WebTranslations", "Heart Rate Distribution")},
    //: Chart title: the best average power the user held for 5 seconds, 1 minute, 20 minutes and so on.
    {"chart.powerCurve", QT_TRANSLATE_NOOP("WebTranslations", "Power Curve")},
    {"chart.pace", QT_TRANSLATE_NOOP("WebTranslations", "Pace")},
    //: Duration on the power curve axis, for example "15 s". Keep {value}.
    {"chart.secondsValue", QT_TRANSLATE_NOOP("WebTranslations", "{value} s")},
    //: Duration on the power curve axis, for example "20 min". Keep {value}.
    {"chart.minutesValue", QT_TRANSLATE_NOOP("WebTranslations", "{value} min")},
    {"chart.wattAvgValue", QT_TRANSLATE_NOOP("WebTranslations", "Watt AVG: {value}")},
    {"chart.wattMaxValue", QT_TRANSLATE_NOOP("WebTranslations", "Watt MAX: {value}")},
    {"chart.heartRateAvgValue", QT_TRANSLATE_NOOP("WebTranslations", "Heart Rate AVG: {value}")},
    {"chart.heartRateMaxValue", QT_TRANSLATE_NOOP("WebTranslations", "Heart Rate MAX: {value}")},
    {"chart.zoneNumber", QT_TRANSLATE_NOOP("WebTranslations", "zone {number}")},
    {"chart.powerZoneShort", QT_TRANSLATE_NOOP("WebTranslations", "power z{number}")},
    {"chart.heartZoneShort", QT_TRANSLATE_NOOP("WebTranslations", "heart z{number}")},
    {"chart.hrAboveBpm", QT_TRANSLATE_NOOP("WebTranslations", "HR >{value} bpm")},
    {"chart.hrBelowBpm", QT_TRANSLATE_NOOP("WebTranslations", "HR <{value} bpm")},
    {"unit.w", QT_TRANSLATE_NOOP("WebTranslations", "W")},
    {"unit.kj", QT_TRANSLATE_NOOP("WebTranslations", "kJ")},
    {"unit.kcal", QT_TRANSLATE_NOOP("WebTranslations", "kcal")},
    {"unit.km", QT_TRANSLATE_NOOP("WebTranslations", "km")},
    {"unit.mi", QT_TRANSLATE_NOOP("WebTranslations", "mi")},
    {"unit.rpm", QT_TRANSLATE_NOOP("WebTranslations", "rpm")},
    {"unit.bpm", QT_TRANSLATE_NOOP("WebTranslations", "bpm")},
    {"unit.kmh", QT_TRANSLATE_NOOP("WebTranslations", "km/h")},
    {"unit.mph", QT_TRANSLATE_NOOP("WebTranslations", "mph")},
    {"unit.minPerKm", QT_TRANSLATE_NOOP("WebTranslations", "min/km")},
    {"unit.minPerMi", QT_TRANSLATE_NOOP("WebTranslations", "min/mi")},
    {"unit.level", QT_TRANSLATE_NOOP("WebTranslations", "lvl")},
    {"unit.spm", QT_TRANSLATE_NOOP("WebTranslations", "spm")},
    {"chart.paceMarathon", QT_TRANSLATE_NOOP("WebTranslations", "Marathon")},
    {"chart.paceHalfMarathon", QT_TRANSLATE_NOOP("WebTranslations", "Half Marathon")},
    {"chart.pace10k", QT_TRANSLATE_NOOP("WebTranslations", "10K")},
    {"chart.pace5k", QT_TRANSLATE_NOOP("WebTranslations", "5K")},
    {"chart.pace1Mile", QT_TRANSLATE_NOOP("WebTranslations", "1 Mile")},
    {"chart.fullScreen", QT_TRANSLATE_NOOP("WebTranslations", "Full screen")},
    {"chart.exitFullScreen", QT_TRANSLATE_NOOP("WebTranslations", "Exit full screen")},
    {"chart.swipeHint", QT_TRANSLATE_NOOP("WebTranslations", "Swipe left or right to switch charts")},
    //: Spoken by VoiceOver and TalkBack after the chart title: the length of the workout, for example "duration 32:10". Keep {value}.
    {"chart.a11yDuration", QT_TRANSLATE_NOOP("WebTranslations", "duration {value}")},
    //: Spoken by VoiceOver and TalkBack for a line of a chart, for example "average 150, max 310". Keep {avg} and {max}.
    {"chart.a11yAverageMax", QT_TRANSLATE_NOOP("WebTranslations", "average {avg}, max {max}")},
    //: Spoken by VoiceOver and TalkBack for the pace chart, where a lower value is better: "average 5:30 min/km, best 4:50 min/km". Keep {avg} and {best}.
    {"chart.a11yAverageBest", QT_TRANSLATE_NOOP("WebTranslations", "average {avg}, best {best}")},
    //: Spoken by VoiceOver and TalkBack for a chart without any values, for example resistance on a treadmill.
    {"chart.a11yNoData", QT_TRANSLATE_NOOP("WebTranslations", "no data")},
    //: Read by the screen reader for the play button of a full screen chart: the charts then change by themselves.
    {"chart.startAutoSwitch", QT_TRANSLATE_NOOP("WebTranslations", "Switch charts automatically")},
    //: Read by the screen reader for the pause button of a full screen chart.
    {"chart.stopAutoSwitch", QT_TRANSLATE_NOOP("WebTranslations", "Stop switching charts automatically")},
    {"floating.pelotonWorkoutProgress", QT_TRANSLATE_NOOP("WebTranslations", "Peloton Workout in progress!")},
    {"floating.followResistanceQuestion", QT_TRANSLATE_NOOP("WebTranslations", "Do you want to follow the resistance?")},
    {"floating.avg", QT_TRANSLATE_NOOP("WebTranslations", "AVG")},
    {"floating.max", QT_TRANSLATE_NOOP("WebTranslations", "MAX")},
    {"floating.total", QT_TRANSLATE_NOOP("WebTranslations", "TOTAL")},
    //: Short uppercase label between the - and + buttons in the floating window: Peloton time offset (shift against the Peloton class timeline).
    {"floating.offset", QT_TRANSLATE_NOOP("WebTranslations", "OFFSET")},
    {"floating.notAvailable", QT_TRANSLATE_NOOP("WebTranslations", "N/A")},
    //: Short uppercase tile label in the floating window: Peloton power zone. "P." stands for Peloton.
    {"floating.powerZone", QT_TRANSLATE_NOOP("WebTranslations", "P.ZONE")},
    //: Short uppercase tile label in the floating window: Peloton resistance. "P." stands for Peloton.
    {"floating.pelotonResistance", QT_TRANSLATE_NOOP("WebTranslations", "P.RESISTANCE")},
    //: Short uppercase tile label in the floating window: total work done during the workout, shown in kJ (energy), not power in watts.
    {"floating.totalOutput", QT_TRANSLATE_NOOP("WebTranslations", "TOT.OUTPUT")},
    {"floating.elapsed", QT_TRANSLATE_NOOP("WebTranslations", "ELAPSED")},
    {"floating.remainingTime", QT_TRANSLATE_NOOP("WebTranslations", "REM.TIME")},
    //: Short uppercase tile label in the floating window: Peloton time offset (how far QZ is shifted against the Peloton class timeline). "P." stands for Peloton.
    {"floating.pelotonOffset", QT_TRANSLATE_NOOP("WebTranslations", "P.OFFSET")},
    {"floating.gears", QT_TRANSLATE_NOOP("WebTranslations", "GEARS")},
    {"floating.next", QT_TRANSLATE_NOOP("WebTranslations", "NEXT")},
    //: Short uppercase button label in the floating window: starts a new lap (calls Lap()), it does not clear or reset anything.
    {"floating.clear", QT_TRANSLATE_NOOP("WebTranslations", "CLEAR")},
    {"floating.gearMinus", QT_TRANSLATE_NOOP("WebTranslations", "GEAR -")},
    {"floating.gearPlus", QT_TRANSLATE_NOOP("WebTranslations", "GEAR +")},
    //: Status chip over the metrics of the floating window opened in a web browser: the page has lost its connection to QZ (for example, QZ was closed), so the numbers shown are not live.
    {"floating.noConnection", QT_TRANSLATE_NOOP("WebTranslations", "No connection to QZ")},
    //: Second line of the tooltip of the full screen button of the floating window opened in a web browser on a computer: the keys that zoom the page, so more or fewer tiles fit. %1 is the key Ctrl (or the Command key symbol on a Mac); keep %1+ and %1- as they are.
    {"floating.zoomHint", QT_TRANSLATE_NOOP("WebTranslations", "%1+ / %1-: larger or smaller tiles")},
    //: Name of the button and of the menu that choose how the floating window opened in a web browser lays out the metrics (tiles, compact rows or the original table); the tooltip of the button adds the current one: "Layout: Tiles".
    {"floating.layout", QT_TRANSLATE_NOOP("WebTranslations", "Layout")},
    //: Item of the Layout menu of the floating window in a web browser: the page picks tiles or compact rows by itself, by the size of the window.
    {"floating.layoutAuto", QT_TRANSLATE_NOOP("WebTranslations", "Auto")},
    //: Second line of the Auto item of the Layout menu of the floating window in a web browser.
    {"floating.layoutAutoHint", QT_TRANSLATE_NOOP("WebTranslations", "Tiles or compact rows by the size of the window")},
    //: Item of the Layout menu of the floating window in a web browser: each metric in a large card, as on the main screen of the app.
    {"floating.layoutTiles", QT_TRANSLATE_NOOP("WebTranslations", "Tiles")},
    //: Second line of the Tiles item of the Layout menu of the floating window in a web browser.
    {"floating.layoutTilesHint", QT_TRANSLATE_NOOP("WebTranslations", "Large tiles, as the main screen of QZ")},
    //: Item of the Layout menu of the floating window in a web browser: one line per metric, in the colours of the app.
    {"floating.layoutCompact", QT_TRANSLATE_NOOP("WebTranslations", "Compact")},
    //: Second line of the Compact item of the Layout menu of the floating window in a web browser; Classic is the name of the next item.
    {"floating.layoutCompactHint", QT_TRANSLATE_NOOP("WebTranslations", "One line per metric, as dense as Classic")},
    //: Item of the Layout menu of the floating window in a web browser: the original table of the page, as before the modern look.
    {"floating.layoutClassic", QT_TRANSLATE_NOOP("WebTranslations", "Classic")},
    //: Second line of the Classic item of the Layout menu of the floating window in a web browser.
    {"floating.layoutClassicHint", QT_TRANSLATE_NOOP("WebTranslations", "The original table")},
    {"floating.selectMetricsToDisplay", QT_TRANSLATE_NOOP("WebTranslations", "Select metrics to display")},
    {"floating.selectMetrics", QT_TRANSLATE_NOOP("WebTranslations", "Select Metrics")},
    //: Read by a screen reader only: the button of the metrics bar of the floating window that opens and closes the panel with Start, Stop, Lap and the other buttons.
    {"floating.controls", QT_TRANSLATE_NOOP("WebTranslations", "Controls")},
    {"floating.fullControls", QT_TRANSLATE_NOOP("WebTranslations", "Full Controls")},
    {"floating.close", QT_TRANSLATE_NOOP("WebTranslations", "Close")},
    {"floating.startPause", QT_TRANSLATE_NOOP("WebTranslations", "Start/Pause")},
    {"floating.stop", QT_TRANSLATE_NOOP("WebTranslations", "Stop")},
    {"floating.autoResistance", QT_TRANSLATE_NOOP("WebTranslations", "Auto Resistance")},
    {"metric.speed", QT_TRANSLATE_NOOP("WebTranslations", "SPEED")},
    {"metric.incline", QT_TRANSLATE_NOOP("WebTranslations", "INCLINE")},
    {"metric.pace", QT_TRANSLATE_NOOP("WebTranslations", "PACE")},
    {"metric.elevationShort", QT_TRANSLATE_NOOP("WebTranslations", "ELEV.")},
    {"metric.cadence", QT_TRANSLATE_NOOP("WebTranslations", "CADENCE")},
    {"metric.pulse", QT_TRANSLATE_NOOP("WebTranslations", "PULSE")},
    {"metric.power", QT_TRANSLATE_NOOP("WebTranslations", "POWER")},
    {"metric.resistance", QT_TRANSLATE_NOOP("WebTranslations", "RESISTANCE")},
    {"metric.calories", QT_TRANSLATE_NOOP("WebTranslations", "CALORIES")},
    {"metric.distance", QT_TRANSLATE_NOOP("WebTranslations", "DISTANCE")},
    {"metric.speedTitle", QT_TRANSLATE_NOOP("WebTranslations", "Speed")},
    {"metric.cadenceTitle", QT_TRANSLATE_NOOP("WebTranslations", "Cadence")},
    {"metric.heart", QT_TRANSLATE_NOOP("WebTranslations", "Heart")},
    {"metric.caloriesTitle", QT_TRANSLATE_NOOP("WebTranslations", "Calories")},
    {"metric.odometer", QT_TRANSLATE_NOOP("WebTranslations", "Odometer")},
    {"metric.watt", QT_TRANSLATE_NOOP("WebTranslations", "Watt")},
    {"metric.elapsed", QT_TRANSLATE_NOOP("WebTranslations", "Elapsed")},
    {"metric.inclinationTitle", QT_TRANSLATE_NOOP("WebTranslations", "Inclination")},
    {"metric.resistanceTitle", QT_TRANSLATE_NOOP("WebTranslations", "Resistance")},
    {"metric.altitude", QT_TRANSLATE_NOOP("WebTranslations", "Altitude")},
    {"metric.elevationTitle", QT_TRANSLATE_NOOP("WebTranslations", "Elevation")},
    {"workoutEditor.enterNumber", QT_TRANSLATE_NOOP("WebTranslations", "Enter a number")},
    {"workoutEditor.allowedRange", QT_TRANSLATE_NOOP("WebTranslations", "Allowed range: {min} to {max}")},
    {"workoutEditor.minimum", QT_TRANSLATE_NOOP("WebTranslations", "Minimum: {min}")},
    {"workoutEditor.maximum", QT_TRANSLATE_NOOP("WebTranslations", "Maximum: {max}")},
    {"workoutEditor.durationFormat", QT_TRANSLATE_NOOP("WebTranslations", "Enter the duration as hh:mm:ss")},
    {"workoutEditor.durationZero", QT_TRANSLATE_NOOP("WebTranslations", "The duration must be longer than 0")},
    {"workoutEditor.paceFormat", QT_TRANSLATE_NOOP("WebTranslations", "Enter the pace as mm:ss, at least 1:00")},
    {"workoutEditor.fixField", QT_TRANSLATE_NOOP("WebTranslations", "Interval {number}, {field}: {error}")},
    //: Shown over the 2D map of a GPX workout while its background (the streets, downloaded from OpenStreetMap) does not come: there is no internet. The route itself is still drawn.
    {"map.needsInternet", QT_TRANSLATE_NOOP("WebTranslations", "The map background needs the internet")},
};

const WebTranslationEntryWithComment spokenEntries[] = {
    // For a screen reader (VoiceOver, TalkBack): the full form of a short label or unit on the screen,
    // which a speech synthesizer can read as another word. The screen keeps the short form
    //: Spoken by a screen reader for the chart summary label "Avg Output": the full words, no abbreviation.
    {"chart.avgOutputSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average output"), nullptr}},
    //: Spoken by a screen reader for the chart summary label "AVG Cadence": the full words, no abbreviation.
    {"chart.avgCadenceSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average cadence"), nullptr}},
    //: Spoken by a screen reader for the chart summary label "AVG Resistance": the full words, no abbreviation.
    {"chart.avgResistanceSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average resistance"), nullptr}},
    //: Spoken by a screen reader for the chart summary label "AVG Heart Rate": the full words, no abbreviation.
    {"chart.avgHeartRateSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average heart rate"), nullptr}},
    //: Spoken by a screen reader for the chart summary label "AVG Speed": the full words, no abbreviation.
    {"chart.avgSpeedSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average speed"), nullptr}},
    //: Spoken by a screen reader for the text under the power chart "Watt AVG: {value}": the full words, no abbreviation.
    {"chart.wattAvgValueSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average power: {value}"), nullptr}},
    //: Spoken by a screen reader for the text under the heart rate chart "Heart Rate AVG: {value}": the full words, no abbreviation.
    {"chart.heartRateAvgValueSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "Average heart rate: {value}"), nullptr}},
    //: Spoken by a screen reader for "{value} kJ", when the number takes the plural category "one" of this language (CLDR: 1 in English, 1, 21, 31 in Ukrainian). Full words.
    {"unit.kjSpoken.one", {QT_TRANSLATE_NOOP("WebTranslations", "{value} kilojoule"), nullptr}},
    //: Spoken by a screen reader for "{value} kJ", plural category "few" of this language (CLDR: 2-4, 22-24 in Ukrainian). A language without it: as the "other" form.
    {"unit.kjSpoken.few", QT_TRANSLATE_NOOP3("WebTranslations", "{value} kilojoules", "plural category few")},
    //: Spoken by a screen reader for "{value} kJ", plural category "many" of this language (CLDR: 0, 5-20, 25-30 in Ukrainian). A language without it: as the "other" form.
    {"unit.kjSpoken.many", QT_TRANSLATE_NOOP3("WebTranslations", "{value} kilojoules", "plural category many")},
    //: Spoken by a screen reader for "{value} kJ", plural category "other" of this language (CLDR: 0, 2, 5 in English; a fraction, 12.5, in Ukrainian). Full words.
    {"unit.kjSpoken.other", QT_TRANSLATE_NOOP3("WebTranslations", "{value} kilojoules", "plural category other")},
    //: Spoken by a screen reader for "{value} bpm" (heart rate), when the number takes the plural category "one" of this language (CLDR: 1 in English, 1, 21, 31 in Ukrainian). Full words.
    {"unit.bpmSpoken.one", {QT_TRANSLATE_NOOP("WebTranslations", "{value} beat per minute"), nullptr}},
    //: Spoken by a screen reader for "{value} bpm" (heart rate), plural category "few" of this language (CLDR: 2-4, 22-24 in Ukrainian). A language without it: as the "other" form.
    {"unit.bpmSpoken.few", QT_TRANSLATE_NOOP3("WebTranslations", "{value} beats per minute", "plural category few")},
    //: Spoken by a screen reader for "{value} bpm" (heart rate), plural category "many" of this language (CLDR: 0, 5-20, 25-30 in Ukrainian). A language without it: as the "other" form.
    {"unit.bpmSpoken.many", QT_TRANSLATE_NOOP3("WebTranslations", "{value} beats per minute", "plural category many")},
    //: Spoken by a screen reader for "{value} bpm" (heart rate), plural category "other" of this language (CLDR: 0, 2, 5 in English; a fraction in Ukrainian). Full words.
    {"unit.bpmSpoken.other", QT_TRANSLATE_NOOP3("WebTranslations", "{value} beats per minute", "plural category other")},
    //: Spoken by a screen reader for "{value} lvl" (the average resistance level of a workout, for example "level 12"): the full word, no abbreviation. The word goes before the number, so it takes no plural form.
    {"unit.levelSpoken", {QT_TRANSLATE_NOOP("WebTranslations", "level {value}"), nullptr}},
    //: The title of the chart pages (after a workout, the history, the live charts): a screen reader says it as the name of the page. As the "Charts" item of the app menu.
    {"page.charts", {QT_TRANSLATE_NOOP("WebTranslations", "Charts"), nullptr}},
    //: The title of the map page: a screen reader says it as the name of the page.
    {"page.map", {QT_TRANSLATE_NOOP("WebTranslations", "Map"), nullptr}},
    //: The title of the page with the list of training programs: a screen reader says it as the name of the page.
    {"page.trainingPrograms", {QT_TRANSLATE_NOOP("WebTranslations", "Training Programs"), nullptr}},
};
} // namespace

QJsonObject WebTranslation::translations() {
    QJsonObject out;
    for (const WebTranslationEntry &entry : entries) {
        out[QString::fromLatin1(entry.key)] = QCoreApplication::translate(context, entry.source);
    }
    for (const WebTranslationEntryWithComment &entry : spokenEntries) {
        out[QString::fromLatin1(entry.key)] =
            QCoreApplication::translate(context, entry.text.source, entry.text.disambiguation);
    }
    // The code of the language of the translation (uk, pt_BR), not shown: the pages pick the plural forms of
    // the spoken units (unit.*Spoken) by it. The text-to-speech voice of homeform is chosen by the same string
    out[QStringLiteral("qz.languageCode")] = QCoreApplication::translate("homeform", "en", "TTS voice language").trimmed();
    return out;
}

// The start of a workout as the pages show it is QDateTime::toString(), Qt::TextDate: in Qt 5 the short
// names of the day and the month of the system locale ("ср груд. 17 14:05:12 2026"), which a screen reader
// reads as they are. This is the same moment in words, in the language of the translation (as the units
// above): "середа, 17 грудня 2026 р., 14:05"
QString WebTranslation::spokenDateTime(const QDateTime &time) {
    if (!time.isValid())
        return QString();
    const QLocale locale(QCoreApplication::translate("homeform", "en", "TTS voice language").trimmed());
    return locale.toString(time.date(), QLocale::LongFormat) + QStringLiteral(", ") +
           locale.toString(time.time(), QLocale::ShortFormat);
}
