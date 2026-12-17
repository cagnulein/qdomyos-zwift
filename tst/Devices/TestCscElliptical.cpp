#include <gtest/gtest.h>
#include "devices/cscelliptical/cscelliptical.h"

class CscEllipticalTestAccess {
  public:
    static void feed(cscelliptical &d, quint16 uuid, const char *hex, qint64 now) {
        d.processCharacteristic(QBluetoothUuid(uuid), QByteArray::fromHex(hex), now);
    }
    static void expire(cscelliptical &d, qint64 now) { d.expireMeasurements(now); }
    static void reset(cscelliptical &d) { d.resetMeasurements(); }
};

TEST(CscElliptical, PowerAndCadenceAreIndependent) {
    cscelliptical d;
    CscEllipticalTestAccess::feed(d, 0x2A63, "0000c800", 0);
    EXPECT_EQ(d.watts(), 200);
    CscEllipticalTestAccess::feed(d, 0x2A5B, "0201000004", 0);
    CscEllipticalTestAccess::feed(d, 0x2A5B, "0202000008", 1000);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 60);
    EXPECT_EQ(d.watts(), 200);
    CscEllipticalTestAccess::expire(d, 3000);
    EXPECT_EQ(d.watts(), 0);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 60);
    CscEllipticalTestAccess::expire(d, 4000);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 0);
}

TEST(CscElliptical, WheelFieldsAndCounterRollover) {
    cscelliptical d;
    CscEllipticalTestAccess::feed(d, 0x2A5B, "03010000000000ffff00fc", 0);
    CscEllipticalTestAccess::feed(d, 0x2A5B, "0302000000000000000000", 1000);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 60);
    EXPECT_EQ(d.lastCrankEventTime(), 0);
    CscEllipticalTestAccess::feed(d, 0x2A5B, "030200", 1100);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 60);
    CscEllipticalTestAccess::reset(d);
    CscEllipticalTestAccess::feed(d, 0x2A5B, "020300000c", 2000);
    EXPECT_DOUBLE_EQ(d.currentCadence().value(), 0);
}

TEST(CscElliptical, RejectShortPowerAndClampNegative) {
    cscelliptical d;
    CscEllipticalTestAccess::feed(d, 0x2A63, "00009600", 0);
    CscEllipticalTestAccess::feed(d, 0x2A63, "0000", 100);
    EXPECT_EQ(d.watts(), 150);
    CscEllipticalTestAccess::feed(d, 0x2A63, "0000ffff", 200);
    EXPECT_EQ(d.watts(), 0);
}
