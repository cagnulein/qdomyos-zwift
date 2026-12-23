#include <gtest/gtest.h>

#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/renphobike/renphobike.h"
#include "devices/trxappgateusbbike/trxappgateusbbike.h"
#include "devices/trxappgateusbelliptical/trxappgateusbelliptical.h"
#include "devices/trxappgateusbtreadmill/trxappgateusbtreadmill.h"
#include "homeform.h"
#include "qzsettings.h"

// iConsole consoles (TOORX, I-CONSOLE+, ICONSOLE+) connect as a treadmill unless a setting says otherwise. The
// console's answer to the first command (F0 B0 <client> <meter> <sum>) names its meter: QZ offers to open the
// matching setting only for the meters the iConsole+ app maps to a bike (Const.getTypeByMeterID).

namespace {

const QStringList iconsoleNames = {QStringLiteral("TOORX-1234"), QStringLiteral("I-CONSOLE+0023"),
                                   QStringLiteral("iConsole+0001")};

enum class Route { Treadmill, Bike, Elliptical, FtmsBike, RenphoBike, NoIConsoleDriver };

// the settings the bar opens or names; one of them on (or none), the others off. A function, not a list of this
// file: the keys are statics of qzsettings.cpp, set up in an order the linker chooses
QStringList routeSettings() {
    return {QZSettings::toorx_bike, QZSettings::jll_IC400_bike, QZSettings::iconsole_elliptical,
            QZSettings::toorx_ftms, QZSettings::trinfit_spin_s500i};
}

void routeWith(TestSettings &testSettings, const QString &setting, const QString &name, Route expected) {
    for (const QString &key : routeSettings())
        testSettings.qsettings.setValue(key, key == setting);

    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    QBluetoothDeviceInfo deviceInfo(QBluetoothUuid(QStringLiteral("b8f79bac-32e5-11ed-a261-0242ac120002")), name, 0);

    bluetooth bluetoothDevice(options);
    bluetoothDevice.homeformLoaded = true;
    bluetoothDevice.deviceDiscovered(deviceInfo);
    bluetoothdevice *device = bluetoothDevice.device();
    const QString what = name + QStringLiteral(" with ") + (setting.isEmpty() ? QStringLiteral("none") : setting);
    if (expected != Route::NoIConsoleDriver) {
        ASSERT_NE(device, nullptr) << qPrintable(what);
    }
    EXPECT_EQ(dynamic_cast<trxappgateusbtreadmill *>(device) != nullptr, expected == Route::Treadmill)
        << qPrintable(what);
    EXPECT_EQ(dynamic_cast<trxappgateusbbike *>(device) != nullptr, expected == Route::Bike) << qPrintable(what);
    EXPECT_EQ(dynamic_cast<trxappgateusbelliptical *>(device) != nullptr, expected == Route::Elliptical)
        << qPrintable(what);
    EXPECT_EQ(dynamic_cast<ftmsbike *>(device) != nullptr, expected == Route::FtmsBike) << qPrintable(what);
    EXPECT_EQ(dynamic_cast<renphobike *>(device) != nullptr, expected == Route::RenphoBike) << qPrintable(what);
    bluetoothDevice.restart();
}

// F0 B0 <client> <meter> <sum of the first four bytes>
QByteArray answer(quint8 meter) {
    QByteArray frame;
    frame.append(char(0xf0));
    frame.append(char(0xb0));
    frame.append(char(0x01));
    frame.append(char(meter));
    frame.append(char((0xf0 + 0xb0 + 0x01 + meter) & 0xff));
    return frame;
}

} // namespace

