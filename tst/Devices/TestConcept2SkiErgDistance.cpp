#include <gtest/gtest.h>

#include "devices/concept2skierg/concept2skierg.h"

// 0x31 packets of a PM5 read by this driver, from the log of issue 3376: a BikeErg, the distance has the same format

TEST(Concept2SkiErgDistanceTest, BeforeTheMiddleByteReaches0x80) {
    const QByteArray packet = QByteArray::fromHex("3119c600097f000101010102000000000000803b");
    EXPECT_NEAR(concept2skierg::distanceKm(packet), 3.2521, 0.00001);
}

TEST(Concept2SkiErgDistanceTest, NoJumpWhenTheMiddleByteReaches0x80) {
    const QByteArray packet = QByteArray::fromHex("31a8c7001e80000101010102000000000000803b");
    EXPECT_NEAR(concept2skierg::distanceKm(packet), 3.2798, 0.00001);
}

TEST(Concept2SkiErgDistanceTest, TheThreeBytesAreUnsigned) {
    EXPECT_NEAR(concept2skierg::distanceKm(QByteArray::fromHex("31000000ffff00")), 6.5535, 0.00001);
    EXPECT_NEAR(concept2skierg::distanceKm(QByteArray::fromHex("31000000000001")), 6.5536, 0.00001);
    EXPECT_NEAR(concept2skierg::distanceKm(QByteArray::fromHex("31000000ffffff")), 1677.7215, 0.00001);
}
