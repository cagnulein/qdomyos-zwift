#include "workoutpreviewduration.h"

#include <cassert>
#include <iostream>
#include <limits>
#include <vector>

struct Step {
    int seconds;
    double distance;
    double speed;
};

static std::vector<Step> workout() {
    // Anonymized reproduction of the supplied treadmill XML:
    // 0.5 km warmup, six 1 km runs with five 60 s walks, 0.5 km cooldown.
    std::vector<Step> rows = {{0, 0.5, 6}};
    for (int i = 0; i < 6; ++i) {
        rows.push_back({0, 1, 10});
        if (i < 5)
            rows.push_back({60, -1, 5.5});
    }
    rows.push_back({0, 0.5, 6});
    return rows;
}

static std::vector<double> samples(bool fixed) {
    std::vector<double> speed;
    for (const Step &row : workout()) {
        const int seconds = fixed ? workoutpreview::rowSeconds(row.seconds, row.distance, row.speed, false)
                                  : row.seconds;
        speed.insert(speed.end(), seconds, row.speed);
    }
    return speed;
}

static void emitSeries(const std::vector<double> &speed, const char *name, double constant, bool actualSpeed) {
    std::cout << '"' << name << "\":[";
    for (size_t i = 0; i < speed.size(); ++i) {
        if (i)
            std::cout << ',';
        std::cout << "{\"x\":" << i << ",\"y\":" << (actualSpeed ? speed[i] : constant) << '}';
    }
    std::cout << ']';
}

static void emit(const std::vector<double> &speed) {
    std::cout << "{\"deviceType\":\"treadmill\",\"points\":" << speed.size()
              << ",\"miles_unit\":false,";
    emitSeries(speed, "watts", -1, false);
    std::cout << ',';
    emitSeries(speed, "speed", 0, true);
    std::cout << ',';
    emitSeries(speed, "inclination", 1, false);
    std::cout << ",\"resistance\":[],\"cadence\":[]}";
}

int main() {
    using workoutpreview::rowSeconds;
    assert(rowSeconds(60, 1, 10, false) == 60); // timed steps retain precedence
    assert(rowSeconds(60, -1, -1, true) == 60);
    assert(rowSeconds(0, 0.5, 6, false) == 300);
    assert(rowSeconds(0, 1, 10, false) == 360);
    assert(rowSeconds(0, 0.001, 10, false) == 1);
    assert(rowSeconds(0, 1, 0, false) == 0);
    assert(rowSeconds(0, 1, -1, false) == 0);
    assert(rowSeconds(0, 0, 10, false) == 0);
    assert(rowSeconds(0, 1, 10, true) == 0); // event-controlled step
    assert(rowSeconds(0, 1, 0.0001, false) == 0);
    assert(rowSeconds(0, std::numeric_limits<double>::infinity(), 10, false) == 0);
    assert(rowSeconds(0, 1, std::numeric_limits<double>::quiet_NaN(), false) == 0);
    const auto before = samples(false);
    const auto after = samples(true);
    assert(before.size() == 300);
    assert(after.size() == 3060);
    assert(std::count(after.begin(), after.end(), 6.0) == 600);
    assert(std::count(after.begin(), after.end(), 10.0) == 2160);
    assert(std::count(after.begin(), after.end(), 5.5) == 300);
    for (int i = 0; i < 6; ++i) {
        const int start = 300 + 420 * i;
        assert(after.at(start) == 10 && after.at(start + 359) == 10);
        if (i < 5)
            assert(after.at(start + 360) == 5.5 && after.at(start + 419) == 5.5);
    }
    std::cout << "{\"before\":";
    emit(before);
    std::cout << ",\"after\":";
    emit(after);
    std::cout << "}\n";
}