TEST(IConsoleTypeHint, RoutingByTheSettings) {
    TestSettings testSettings(QStringLiteral("Roberto Viola"), QStringLiteral("QDomyos-Zwift iConsole Routing"));
    testSettings.activate();
    testSettings.qsettings.clear();
    testSettings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
    testSettings.qsettings.setValue(QZSettings::virtual_device_bluetooth, false);
    testSettings.qsettings.setValue(QZSettings::dircon_yes, false);

    for (const QString &name : iconsoleNames) {
        // no setting: a treadmill, as before
        routeWith(testSettings, QString(), name, Route::Treadmill);
        // the Bike button opens Toorx/iConsole Bike
        routeWith(testSettings, QZSettings::toorx_bike, name, Route::Bike);
        // the bar of meter C8 opens JLL IC400 Bike: the same iConsole bike
        routeWith(testSettings, QZSettings::jll_IC400_bike, name, Route::Bike);
        // the Elliptical button opens iConsole Elliptical: ICONSOLE+ didn't reach the elliptical before
        routeWith(testSettings, QZSettings::iconsole_elliptical, name, Route::Elliptical);
    }
    routeWith(testSettings, QZSettings::trinfit_spin_s500i, QStringLiteral("iConsole+0071"), Route::Bike);
    // the tip "Toorx FTMS Bike": an FTMS bike for TOORX and ICONSOLE+ ...
    routeWith(testSettings, QZSettings::toorx_ftms, QStringLiteral("TOORX-1234"), Route::RenphoBike);
    routeWith(testSettings, QZSettings::toorx_ftms, QStringLiteral("iConsole+0001"), Route::FtmsBike);
    // ... none for I-CONSOLE+, so its bar doesn't name it (consoleTypeHintOffersFtms)
    routeWith(testSettings, QZSettings::toorx_ftms, QStringLiteral("I-CONSOLE+0023"), Route::NoIConsoleDriver);

    testSettings.deactivate();
}

TEST(IConsoleTypeHint, MetersOfTheApp) {
    const QString name = QStringLiteral("I-CONSOLE+0023");
    // meter 0 (01 on the wire): the app makes it a bike, the console may be an elliptical as well
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0x01), name),
              trxappgateusbtreadmill::BikeOrEllipticalConsole);
    // meter 199 (C8): a bike
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0xc8), name), trxappgateusbtreadmill::BikeConsole);
    // meter 210 (D3): the treadmill QZ already connected
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0xd3), name), trxappgateusbtreadmill::NoConsoleTypeHint);
}

TEST(IConsoleTypeHint, OnlyKnownMeters) {
    const QString name = QStringLiteral("TOORX-1234");
    // the other meters of the app (200, 230, 48, 128) and anything unknown: no hint
    for (int meter : {0x00, 0x02, 0xc9, 0xe7, 0x31, 0x81, 0xff}) {
        EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(quint8(meter)), name),
                  trxappgateusbtreadmill::NoConsoleTypeHint)
            << meter;
    }
}

TEST(IConsoleTypeHint, OnlyAValidAnswer) {
    const QString name = QStringLiteral("iConsole+0001");
    QByteArray badSum = answer(0x01);
    badSum[4] = char(badSum.at(4) + 1);
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(badSum, name), trxappgateusbtreadmill::NoConsoleTypeHint);
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0x01).left(4), name),
              trxappgateusbtreadmill::NoConsoleTypeHint);
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0x01) + QByteArray(1, char(0)), name),
              trxappgateusbtreadmill::NoConsoleTypeHint);
    QByteArray otherCommand = answer(0x01);
    otherCommand[1] = char(0xb1);
    otherCommand[4] = char(otherCommand.at(4) + 1);
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(otherCommand, name), trxappgateusbtreadmill::NoConsoleTypeHint);
    EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(QByteArray(), name), trxappgateusbtreadmill::NoConsoleTypeHint);
}

TEST(IConsoleTypeHint, OnlyIConsoleNames) {
    // the other treadmills of this driver (V-RUN, I-RUNNING, DKN RUN, Reebok, Flow Fitness) keep no hint
    for (const QString &name : {QStringLiteral("V-RUN"), QStringLiteral("I-RUNNING"), QStringLiteral("DKN RUN"),
                                QStringLiteral("REEBOK"), QString()}) {
        EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0x01), name),
                  trxappgateusbtreadmill::NoConsoleTypeHint)
            << qPrintable(name);
    }
    for (const QString &name : iconsoleNames) {
        EXPECT_EQ(trxappgateusbtreadmill::consoleTypeHint(answer(0x01), name.toLower()),
                  trxappgateusbtreadmill::BikeOrEllipticalConsole)
            << qPrintable(name);
    }
}

