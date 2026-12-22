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
    // A queued result from the previously selected terrain mode is discarded.
    assert(sameTerrainMode(false, false));
    assert(sameTerrainMode(true, true));
    assert(!sameTerrainMode(false, true));
    assert(!sameTerrainMode(true, false));
    // Disabled modes never issue commands; expiry restores terrain fallback.
    assert(!workoutSpeed(false, false));
    assert(!workoutIncline(false, false));
    assert(!terrainIncline(false, false, false));
    assert(!terrainIncline(true, false, true));
    assert(terrainIncline(true, false, false));
    // Exercise the stateful coordinator across real source transitions.
    Coordinator coordinator;
    auto speed = coordinator.workout(true, false, false, true, 9.9, false, 0);
    assert(speed.speed && speed.speedValue == 9.9 && !speed.incline);
    auto ground = coordinator.terrain(true, false, true, false, false, 3.0);
    assert(!ground.speed && ground.incline && ground.inclineValue == 3.0);
    assert(!coordinator.terrain(true, false, true, false, false, 3.0).incline);
    auto target = coordinator.workout(true, false, false, true, 9.9, true, 6.0);
    assert(!target.speed && target.incline && target.inclineValue == 6.0);
    assert(!coordinator.terrain(true, false, true, false, false, 4.0).incline);
    // One or two missing readings do not transfer the incline source.
    coordinator.workout(true, false, false, false, 0, false, 0);
    coordinator.workout(true, false, false, false, 0, false, 0);
    assert(!coordinator.terrain(true, false, true, false, false, 4.0).incline);
    coordinator.workout(true, false, false, false, 0, false, 0);
    assert(coordinator.terrain(true, false, true, false, false, 4.0).incline);
    // A QZ/Intervals session owns speed; an explicit QZ incline owns incline.
    auto qz = coordinator.workout(true, true, true, true, 10.0, true, 6.0);
    assert(!qz.speed && !qz.incline);
    assert(!coordinator.terrain(true, true, true, false, false, 5.0).incline);
    // QZ speed with no incline lets terrain supply incline, when no workout target is present.
    coordinator.reset();
    qz = coordinator.workout(true, true, false, true, 10.0, false, 0);
    assert(!qz.speed && !qz.incline);
    assert(coordinator.terrain(true, false, true, false, false, 5.0).incline);
    // A stale portal read and disabled modes must not dispatch commands.
    assert(!coordinator.terrain(true, false, false, false, true, 8.0).incline);
    assert(!coordinator.terrain(false, false, false, true, true, 8.0).incline);
    auto disabled = coordinator.workout(false, false, false, true, 10, true, 5);
    assert(!disabled.speed && !disabled.incline);
    // A new physical device resets the source and duplicate-suppression state.
    coordinator.reset();
    assert(coordinator.workout(true, false, false, true, 9.9, false, 0).speed);

}
