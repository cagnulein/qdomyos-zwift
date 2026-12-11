#pragma once

#include <cmath>

namespace S22i2117PowerCurve {

// Console readbacks at actual 0% incline from issue #6136, 2026-12-10.
// Positive cadence/power, at least two seconds after the last gear change.
// This is deliberately incomplete: do not infer missing gears 9–14 or
// extrapolate beyond measured cadence ranges.
struct Point { int gear, cadence, watts; };
inline double wattsAt(int gear, int cadence) {
    static const Point points[] = {
        {1, 21, 1}, {1, 51, 5}, {1, 86, 12}, {1, 89, 12}, {1, 91, 13}, {1, 95, 14}, {1, 96, 14}, {1, 97, 15}, {1, 101, 16}, {1, 108, 17},
        {2, 70, 10}, {2, 71, 10}, {2, 86, 14}, {2, 87, 14}, {2, 88, 14}, {2, 89, 14}, {2, 90, 15},
        {3, 69, 11}, {3, 70, 11}, {3, 71, 11}, {3, 88, 16}, {3, 89, 16}, {3, 90, 17}, {3, 91, 17},
        {4, 70, 12}, {4, 88, 18}, {4, 89, 18},
        {5, 69, 14}, {5, 70, 14}, {5, 89, 21},
        {6, 70, 18}, {6, 71, 18}, {6, 73, 19}, {6, 87, 26}, {6, 88, 26}, {6, 89, 27},
        {7, 71, 22}, {7, 72, 23}, {7, 86, 31}, {7, 87, 32},
        {8, 74, 28}, {8, 75, 29}, {8, 77, 30}, {8, 83, 34}, {8, 86, 36}, {8, 87, 37},
        {15, 72, 108}, {15, 73, 110}, {15, 74, 112}, {15, 75, 115}, {15, 76, 117}, {15, 77, 120}, {15, 78, 122}, {15, 79, 125}, {15, 80, 127}, {15, 81, 130}, {15, 82, 132}, {15, 83, 135}, {15, 85, 140}, {15, 88, 148}, {15, 89, 151},
        {16, 67, 112}, {16, 68, 115}, {16, 69, 118}, {16, 70, 121}, {16, 73, 129}, {16, 74, 132}, {16, 75, 134}, {16, 77, 140}, {16, 78, 143}, {16, 79, 146}, {16, 80, 148}, {16, 81, 151}, {16, 84, 161}, {16, 86, 167}, {16, 87, 170}, {16, 88, 173}, {16, 89, 176}, {16, 90, 179}, {16, 92, 185},
        {17, 68, 136}, {17, 69, 139}, {17, 70, 142}, {17, 71, 146}, {17, 72, 149}, {17, 76, 162}, {17, 77, 166}, {17, 78, 169}, {17, 79, 172}, {17, 80, 176}, {17, 84, 190}, {17, 86, 197}, {17, 87, 201}, {17, 88, 204}, {17, 89, 208}, {17, 90, 211}, {17, 91, 215}, {17, 92, 219},
        {18, 90, 249}, {18, 91, 253}, {18, 92, 258}, {18, 93, 262},
        {19, 90, 286}, {19, 91, 291}, {19, 92, 296},
        {20, 91, 329}, {20, 92, 335},
        {21, 90, 367}, {21, 91, 373},
        {22, 89, 406}, {22, 91, 420}, {22, 92, 427},
        {23, 88, 444}, {23, 89, 451},
        {24, 39, 131}, {24, 47, 180}, {24, 62, 278}, {24, 70, 339}, {24, 84, 454}, {24, 89, 497}, {24, 90, 505},
    };
    const Point *lower = nullptr, *upper = nullptr;
    for (const auto &point : points) {
        if (point.gear != gear) continue;
        if (point.cadence == cadence) return point.watts;
        if (point.cadence < cadence) lower = &point;
        if (point.cadence > cadence) { upper = &point; break; }
    }
    // Avoid long interpolation spans as well as extrapolation.
    if (!lower || !upper || upper->cadence - lower->cadence > 20) return -1;
    return lower->watts + (upper->watts - lower->watts) *
        (cadence - lower->cadence) / static_cast<double>(upper->cadence - lower->cadence);
}

// A target must be an exact measured/interpolated value or bracketed by
// adjacent native gears. Never jump across an unmeasured gear.
inline int resistance(int cadence, int watts, int maxResistance) {
    if (cadence <= 0 || watts <= 0 || maxResistance <= 0) return -1;
    double previous = -1;
    for (int gear = 1; gear <= maxResistance && gear <= 24; ++gear) {
        const double current = wattsAt(gear, cadence);
        if (current == watts) return gear;
        if (previous >= 0 && current >= 0 && previous <= watts && watts <= current)
            return watts - previous <= current - watts ? gear - 1 : gear;
        previous = current;
    }
    return -1;
}

} // namespace S22i2117PowerCurve