TEST(IConsoleTypeHint, FtmsTipNotForIConsolePlusWithDash) {
    // Toorx FTMS Bike doesn't route I-CONSOLE+ consoles
    EXPECT_FALSE(trxappgateusbtreadmill::consoleTypeHintOffersFtms(QStringLiteral("I-CONSOLE+0023")));
    EXPECT_TRUE(trxappgateusbtreadmill::consoleTypeHintOffersFtms(QStringLiteral("TOORX-1234")));
    EXPECT_TRUE(trxappgateusbtreadmill::consoleTypeHintOffersFtms(QStringLiteral("iConsole+0001")));
}

TEST(IConsoleTypeHint, OnlyANewInstallIsAsked) {
    const QString name = QStringLiteral("TOORX-1234");
    // the first-setup period of a new install
    EXPECT_TRUE(homeform::consoleTypeHintShown(true, QString(), name));
    // an existing install, or the first setup is over: QZ keeps working as before
    EXPECT_FALSE(homeform::consoleTypeHintShown(false, QString(), name));
    // Don't ask again for this console
    EXPECT_FALSE(homeform::consoleTypeHintShown(true, name, name));
    EXPECT_TRUE(homeform::consoleTypeHintShown(true, name, QStringLiteral("TOORX-5678")));
}

TEST(IConsoleTypeHint, DontAskAgainIsPerDevice) {
    QString dismissed;
    EXPECT_FALSE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("TOORX-1234")));
    dismissed = homeform::consoleTypeHintDismissedWith(dismissed, QStringLiteral("TOORX-1234"));
    EXPECT_TRUE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("TOORX-1234")));
    EXPECT_TRUE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("toorx-1234")));
    // another console still asks
    EXPECT_FALSE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("TOORX-5678")));
    EXPECT_FALSE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("TOORX")));

    dismissed = homeform::consoleTypeHintDismissedWith(dismissed, QStringLiteral("I-CONSOLE+0023"));
    EXPECT_TRUE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("TOORX-1234")));
    EXPECT_TRUE(homeform::consoleTypeHintDismissed(dismissed, QStringLiteral("I-CONSOLE+0023")));
    // the same name twice is kept once, an empty name or a name with a comma is not kept
    EXPECT_EQ(homeform::consoleTypeHintDismissedWith(dismissed, QStringLiteral("toorx-1234")), dismissed);
    EXPECT_EQ(homeform::consoleTypeHintDismissedWith(dismissed, QString()), dismissed);
    EXPECT_EQ(homeform::consoleTypeHintDismissedWith(dismissed, QStringLiteral("A,B")), dismissed);
    EXPECT_FALSE(homeform::consoleTypeHintDismissed(dismissed, QString()));
}

TEST(IConsoleTypeHint, TrinfitSpinS500iCapturedMetrics) {
    quint8 cadence = 0, heart = 0;
    ASSERT_TRUE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex("f0b200c80000000000260000000000000059e9"), cadence, heart));
    EXPECT_EQ(cadence, 38);
    EXPECT_EQ(heart, 89);
    ASSERT_TRUE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex("f0b200c8000000000043000000000000005704"), cadence, heart));
    EXPECT_EQ(cadence, 67);
    EXPECT_EQ(heart, 87);
    ASSERT_TRUE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex("f0b200c800000000000000000000000000006a"), cadence, heart));
    EXPECT_EQ(cadence, 0);
    EXPECT_EQ(heart, 0);
    EXPECT_FALSE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex("f0b200c8000000000043000000000000005705"), cadence, heart));
    EXPECT_FALSE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex("f0b000c868"), cadence, heart));
    EXPECT_FALSE(trxappgateusbbike::decodeTrinfitS500i(QByteArray(), cadence, heart));
}

