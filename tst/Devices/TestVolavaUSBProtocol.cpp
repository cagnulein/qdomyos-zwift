#include <gtest/gtest.h>
#include "devices/volavausbbike/volavaprotocol.h"
#include "devices/volavausbbike/volavapower.h"

TEST(VolavaUSBProtocol, RecordedFramesAndChecksum) {
    VolavaUSB::Packet p;
    ASSERT_TRUE(VolavaUSB::decode("8738189803790", p));
    EXPECT_EQ(p.counter, 8);
    EXPECT_EQ(p.revolutions, 738);
    EXPECT_EQ(p.adc, 1898);
    EXPECT_EQ(p.cadence, 37);
    ASSERT_TRUE(VolavaUSB::decode("0723056300054", p));
    EXPECT_EQ(p.cadence, 0);
    ASSERT_TRUE(VolavaUSB::decode("9729184607586", p));
    EXPECT_EQ(p.cadence, 75);
    EXPECT_FALSE(VolavaUSB::decode("9729184607587", p));
    EXPECT_FALSE(VolavaUSB::decode("9729184607x86", p));
}

TEST(VolavaUSBProtocol, SplitAndCombinedFrames) {
    VolavaUSB::Parser parser;
    EXPECT_TRUE(parser.feed("noise$873818").isEmpty());
    auto frames = parser.feed("9803790$0723056300054$bad$9729184607587$9729184607586$");
    ASSERT_EQ(frames.size(), 3);
    EXPECT_EQ(frames.at(0).cadence, 37);
    EXPECT_EQ(frames.at(1).cadence, 0);
    EXPECT_EQ(frames.at(2).cadence, 75);
}

TEST(VolavaUSBProtocol, InvertedRollingResistance) {
    VolavaUSB::ResistanceFilter filter;
    for (int i = 0; i < 5; ++i) EXPECT_DOUBLE_EQ(filter.add(1900), 0);
    EXPECT_NEAR(filter.add(580), 14.8387096774, 0.0001);
    for (int i = 0; i < 4; ++i) filter.add(580);
    EXPECT_DOUBLE_EQ(filter.add(563), 100);
    filter.reset();
    EXPECT_DOUBLE_EQ(filter.add(1200), 50);
    filter.configure(1850, 400);
    EXPECT_DOUBLE_EQ(filter.add(1125), 50);
    filter.configure(400, 1850);
    EXPECT_DOUBLE_EQ(filter.add(1200), 50);
}

TEST(VolavaUSBProtocol, FiveSampleCadenceFilter) {
    VolavaUSB::SampleFilter filter;
    for (int i = 0; i < 5; ++i) EXPECT_DOUBLE_EQ(filter.add(60), 60);
    EXPECT_DOUBLE_EQ(filter.add(90), 66);
    filter.reset();
    EXPECT_DOUBLE_EQ(filter.add(75), 75);
}

TEST(VolavaUSBProtocol, OriginalPowerLookup) {
    using VolavaUSB::estimatePower;
    EXPECT_EQ(estimatePower(0, 50), 0);
    EXPECT_EQ(estimatePower(19, 50), 0);
    EXPECT_EQ(estimatePower(191, 50), 0);
    EXPECT_EQ(estimatePower(20, 3), 8);
    EXPECT_EQ(estimatePower(60, 0), 24);
    EXPECT_EQ(estimatePower(60, 50), 177);
    EXPECT_EQ(estimatePower(75, 25), 85);
    EXPECT_EQ(estimatePower(90, 50), 311);
    EXPECT_EQ(estimatePower(130, 100), 2366);
    EXPECT_EQ(estimatePower(190, 100), 4660);
    EXPECT_EQ(estimatePower(60, 50.99), 177);
}
