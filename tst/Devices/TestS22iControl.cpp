#include "../../src/devices/nordictrackifitadbbike/s22icontrol.h"
#include <cassert>
#include <vector>
#include "../../src/devices/nordictrackifitadbbike/fitproergcontrol.h"
#include "../../src/devices/nordictrackifitadbbike/s22i2117powercurve.h"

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
    // S22i uses its full native gear range, not the legacy inclination limit of 20.
    std::vector<Point> s22i = {{80, 58, 10}, {80, 90, 13}, {80, 107, 14}, {80, 220, 24}};
    assert(FitProErgControl::learnedResistance(s22i, 80, 65, 24) == 10);
    assert(FitProErgControl::learnedResistance(s22i, 80, 220, 24) == 24);
    assert(FitProErgControl::learnedResistance(s22i, 80, 220, 22) == -1);
    assert(FitProErgControl::learnedResistance(s22i, 95, 65, 24) == -1);

    // Flat readbacks from model 2117, including the reported 190 W oscillation.
    using namespace S22i2117PowerCurve;
    assert(wattsAt(16, 80) == 148);
    assert(wattsAt(16, 90) == 179);
    assert(wattsAt(17, 90) == 211);
    assert(wattsAt(16, 85) == 164);
    assert(wattsAt(15, 73) == 110);
    assert(wattsAt(9, 70) == 31);
    assert(wattsAt(11, 90) == 72);
    assert(wattsAt(14, 72) == 89);
    assert(resistance(90, 190, 24) == 16);
    assert(resistance(92, 190, 24) == 16);
    assert(resistance(90, 205, 24) == 17);
    assert(resistance(80, 148, 24) == 16);
    // Keep either adjacent gear near the midpoint, but switch for a clear improvement.
    assert(resistance(88, 190, 24, 16) == 16);
    assert(resistance(88, 190, 24, 17) == 17);
    assert(resistance(89, 190, 24, 16) == 16);
    assert(resistance(89, 190, 24, 17) == 17);
    assert(resistance(90, 190, 24, 17) == 16);
    assert(resistance(87, 160, 24, 15) == 15);
    assert(resistance(87, 160, 24, 16) == 16);
    assert(resistance(88, 160, 24, 15) == 15);
    assert(resistance(88, 160, 24, 16) == 16);
    assert(resistance(90, 205, 24, 16) == 17);
    assert(resistance(90, 190, 24, 10) == 16);
    assert(wattsAt(16, 50) == -1);
    // The extended flat ride fills the coverage needed for the 95 W block.
    assert(wattsAt(12, 70) == 54);
    assert(wattsAt(12, 88) == 82);
    assert(wattsAt(14, 90) == 128);
    // At 92 rpm both gears must be covered to avoid falling back to learned gear 11.
    assert(wattsAt(13, 92) == 107);
    for (int cadence = 85; cadence <= 92; ++cadence) {
        assert(resistance(cadence, 95, 24, 13) == 13);
    }
    assert(resistance(88, 95, 24, 12) == 13);
    assert(resistance(91, 95, 24, 12) == 12);
    assert(resistance(92, 95, 24, 12) == 12);
    assert(wattsAt(12, 50) == -1);
    assert(resistance(80, 75, 24) == 12);
    assert(resistance(50, 75, 24) == -1);
    assert(resistance(90, 190, 16) == -1);
    assert(resistance(0, 190, 24) == -1);
    assert(resistance(90, 0, 24) == -1);
    // Dec 15 high-cadence hardware traces: replay the cadence sequences that
    // previously triggered repeated learned-fallback gear hunting.
    for (int cadence : {95, 94, 99, 96, 97, 96, 97, 96, 98, 96, 98, 96, 97, 96, 96, 96, 99, 96, 97}) {
        assert(resistance(cadence, 155, 24, 14) == 14);
    }
    for (int cadence : {99, 100, 99, 98, 98, 99, 100, 99, 99, 98, 99, 99, 98, 99, 99, 98, 98, 99, 101, 102}) {
        assert(resistance(cadence, 160, 24, 14) == 14);
    }
    {
        const int cadences[] = {103, 101, 105, 104, 103, 103, 102, 102, 102, 102, 104, 104, 104, 103, 102, 102, 104, 104, 104, 104, 105, 104};
        int gear = 15;
        for (unsigned i = 0; i < sizeof(cadences) / sizeof(cadences[0]); ++i) {
            gear = resistance(cadences[i], 175, 24, gear);
            assert(gear == (i < 2 ? 15 : 14));
        }
    }
    assert(wattsAt(14, 112) == 180);
    assert(wattsAt(15, 108) == 205);
    assert(wattsAt(17, 100) == 250);
    assert(resistance(93, 95, 24, 12) == 12);
    assert(resistance(94, 95, 24, 12) == 12);
    // Missing gear 16 high-cadence coverage: never extrapolate or skip gears.
    assert(wattsAt(16, 100) == -1);
    assert(resistance(100, 220, 24, 17) == -1);
    assert(resistance(104, 220, 24, 15) == -1);
    assert(resistance(110, 220, 24) == -1);
}
