#pragma once

#include <gtest/gtest.h>

#include <QByteArray>
#include <QtGlobal>
#include <QTemporaryDir>
#include <fstream>
#include <vector>
#include "homeform.h"
#include "qfit.h"
#include "fit_decode.hpp"
#include "fit_session_mesg.hpp"
#include "fit_lap_mesg.hpp"

#include "Tools/testsettings.h"
#include "devices/proformrower/proformrower.h"
#include "qzsettings.h"

namespace {
QByteArray frame(const QByteArray &prefix, const QByteArray &body) {
    QByteArray result = prefix;
    result.append(body);
    while (result.size() < 20)
        result.append('\0');
    return result;
}

QList<QByteArray> q750rStrokeFrames() {
    const QByteArray body = QByteArray::fromHex(
        "0104022e142e020200006000130000004600000001022f0000002f0000004bb20000002c010200b400000000000001000a4b");
    return {frame(QByteArray::fromHex("fe023204"), QByteArray(16, '\0')),
            frame(QByteArray::fromHex("0012"), body.mid(0, 18)),
            frame(QByteArray::fromHex("0112"), body.mid(18, 18)),
            frame(QByteArray::fromHex("ff0e"), body.mid(36, 14))};
}

QList<QByteArray> q750rPaceFrames() {
    const QByteArray body = QByteArray::fromHex(
        "0104021d141d02020000ffffffffffffffff0000000000000000009900c304008d");
    return {frame(QByteArray::fromHex("fe022103"), QByteArray(16, '\0')),
            frame(QByteArray::fromHex("0012"), body.mid(0, 18)),
            frame(QByteArray::fromHex("ff0f"), body.mid(18, 15))};
}
void send750r(proformrower &target, quint16 distance, quint16 strokes, bool corrupt = false) {
        QByteArray body = QByteArray::fromHex(
            "0104022e142e020200006000130000004600000001022f0000002f0000004bb20000002c010200b400000000000001000a4b");
        body[12] = static_cast<char>(distance & 0xff);
        body[13] = static_cast<char>(distance >> 8);
        body[46] = static_cast<char>(strokes & 0xff);
        body[47] = static_cast<char>(strokes >> 8);
        unsigned int checksum = 0;
        for (int i = 4; i < body.size() - 1; ++i)
            checksum += static_cast<quint8>(body.at(i));
        body[49] = static_cast<char>((checksum + (corrupt ? 1 : 0)) & 0xff);
        const QList<QByteArray> frames = {
            frame(QByteArray::fromHex("fe023204"), QByteArray(16, '\0')),
            frame(QByteArray::fromHex("0012"), body.mid(0, 18)),
            frame(QByteArray::fromHex("0112"), body.mid(18, 18)),
            frame(QByteArray::fromHex("ff0e"), body.mid(36, 14))};
        for (const QByteArray &part : frames)
            EXPECT_TRUE(QMetaObject::invokeMethod(&target, "characteristicChanged", Qt::DirectConnection,
                        Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()), Q_ARG(QByteArray, part)));
}
} // namespace

TEST(ProformRowerTelemetryParserTest, ReadsCadenceAndStrokeCountFromComplete750r2eResponse) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    for (const QByteArray &part : q750rStrokeFrames()) {
        const bool complete = parser.consumeFragment(part, metrics);
        if (part.startsWith(QByteArray::fromHex("ff0e")))
            EXPECT_TRUE(complete);
        else
            EXPECT_FALSE(complete);
    }
    EXPECT_TRUE(metrics.hasCadence);
    EXPECT_EQ(metrics.cadence, 10);
    EXPECT_TRUE(metrics.hasStrokeCount);
    EXPECT_EQ(metrics.strokeCount, 1);
    EXPECT_TRUE(metrics.hasDistance);
    EXPECT_EQ(metrics.distanceRaw, 19);
    EXPECT_FALSE(metrics.hasSpeed);
}

TEST(ProformRowerTelemetryParserTest, ReadsPaceFromShifted750r1dResponse) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    for (const QByteArray &part : q750rPaceFrames())
        parser.consumeFragment(part, metrics);

    EXPECT_TRUE(metrics.hasSpeed);
    EXPECT_NEAR(metrics.speedKmh, 1800.0 / 153.0, 0.0001);
    EXPECT_FALSE(metrics.hasCadence);
}

