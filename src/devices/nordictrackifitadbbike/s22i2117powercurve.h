#pragma once

#include <cmath>

namespace S22i2117PowerCurve {

// Issue #6136: flat readbacks from the Dec 10 calibration rides and the ERG
// test. Keep only samples taken at least two seconds after a gear change.
// Interpolate within each gear; missing ranges use the learned fallback.
struct Point { int gear, cadence, watts; };
inline double wattsAt(int gear, int cadence) {
    static const Point points[] = {
        {1, 6, 1}, {1, 15, 1}, {1, 20, 1}, {1, 30, 3}, {1, 35, 3}, {1, 79, 10}, {1, 88, 12}, {1, 91, 13}, {1, 95, 14}, {1, 96, 14}, {1, 97, 15}, {1, 99, 15}, {1, 106, 17},
        {2, 69, 10}, {2, 70, 10}, {2, 71, 10}, {2, 87, 14}, {2, 88, 14}, {2, 89, 14}, {2, 90, 15},
        {3, 69, 11}, {3, 70, 11}, {3, 71, 11}, {3, 88, 16}, {3, 89, 16}, {3, 91, 17},
        {4, 70, 12}, {4, 88, 18}, {4, 89, 18},
        {5, 69, 14}, {5, 70, 14}, {5, 89, 21},
        {6, 71, 18}, {6, 72, 19}, {6, 73, 19}, {6, 86, 25}, {6, 88, 26}, {6, 89, 27},
        {7, 71, 22}, {7, 72, 23}, {7, 86, 31}, {7, 87, 32},
        {8, 74, 28}, {8, 75, 29}, {8, 77, 30}, {8, 84, 35}, {8, 85, 36}, {8, 86, 36}, {8, 87, 37},
        {9, 15, 3}, {9, 29, 6}, {9, 36, 9}, {9, 38, 10}, {9, 47, 16}, {9, 56, 21}, {9, 65, 27}, {9, 67, 29}, {9, 68, 29}, {9, 69, 30}, {9, 70, 31}, {9, 79, 38}, {9, 81, 39}, {9, 83, 41}, {9, 86, 44}, {9, 89, 46}, {9, 90, 47}, {9, 91, 48}, {9, 92, 49}, {9, 94, 51},
        {10, 10, 4}, {10, 21, 4}, {10, 47, 20}, {10, 68, 37}, {10, 70, 39}, {10, 71, 40}, {10, 88, 58}, {10, 89, 59},
        {11, 70, 47}, {11, 85, 66}, {11, 86, 67}, {11, 87, 68}, {11, 88, 70}, {11, 89, 71}, {11, 90, 72}, {11, 94, 78}, {11, 100, 86},
        {12, 69, 53}, {12, 70, 54}, {12, 71, 56}, {12, 88, 82}, {12, 89, 83}, {12, 90, 85}, {12, 92, 88},
        {13, 65, 59}, {13, 66, 61}, {13, 67, 62}, {13, 68, 64}, {13, 78, 81}, {13, 84, 92}, {13, 85, 94}, {13, 86, 96}, {13, 87, 98}, {13, 88, 99}, {13, 90, 103}, {13, 91, 105}, {13, 92, 107},
        {14, 70, 85}, {14, 71, 87}, {14, 72, 89}, {14, 73, 91}, {14, 74, 93}, {14, 76, 97}, {14, 82, 110}, {14, 87, 122}, {14, 88, 124}, {14, 90, 128}, {14, 92, 133},
        {15, 72, 108}, {15, 74, 112}, {15, 75, 115}, {15, 76, 117}, {15, 77, 120}, {15, 79, 125}, {15, 80, 127}, {15, 81, 130}, {15, 83, 135}, {15, 85, 140}, {15, 86, 143}, {15, 87, 146}, {15, 88, 148}, {15, 89, 151}, {15, 90, 154}, {15, 91, 156}, {15, 92, 159}, {15, 97, 173}, {15, 98, 176}, {15, 99, 179}, {15, 100, 181}, {15, 101, 184}, {15, 102, 187}, {15, 103, 190},
        {16, 67, 112}, {16, 68, 115}, {16, 69, 118}, {16, 72, 126}, {16, 74, 132}, {16, 75, 134}, {16, 77, 140}, {16, 78, 143}, {16, 79, 146}, {16, 80, 148}, {16, 81, 151}, {16, 84, 161}, {16, 85, 164}, {16, 86, 167}, {16, 87, 170}, {16, 88, 173}, {16, 89, 176}, {16, 90, 179}, {16, 91, 182}, {16, 93, 188},
        {17, 68, 136}, {17, 69, 139}, {17, 70, 142}, {17, 71, 146}, {17, 76, 162}, {17, 77, 166}, {17, 78, 169}, {17, 79, 172}, {17, 81, 179}, {17, 85, 193}, {17, 86, 197}, {17, 88, 204}, {17, 89, 208}, {17, 90, 211}, {17, 91, 215}, {17, 92, 219},
        {18, 90, 249}, {18, 91, 253}, {18, 92, 258}, {18, 93, 262},
        {19, 90, 286}, {19, 91, 291}, {19, 92, 296},
        {20, 89, 317}, {20, 91, 329}, {20, 92, 335},
        {21, 90, 367}, {21, 91, 373},
        {22, 89, 406}, {22, 90, 413}, {22, 91, 420}, {22, 92, 427},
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
    if (!lower || !upper || upper->cadence - lower->cadence > 20) return -1;
    return lower->watts + (upper->watts - lower->watts) *
        (cadence - lower->cadence) / static_cast<double>(upper->cadence - lower->cadence);
}

// Retain the actual current gear when it brackets the target and the
// alternative improves the predicted absolute error by at most 8 W.
// Large target changes and invalid/missing coverage remain unaffected.
inline int resistance(int cadence, int watts, int maxResistance, int currentGear = -1) {
    if (cadence <= 0 || watts <= 0 || maxResistance <= 0) return -1;
    constexpr double switchImprovementWatts = 8.0;
    double previous = -1;
    for (int gear = 1; gear <= maxResistance && gear <= 24; ++gear) {
        const double current = wattsAt(gear, cadence);
        if (current == watts) return gear;
        if (previous >= 0 && current >= 0 && previous <= watts && watts <= current) {
            const double lowerError = watts - previous;
            const double upperError = current - watts;
            if (currentGear == gear - 1 && lowerError <= upperError + switchImprovementWatts)
                return gear - 1;
            if (currentGear == gear && upperError <= lowerError + switchImprovementWatts)
                return gear;
            return lowerError <= upperError ? gear - 1 : gear;
        }
        previous = current;
    }
    return -1;
}

} // namespace S22i2117PowerCurve
