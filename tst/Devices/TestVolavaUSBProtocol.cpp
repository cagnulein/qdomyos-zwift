#include <gtest/gtest.h>
#include "devices/volavausbbike/volavaprotocol.h"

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
    for (int i = 0; i < 8; ++i) EXPECT_EQ(filter.add(1900), 0);
    EXPECT_EQ(filter.add(580), 7);
    for (int i = 0; i < 7; ++i) filter.add(580);
    EXPECT_EQ(filter.add(563), 100);
    filter.reset();
    EXPECT_EQ(filter.add(1200), 50);
}