TEST(ProformRowerTelemetryParserTest, RejectsIncompleteOutOfOrderAndBadChecksumResponses) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    const QList<QByteArray> frames = q750rStrokeFrames();

    parser.consumeFragment(frames.at(0), metrics);
    parser.consumeFragment(frames.at(1), metrics);
    EXPECT_FALSE(parser.consumeFragment(frames.at(3), metrics));
    EXPECT_FALSE(metrics.hasCadence);

    parser.reset();
    QList<QByteArray> corrupt = q750rStrokeFrames();
    corrupt.last()[15] = static_cast<char>(corrupt.last().at(15) ^ 0x01);
    for (const QByteArray &part : corrupt)
        EXPECT_FALSE(parser.consumeFragment(part, metrics));
    EXPECT_FALSE(metrics.hasCadence);
}

TEST(ProformRowerTelemetryParserTest, RejectsInvalidHeadersAndRecoversForNextMessage) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    const QList<QByteArray> frames = q750rStrokeFrames();

    QByteArray wrongLength = frames.first();
    wrongLength[2] = 0x31;
    EXPECT_FALSE(parser.consumeFragment(wrongLength, metrics));

    QByteArray wrongPacketCount = frames.first();
    wrongPacketCount[3] = 0x05;
    EXPECT_FALSE(parser.consumeFragment(wrongPacketCount, metrics));

    for (const QByteArray &part : frames)
        parser.consumeFragment(part, metrics);
    EXPECT_TRUE(metrics.hasCadence);
    EXPECT_EQ(metrics.cadence, 10);
}

TEST(ProformRowerTelemetryParserTest, RejectsWrongSizedFragmentAndRecovers) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    const QList<QByteArray> frames = q750rPaceFrames();
    EXPECT_FALSE(parser.consumeFragment(frames.first(), metrics));

    QByteArray shortFragment = frames.at(1);
    shortFragment.chop(1);
    EXPECT_FALSE(parser.consumeFragment(shortFragment, metrics));
    EXPECT_FALSE(metrics.hasSpeed);

    for (const QByteArray &part : frames)
        parser.consumeFragment(part, metrics);
    EXPECT_TRUE(metrics.hasSpeed);
    EXPECT_NEAR(metrics.speedKmh, 1800.0 / 153.0, 0.0001);
}

TEST(ProformRowerTelemetryParserTest, PreservesLegacyFf11ParsingWhen750rIsEnabled) {
    TestSettings testSettings(QStringLiteral("QZ ProForm Rower Tests"),
                              QStringLiteral("ProForm Rower 750R FF11 Regression"));
    testSettings.activate();
    testSettings.qsettings.clear();
    testSettings.qsettings.setValue(QZSettings::proform_rower_750r, true);
    testSettings.qsettings.sync();

    {
        proformrower device(false, true);
        QByteArray legacyFrame(20, '\0');
        legacyFrame[0] = static_cast<char>(0xff);
        legacyFrame[1] = static_cast<char>(0x11);
        legacyFrame[12] = 10;
        legacyFrame[13] = static_cast<char>(153);
        const QLowEnergyCharacteristic characteristic;
        ASSERT_TRUE(QMetaObject::invokeMethod(
            &device, "characteristicChanged", Qt::DirectConnection,
            Q_ARG(QLowEnergyCharacteristic, characteristic), Q_ARG(QByteArray, legacyFrame)));

        EXPECT_EQ(device.currentCadence().value(), 10);
        EXPECT_NEAR(device.currentSpeed().value(), 1800.0 / 153.0, 0.0001);
    }

    testSettings.deactivate();
}

