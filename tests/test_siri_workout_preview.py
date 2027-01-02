"""Regression contract of both Siri intent entry points and the native preview handoff."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
def test_siri_preview_only():
    swift = (ROOT / "src/ios/WorkoutAppIntents.swift").read_text()
    bridge = (ROOT / "src/ios/workout_ai_bridge.mm").read_text()
    header = (ROOT / "src/ios/homeform.h").read_text() if (ROOT / "src/ios/homeform.h").exists() else (ROOT / "src/homeform.h").read_text()
    assert swift.count("try queueCanonicalWorkoutFromIntent(canonicalJson)") == 2
    assert "startImmediately" not in swift and "autoStart" not in swift
    assert "Apple" not in swift
    assert "autoStart" not in bridge
    assert "startTrainingProgramFromFile" not in bridge
    assert "trainprogram_autostart_requested" not in bridge
    assert "[manager removeItemAtPath:pendingRequestPath(YES)" in bridge
    assert bridge.index("removeItemAtPath:pendingRequestPath() error:nil") < bridge.index("if (!saveWorkoutPreviewJson")
    assert "saveXML(filePath, result.rows, deviceType)" in bridge
    assert "generatedWorkoutPreviewAvailable" in bridge
    assert "device->connected() && device->deviceType() == required" in header
    main = (ROOT / "src/main.qml").read_text()
    handler = main.split("function onGeneratedWorkoutPreviewAvailable", 1)[1].split("UiMessageDialog", 1)[0]
    assert "initialWorkoutUrl: workoutUrl" in handler
    assert "trainprogram_autostart_requested()" not in handler
    for filename, url in (("TrainingProgramsList.qml", "selectedWorkoutUrl"),
                          ("TrainingProgramsListJS.qml", "pendingWorkoutUrl")):
        qml = (ROOT / "src" / filename).read_text()
        assert "rootItem.isGeneratedWorkoutPreview(" in qml
        assert ("if (!rootItem.canStartGeneratedWorkout(" + url + "))") in qml
        start = qml.split("if (!rootItem.canStartGeneratedWorkout(" + url + "))", 1)[1]
        assert start.index("return") < start.index("trainprogram_open_clicked(" + url + ")") < start.index("trainprogram_autostart_requested()")

if __name__ == "__main__":
    test_siri_preview_only()
