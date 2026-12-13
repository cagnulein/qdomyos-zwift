#include <gtest/gtest.h>
#include "devices/strydrunpowersensor/corospod2protocol.h"

namespace {
// Synthetic packets: retain only the observed wire layout and metric values,
// not the contributor's capture, device identity, or other telemetry.
std::array<uint8_t, 20> cadenceFrame(unsigned raw, uint8_t feedback = 0) {
    std::array<uint8_t, 20> packet{};
    packet[0] = 0xda;
    packet[6] = feedback;
    packet[7] = uint8_t(raw);
    packet[8] = uint8_t(raw >> 8);
    packet[1] = CorosPod2Protocol::checksum(packet.data(), packet.size());
    return packet;
}
}

TEST(CorosPod2ProtocolTest, CadenceReplayReferenceStages) {
    CorosPod2Protocol protocol;
    const unsigned raw[] = {0, 0x0650, 0x0640, 0x08a0, 0x08b0, 0x0b40, 0x0b60, 0};
    const double expected[] = {0, 101, 100, 138, 139, 180, 182, 0};
    for (unsigned i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) {
        const auto packet = cadenceFrame(raw[i]);
        double cadence = -1;
        ASSERT_TRUE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
        EXPECT_DOUBLE_EQ(expected[i], cadence);
    }
}

TEST(CorosPod2ProtocolTest, RejectsInvalidPacketsAndAcceptsFractionalCadence) {
    CorosPod2Protocol protocol;
    auto packet = cadenceFrame(1608);
    double cadence = -1;
    ASSERT_TRUE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    EXPECT_DOUBLE_EQ(100.5, cadence);
    EXPECT_FALSE(protocol.decodeCadence(nullptr, 20, cadence));
    EXPECT_FALSE(protocol.decodeCadence(packet.data(), 19, cadence));
    packet[1] ^= 1;
    EXPECT_FALSE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    packet = cadenceFrame(4096);
    EXPECT_FALSE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    packet = cadenceFrame(1600);
    packet[0] = 0xd8;
    EXPECT_FALSE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    EXPECT_DOUBLE_EQ(100.5, cadence);
}

TEST(CorosPod2ProtocolTest, InitializationAndKeepaliveSequence) {
    CorosPod2Protocol protocol;
    auto command = protocol.nextCommand();
    ASSERT_EQ(19u, command.length);
    EXPECT_EQ(0xb3, command.bytes[0]);
    EXPECT_EQ(0x21, command.bytes[1]);
    for (int i = 0; i < 10; ++i) {
        command = protocol.nextCommand();
        ASSERT_EQ(12u, command.length);
        EXPECT_EQ(0xb2, command.bytes[0]);
        EXPECT_EQ(4, command.bytes[5]);
        EXPECT_EQ(0xc1 + i, command.bytes[10]);
        EXPECT_EQ(0, command.bytes[11]);
        EXPECT_EQ(CorosPod2Protocol::checksum(command.bytes.data(), command.length), command.bytes[1]);
    }
    command = protocol.nextCommand();
    EXPECT_EQ(0, command.bytes[5]);
    EXPECT_EQ(1, command.bytes[11]);
    EXPECT_EQ(0xcb, command.bytes[10]);
    EXPECT_EQ(CorosPod2Protocol::checksum(command.bytes.data(), command.length), command.bytes[1]);
    command = protocol.nextCommand();
    EXPECT_EQ(2, command.bytes[5]);
    EXPECT_EQ(0xcc, command.bytes[10]);
    EXPECT_EQ(0, command.bytes[11]);
    EXPECT_EQ(0x6f, command.bytes[1]);
    for (unsigned i = 0; i < 80; ++i) {
        command = protocol.nextCommand();
        EXPECT_EQ(uint8_t(0xcd + i), command.bytes[10]);
        EXPECT_EQ(CorosPod2Protocol::checksum(command.bytes.data(), command.length), command.bytes[1]);
    }
    protocol.reset();
    EXPECT_EQ(0xb3, protocol.nextCommand().bytes[0]);
    EXPECT_EQ(0xc1, protocol.nextCommand().bytes[10]);
}

TEST(CorosPod2ProtocolTest, FeedbackIsDynamicAndClearedOnStopOrTimeout) {
    CorosPod2Protocol protocol;
    for (int i = 0; i < 12; ++i)
        protocol.nextCommand();
    double cadence = -1;
    auto packet = cadenceFrame(180 * 16, 100);
    ASSERT_TRUE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    auto command = protocol.nextCommand();
    EXPECT_EQ(0, command.bytes[6]);
    EXPECT_EQ(1, command.bytes[7]);
    EXPECT_EQ(CorosPod2Protocol::checksum(command.bytes.data(), command.length), command.bytes[1]);
    protocol.clearFeedback();
    command = protocol.nextCommand();
    EXPECT_EQ(0, command.bytes[6]);
    EXPECT_EQ(0, command.bytes[7]);
    ASSERT_TRUE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    packet = cadenceFrame(0, 100);
    ASSERT_TRUE(protocol.decodeCadence(packet.data(), packet.size(), cadence));
    command = protocol.nextCommand();
    EXPECT_EQ(0, command.bytes[6]);
    EXPECT_EQ(0, command.bytes[7]);
}
