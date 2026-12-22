#include "../../src/windows_ocr_priority.h"
#include <cassert>
using namespace windows_ocr_priority;
int main() {
    // Zwift workout speed with terrain fallback, then a workout incline.
    assert(workoutSpeed(true, false));
    assert(terrainIncline(true, false, false));
    assert(workoutIncline(true, false));
    assert(!terrainIncline(true, false, true));
    // QZ/Intervals workout owns speed and explicit incline; terrain may fill absent incline.
    assert(!workoutSpeed(true, true));
    assert(!workoutIncline(true, true));
    assert(!terrainIncline(true, true, false));
    assert(terrainIncline(true, false, false));
    // Missing reads must be consecutive; processing failures do not update this state.
    WorkoutInclinePresence presence;
    presence.update(true);
    presence.update(false);
    presence.update(false);
    assert(presence.active);
    presence.update(true);
    presence.update(false);
    presence.update(false);
    assert(presence.active);
    presence.update(false);
    assert(!presence.active);
    presence.update(true);
    presence.reset();
    assert(!presence.active);
    // Disabled modes never issue commands; expiry restores terrain fallback.
    assert(!workoutSpeed(false, false));
    assert(!workoutIncline(false, false));
    assert(!terrainIncline(false, false, false));
    assert(!terrainIncline(true, false, true));
    assert(terrainIncline(true, false, false));
}
