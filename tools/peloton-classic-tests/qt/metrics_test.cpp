#include "devices/pelotonbike/pelotonclassicqtmetrics.h"
#include "qzsettings.h"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>

static void check(bool passed, const char *description) {
    if (!passed) { std::cerr << description << " failed\n"; std::exit(1); }
}
static void near(double actual, double expected, const char *description) {
    check(std::abs(actual - expected) < 1e-8, description);
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("QZ isolated Classic tests");
    QCoreApplication::setApplicationName("metric.cpp integration");
    QTemporaryDir directory; check(directory.isValid(), "temporary settings directory");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QSettings settings;
    settings.setValue(QZSettings::speed_gain, 1.25);
    settings.setValue(QZSettings::speed_offset, 2.0);
    settings.setValue(QZSettings::watt_gain, 1.5);
    settings.setValue(QZSettings::watt_offset, 25.0);
    settings.setValue(QZSettings::watt_max, 300.0);
    settings.sync();
    for (bool model : {false, true}) {
        settings.setValue(QZSettings::bike_calories_model, model); settings.sync();
        PelotonClassicMetrics state;
        metric power, cadence, resistance, speed;
        power.setType(metric::METRIC_WATT, BIKE); speed.setType(metric::METRIC_SPEED, BIKE);
        auto consume = [&](const double *sample, int64_t now) {
            return consumePelotonClassicSnapshot(state, sample, now, 80, power, cadence, resistance, speed);
        };
        double first[] = {200, 90, 30, 20.0 / 1.609344, 1000, 1};
        check(consume(first, 1000), "first sample consumed");
        near(speed.value(), 27, "speed gain and offset"); near(power.value(), 300, "watt gain offset and cap");
        const quint64 firstSequence = power.updateSequence();
        double distance = 0, calories = 0;
        for (int tick = 1200; tick <= 3000; tick += 200) {
            consume(tick <= 1400 ? first : nullptr, tick);
            distance += state.distanceKm; calories += state.calories;
            check(power.updateSequence() == firstSequence, "hold never reassigns real metric.cpp");
            check(speed.updateSequence() == firstSequence, "hold never changes speed statistics");
        }
        near(distance, 27.0 * 2 / 3600, "distance uses adjusted speed");
        near(calories, metric::cyclingCaloriesPerMinute(300, 80, model) * 2 / 60, "calories use capped watts and selected QZ model");
        double second[] = {100, 60, 20, 10.0 / 1.609344, 3000, 2};
        consume(second, 3000);
        near(power.value(), 175, "second adjusted watts"); near(power.average(), 237.5, "average counts two observations only");
        near(speed.average(), (27 + 14.5) / 2, "speed average ignores held ticks");
        second[5] = 3; consume(second, 3000);
        check(power.updateSequence() == firstSequence + 2, "new sequence at same timestamp is new observation");
        double zero[] = {0, 0, 20, 0, 3100, 4}; consume(zero, 3100);
        near(power.value(), 0, "real zero is immediate"); near(speed.value(), 0, "zero is not transformed by offset");
        consume(nullptr, 3300); near(state.calories, 0, "zero stops calorie accounting"); near(state.distanceKm, 0, "zero stops distance");
        second[4] = 4000; second[5] = 5; consume(second, 4000);
        auto beforeExpiry = power.updateSequence(); consume(nullptr, 7001);
        check(!state.active() && power.updateSequence() == beforeExpiry + 1, "expiry clears once");
        auto afterExpiry = power.updateSequence(); consume(nullptr, 10000);
        check(power.updateSequence() == afterExpiry, "long outage never repeats a clear");
        near(state.distanceKm, 0, "outage is not integrated");
        second[4] = 10000; second[5] = 6; consume(second, 10000);
        near(state.distanceKm, 0, "recovery never backfills outage");
    }
    std::cout << "Qt metric.cpp: gain/offset/cap, both calorie models, sample statistics, zero, expiry and recovery passed\n";
}