TEST(ProformRowerTelemetryParserTest, DevicePreservesCountersAcrossResetStopAndNewWorkout) {
    TestSettings settings(QStringLiteral("QZ ProForm Rower Tests"), QStringLiteral("750R Counter Continuity"));
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::proform_rower_750r, true);
    settings.qsettings.sync();
    proformrower device(false, true);
    // A user can start before the first telemetry arrives; existing console totals are the baseline.
    proformrower startedBeforeTelemetry(false, true);
    startedBeforeTelemetry.clearStats();
    send750r(startedBeforeTelemetry, 1000, 100);
    send750r(startedBeforeTelemetry, 1015, 101);
    EXPECT_NEAR(startedBeforeTelemetry.odometer(), 0.015, 0.000001);
    EXPECT_EQ(startedBeforeTelemetry.currentStrokesCount().value(), 1);
    send750r(device, 1000, 100);
    device.clearStats();
    send750r(device, 1579, 122);
    EXPECT_NEAR(device.odometer(), 0.579, 0.000001);
    EXPECT_EQ(device.currentStrokesCount().value(), 22);
    send750r(device, 0, 122); // zero on its own does not erase the warmup
    send750r(device, 1579, 122); // a transient zero recovered
    EXPECT_NEAR(device.odometer(), 0.579, 0.000001);
    send750r(device, 0, 122);
    send750r(device, 14, 1);
    send750r(device, 28, 2);
    EXPECT_NEAR(device.odometer(), 0.607, 0.000001);
    EXPECT_EQ(device.currentStrokesCount().value(), 24);
    device.setLap();
    send750r(device, 42, 3);
    EXPECT_NEAR(device.currentStrokesCount().lapValue(), 1, 0.000001);
    send750r(device, 0, 3); // Stop and bad frames cannot erase or advance the totals
    send750r(device, 500, 300, true);
    EXPECT_NEAR(device.odometer(), 0.621, 0.000001);
    EXPECT_EQ(device.currentStrokesCount().value(), 25);
    const auto state = device.workoutState();
    EXPECT_NEAR(state.value(QStringLiteral("distance")).counter, 0.042, 0.000001);
    EXPECT_EQ(state.value(QStringLiteral("strokes")).counter, 3);
    // Continue after a reconnect when the console retained its counters.
    proformrower resumed(false, true);
    send750r(resumed, 42, 3);
    resumed.resumeWorkout(state, resumed.workoutCounters());
    EXPECT_NEAR(resumed.odometer(), 0.621, 0.000001);
    EXPECT_EQ(resumed.currentStrokesCount().value(), 25);
    send750r(resumed, 50, 4);
    EXPECT_NEAR(resumed.odometer(), 0.629, 0.000001);
    EXPECT_EQ(resumed.currentStrokesCount().value(), 26);
    device.clearStats();
    EXPECT_NEAR(device.odometer(), 0, 0.000001);
    EXPECT_EQ(device.currentStrokesCount().value(), 0);
    send750r(device, 50, 4);
    EXPECT_NEAR(device.odometer(), 0.008, 0.000001);
    EXPECT_EQ(device.currentStrokesCount().value(), 1);
}

