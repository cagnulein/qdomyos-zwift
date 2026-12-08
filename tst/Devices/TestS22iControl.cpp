#include "../../src/devices/nordictrackifitadbbike/s22icontrol.h"
#include <cassert>
#include <vector>
#include "../../src/devices/nordictrackifitadbbike/fitproergcontrol.h"

int main() {
    // Slope and resistance must both survive an FTMS simulation command.
    assert(S22iControl::inclineTarget(3.5, 4, false, true) == 3.5);
    assert(!S22iControl::discardResistanceAfterIncline(true));
    assert(!S22iControl::applyGearToIncline(true));
    assert(S22iControl::resistanceAfterGearChange(8, 5, 4) == 9);
    assert(S22iControl::resistanceAfterGearChange(8, 2, 4) == 6);
    // Existing bikes keep their prior incline and resistance routing.
    assert(S22iControl::inclineTarget(3.5, 4, false, false) == 7.5);
    assert(S22iControl::inclineTarget(3.5, 4, true, false) == 3.5);
    assert(S22iControl::discardResistanceAfterIncline(false));
    assert(S22iControl::applyGearToIncline(false));
    struct Point { int cadence, wattage, resistance; };
    std::vector<Point> samples = {{80, 200, 10}, {80, 230, 11}, {80, 210, 0}, {60, 210, 8}, {80, 210, 23}};
    assert(FitProErgControl::learnedResistance(samples, 80, 210, 22) == 10);
    assert(FitProErgControl::learnedResistance(samples, 80, 220, 22) == 11);
    assert(FitProErgControl::learnedResistance(samples, 80, 300, 22) == -1);
    assert(FitProErgControl::learnedResistance(samples, 80, 220, 10) == -1);
    assert(FitProErgControl::learnedResistance(samples, 0, 210, 22) == -1);
    assert(FitProErgControl::learnedResistance(std::vector<Point>{}, 80, 210, 22) == -1);
    // Interleaved SIM must not steal control from a recent external ERG target.
    assert(FitProErgControl::protectFromSimulation(true, true, 0));
    assert(FitProErgControl::protectFromSimulation(true, true, 5000));
    assert(FitProErgControl::protectFromSimulation(true, true, 9999));
    // Initial SIM, zero target, disconnect and explicit stop invalidate the lease.
    assert(!FitProErgControl::protectFromSimulation(true, true, -1));
    // Once external power targets stop, the next SIM packet restores free riding.
    assert(!FitProErgControl::protectFromSimulation(true, true, 10000));
    assert(!FitProErgControl::protectFromSimulation(true, true, 17000));
    // Magnet off, S10i, native ERG and unrelated devices retain their existing behavior.
    assert(!FitProErgControl::protectFromSimulation(true, false, 5000));
    assert(!FitProErgControl::protectFromSimulation(false, true, 5000));
    // S22i uses its full native gear range, not the legacy inclination limit of 20.
    std::vector<Point> s22i = {{80, 58, 10}, {80, 90, 13}, {80, 107, 14}, {80, 220, 24}};
    assert(FitProErgControl::learnedResistance(s22i, 80, 65, 24) == 10);
    assert(FitProErgControl::learnedResistance(s22i, 80, 220, 24) == 24);
    assert(FitProErgControl::learnedResistance(s22i, 80, 220, 22) == -1);
    assert(FitProErgControl::learnedResistance(s22i, 95, 65, 24) == -1);
}