TEST(IConsoleTypeHint, TrinfitEstimatedPowerWithAndWithoutHeartRate) {
    using Driver = trxappgateusbbike;
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 150, 150, 200, 170, 230), 200);
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 160, 150, 200, 170, 230), 215);
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 0, 150, 200, 170, 230), 96);
    EXPECT_EQ(Driver::estimateTrinfitPower(60, 0, 150, 200, 170, 230), 72);
    EXPECT_EQ(Driver::estimateTrinfitPower(0, 160, 150, 200, 170, 230), 0);
    EXPECT_EQ(Driver::estimateTrinfitPower(0, 0, 150, 200, 170, 230), 0);
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 160, 150, 200, 150, 230), 96);
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 90, 150, 100, 170, 200), 50);
    EXPECT_EQ(Driver::estimateTrinfitPower(80, 200, 150, 100, 151, 2000), 2000);
}

TEST(IConsoleTypeHint, TrinfitHeartRateAcrossHundreds) {
    quint8 cadence = 0, heart = 0;
    struct Sample { const char *packet; int cadence; int heart; };
    const Sample samples[] = {
        // Captured at the 99/100/101 boundary and at 105 bpm.
        {"f0b200c800000000002f0000000000000063fc", 47, 99},
        {"f0b200c800000000003000000000000001009b", 48, 100},
        {"f0b200c800000000002e00000000000001019a", 46, 101},
        {"f0b200c800000000002d00000000000001059d", 45, 105},
        // Synthetic boundary, missing and malformed HR fixtures.
        {"f0b200c80000000000300000000000000132cd", 48, 150},
        {"f0b200c80000000000300000000000000237d3", 48, 255},
        {"f0b200c800000000003000000000000000009a", 48, 0},
        {"f0b200c800000000003000000000000003009d", 48, 0},
        {"f0b200c80000000000300000000000000164ff", 48, 0},
    };
    for (const auto &sample : samples) {
        ASSERT_TRUE(trxappgateusbbike::decodeTrinfitS500i(QByteArray::fromHex(sample.packet), cadence, heart)) << sample.packet;
        EXPECT_EQ(cadence, sample.cadence) << sample.packet;
        EXPECT_EQ(heart, sample.heart) << sample.packet;
    }
}

TEST(IConsoleTypeHint, TrinfitCadenceAcrossHundredsAndEstimatedPower) {
    using Driver = trxappgateusbbike;
    quint8 cadence = 0, heart = 0;
    struct Sample { const char *packet; int cadence; int heart; int power; int fallbackPower; };
    const Sample samples[] = {
        // Captured around the false stop at 20:41:46: 95 -> 100 -> 98 rpm, HR 106.
        {"f0b200c800000000005f0000000000000106d0", 95, 106, 134, 114},
        {"f0b200c8000000000100000000000000010672", 100, 106, 134, 120},
        {"f0b200c80000000000620000000000000106d3", 98, 106, 134, 117},
        // Synthetic boundary, higher cadence without HR, and uint8 range checks.
        {"f0b200c80000000000630000000000000106d4", 99, 106, 134, 118},
        {"f0b200c8000000000101000000000000010673", 101, 106, 134, 121},
        {"f0b200c800000000011400000000000000007f", 120, 0, 144, 144},
        {"f0b200c80000000002370000000000000106aa", 255, 106, 134, 306},
        {"f0b200c80000000002380000000000000106ab", 0, 106, 0, 0},
        {"f0b200c80000000001640000000000000106d6", 0, 106, 0, 0},
        {"f0b200c8000000000000000000000000010671", 0, 106, 0, 0},
    };
    for (const auto &sample : samples) {
        ASSERT_TRUE(Driver::decodeTrinfitS500i(QByteArray::fromHex(sample.packet), cadence, heart)) << sample.packet;
        EXPECT_EQ(cadence, sample.cadence) << sample.packet;
        EXPECT_EQ(heart, sample.heart) << sample.packet;
        // Richard's two-point HR calibration, plus operation without the belt.
        EXPECT_EQ(Driver::estimateTrinfitPower(cadence, heart, 150, 200, 170, 230), sample.power) << sample.packet;
        EXPECT_EQ(Driver::estimateTrinfitPower(cadence, 0, 150, 200, 170, 230), sample.fallbackPower) << sample.packet;
    }
}
