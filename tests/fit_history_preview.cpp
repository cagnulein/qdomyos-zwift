#include "fithistorygrade.h"
#include <cassert>
#include <cmath>
#include <iostream>

static void near(double actual, double expected, double tolerance = 0.00001) {
    assert(std::isfinite(actual) && std::abs(actual - expected) <= tolerance);
}

int main() {
    FitHistoryGrade g;
    const double na = FitHistoryGrade::missing();
    assert(std::isnan(g.add(0, 0)));
    assert(std::isnan(g.add(5, 0.2)));
    near(g.add(10, 0.4), 4);
    assert(std::isnan(g.add(10, 0.4))); // pause
    near(g.add(15, 0.6), 4);
    assert(std::isnan(g.add(20, na))); // missing altitude clears window
    assert(std::isnan(g.add(25, 1)));
    near(g.add(35, 0.5), -5);
    assert(std::isnan(g.add(0, 0))); // distance reset
    near(g.add(5, 0, 12.5), 12.5); // explicit grade takes priority
    near(g.add(10, 0), 0);
    near(g.add(10, 0, -2.5), -2.5);
    assert(std::isnan(g.add(na, 0)));
    assert(std::isnan(g.add(20, 1)));

    // Feed the same production estimator into the real browser page. Quantized altitude,
    // flat, uphill, downhill and stopped intervals; no personal workout data.
    FitHistoryGrade history;
    double distance = 0, altitude = 0;
    std::cout << "[";
    for (int i = 0; i < 180; ++i) {
        const bool paused = i >= 85 && i < 95;
        const double grade = i < 30 ? 0 : i < 70 ? 5 : i < 120 ? 10 : -5;
        if (i && !paused) {
            distance += 2;
            altitude += grade * 2 / 100;
        }
        const double quantizedAltitude = std::round(altitude * 5) / 5;
        const double value = history.add(distance, quantizedAltitude);
        if (i >= 45 && i < 70) near(value, 5, 1.01);
        if (i >= 105 && i < 120) near(value, 10, 1.01);
        if (i >= 135 && i < 180) near(value, -5, 1.01);
        if (paused) assert(std::isnan(value));
        if (i) std::cout << ",";
        std::cout << "{\"distance\":" << distance / 1000 << ",\"speed\":" << (paused ? 0 : 7.2)
                  << ",\"inclination\":";
        if (std::isfinite(value)) std::cout << value; else std::cout << "null";
        std::cout << "}";
    }
    std::cout << "]\n";
}