TEST(ProformRowerTelemetryParserTest, ConvertedDirectDistanceReachesFitAndLaps) {
    TestSettings settings(QStringLiteral("QZ ProForm Rower Tests"), QStringLiteral("750R Direct FIT"));
    settings.activate();
    settings.qsettings.clear();
    settings.qsettings.setValue(QZSettings::proform_rower_750r, true);
    settings.qsettings.setValue(QZSettings::proform_rower_750r_distance_conversion, true);
    settings.qsettings.setValue(QZSettings::treadmill_direct_distance, true);
    settings.qsettings.setValue(QZSettings::speed_gain, 0.621371);
    settings.qsettings.sync();
    proformrower device(false, true);
    for (const auto &part : q750rPaceFrames())
        ASSERT_TRUE(QMetaObject::invokeMethod(&device, "characteristicChanged", Qt::DirectConnection,
                    Q_ARG(QLowEnergyCharacteristic, QLowEnergyCharacteristic()), Q_ARG(QByteArray, part)));
    const double speed = device.currentSpeed().value();
    ASSERT_GT(speed, 0);
    QTemporaryDir temp;
    ASSERT_TRUE(temp.isValid());
    QList<SessionLine> session;
    const QDateTime start = QDateTime::currentDateTime();
    const quint16 raw[] = {0, 1579, 0, 14, 8014, 0};
    const quint16 strokes[] = {0, 122, 122, 1, 612, 612};
    for (int i = 0; i < 6; ++i) {
        send750r(device, raw[i], strokes[i]);
        const double distance = homeform::sessionDistance(&device, true);
        EXPECT_NEAR(distance, device.odometer(), 0.000001);
        EXPECT_NEAR(homeform::sessionDistance(&device, false), distance, 0.000001);
        session.append(SessionLine(speed, 0, distance, 100, 0, 0, 100, 0, 20, 0,
                       0, 0, i, i == 1, strokes[i], 20, 20, 0, QGeoCoordinate(),
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                       QList<double>(), start.addSecs(i)));
    }
    EXPECT_NEAR(device.currentDistance1s().value(), 0, 0.000001);
    EXPECT_NEAR(device.odometer(), 9593.0 / 1609.344, 0.000001);
    EXPECT_NEAR(device.currentSpeed().value(), speed, 0.000001);
    const QString path = temp.filePath(QStringLiteral("rower-direct.fit"));
    qfit::save(path, session, ROWING, QFIT_PROCESS_NONE, FIT_SPORT_ROWING);
    struct DistanceReader : fit::MesgListener {
        double total = -1;
        std::vector<double> laps;
        void OnMesg(fit::Mesg &mesg) override {
            if (mesg.GetNum() == FIT_MESG_NUM_SESSION)
                total = fit::SessionMesg(mesg).GetTotalDistance();
            else if (mesg.GetNum() == FIT_MESG_NUM_LAP)
                laps.push_back(fit::LapMesg(mesg).GetTotalDistance());
        }
    } reader;
    std::ifstream input(path.toStdString(), std::ios::binary);
    ASSERT_TRUE(input.is_open());
    fit::Decode decoder;
    ASSERT_TRUE(decoder.Read(input, reader));
    EXPECT_NEAR(reader.total, 9593.0 / 1.609344, 0.1);
    ASSERT_EQ(reader.laps.size(), 2u);
    EXPECT_NEAR(reader.laps[0], 1579.0 / 1.609344, 0.1);
    EXPECT_NEAR(reader.laps[1], 8014.0 / 1.609344, 0.1);

    // The default integration path still uses speed and never modifies the odometer.
    settings.qsettings.setValue(QZSettings::treadmill_direct_distance, false);
    settings.qsettings.sync();
    EXPECT_NEAR(homeform::sessionDistance(&device, true), speed / 3600.0, 0.000001);
    EXPECT_NEAR(homeform::sessionDistance(&device, true), 2 * speed / 3600.0, 0.000001);
    EXPECT_NEAR(device.odometer(), 9593.0 / 1609.344, 0.000001);
    settings.qsettings.setValue(QZSettings::treadmill_direct_distance, true);
    settings.qsettings.sync();
    EXPECT_NEAR(homeform::sessionDistance(&device, true), 9593.0 / 1609.344, 0.000001);

    // The correction is opt-in and fixed when the driver connects.
    settings.qsettings.setValue(QZSettings::proform_rower_750r_distance_conversion, false);
    settings.qsettings.sync();
    proformrower unconverted(false, true);
    send750r(unconverted, 0, 0);
    send750r(unconverted, 1579, 122);
    EXPECT_NEAR(unconverted.odometer(), 1.579, 0.000001);
    EXPECT_NEAR(device.odometer(), 9593.0 / 1609.344, 0.000001);
}

TEST(ProformRowerTelemetryParserTest, CounterHandlesRolloverDuplicatesAndPause) {
    ProformRowerCounter counter;
    EXPECT_EQ(counter.observe(65530, true), 65530u);
    EXPECT_EQ(counter.observe(0, true), 65530u);
    EXPECT_EQ(counter.observe(4, true), 65540u);
    EXPECT_EQ(counter.observe(4, true), 65540u);
    EXPECT_EQ(counter.observe(10, false), 65540u);
    EXPECT_EQ(counter.observe(12, true), 65542u);
}

TEST(ProformRowerTelemetryParserTest, DoesNotDecodeStandard1fAs750rPace) {
    ProformRowerTelemetryParser parser;
    ProformRowerTelemetry metrics;
    const QByteArray standard = QByteArray::fromHex(
        "0104021f141f02020000ffffffffffffffff00000000000000001100148400e80000c0");
    const QList<QByteArray> frames = {
        frame(QByteArray::fromHex("fe022303"), QByteArray(16, '\0')),
        frame(QByteArray::fromHex("0012"), standard.mid(0, 18)),
        frame(QByteArray::fromHex("ff11"), standard.mid(18, 17))
    };
    for (const QByteArray &part : frames)
        EXPECT_FALSE(parser.consumeFragment(part, metrics));
    EXPECT_FALSE(metrics.hasSpeed);
    EXPECT_FALSE(metrics.hasCadence);
}
