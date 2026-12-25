#ifndef WINDOWS_OCR_PRIORITY_H
#define WINDOWS_OCR_PRIORITY_H

// A QZ workout owns speed and any explicit incline in its current row.
// A recent Zwift workout incline takes priority over terrain OCR.
namespace windows_ocr_priority {
// Require several clean reads without an explicit target before terrain takes over.
struct WorkoutInclinePresence {
    bool active = false;
    unsigned int missing = 0;
    void update(bool valid) {
        if (valid) { active = true; missing = 0; }
        else if (active && ++missing >= 3) { active = false; missing = 0; }
    }
    void reset() { active = false; missing = 0; }
};
inline bool sameTerrainMode(bool sampledClimbPortal, bool currentClimbPortal) {
    return sampledClimbPortal == currentClimbPortal;
}
inline bool workoutSpeed(bool enabled, bool qzWorkoutActive) {
    return enabled && !qzWorkoutActive;
}
inline bool workoutIncline(bool enabled, bool qzWorkoutIncline) {
    return enabled && !qzWorkoutIncline;
}
inline bool terrainIncline(bool enabled, bool qzWorkoutIncline, bool recentWorkoutIncline) {
    return enabled && !qzWorkoutIncline && !recentWorkoutIncline;
}
struct Commands {
    bool speed = false;
    double speedValue = 0;
    bool incline = false;
    double inclineValue = 0;
};

// State shared by both OCR readers. The caller must discard results from old
// devices and old terrain modes before passing them here.
class Coordinator {
  public:
    void reset() { *this = Coordinator(); }
    Commands workout(bool enabled, bool qzActive, bool qzIncline,
                     bool speedValid, double speed, bool inclineValid, double incline) {
        Commands out;
        if (!enabled) { lastSpeed = -1; presence.reset(); return out; }
        presence.update(inclineValid);
        if (qzActive) lastSpeed = -1;
        if (qzIncline) lastInclineSource = 0;
        if (speedValid && workoutSpeed(enabled, qzActive) && speed != lastSpeed) {
            out.speed = true; out.speedValue = speed; lastSpeed = speed;
        }
        if (inclineValid && workoutIncline(enabled, qzIncline) &&
            (lastInclineSource != 2 || lastIncline != incline)) {
            out.incline = true; out.inclineValue = incline;
            lastInclineSource = 2; lastIncline = incline;
        }
        return out;
    }
    Commands terrain(bool enabled, bool qzIncline, bool workoutEnabled,
                     bool sampledPortal, bool currentPortal, double incline) {
        Commands out;
        if (!sameTerrainMode(sampledPortal, currentPortal)) return out;
        if (qzIncline) lastInclineSource = 0;
        if (terrainIncline(enabled, qzIncline, workoutEnabled && presence.active) &&
            (lastInclineSource != 1 || lastIncline != incline)) {
            out.incline = true; out.inclineValue = incline;
            lastInclineSource = 1; lastIncline = incline;
        }
        return out;
    }
  private:
    WorkoutInclinePresence presence;
    double lastSpeed = -1;
    int lastInclineSource = 0;
    double lastIncline = 0;
};

}
#endif
