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
inline bool workoutSpeed(bool enabled, bool qzWorkoutActive) {
    return enabled && !qzWorkoutActive;
}
inline bool workoutIncline(bool enabled, bool qzWorkoutIncline) {
    return enabled && !qzWorkoutIncline;
}
inline bool terrainIncline(bool enabled, bool qzWorkoutIncline, bool recentWorkoutIncline) {
    return enabled && !qzWorkoutIncline && !recentWorkoutIncline;
}
}
#endif
