#include <gtest/gtest.h>

#include "devices/shimanoDi2Controller/di2DflyParser.h"
#include "devices/shimanoDi2Controller/shimanoDi2Controller.h"

#include <QBluetoothAddress>
#include <QBluetoothDeviceInfo>
#include <initializer_list>
#include <vector>

namespace {

std::vector<int> feed(Di2DflyParser &parser, std::initializer_list<uint8_t> bytes) {
    std::vector<uint8_t> packet(bytes);
    return parser.process(packet.data(), packet.size());
}

QBluetoothDeviceInfo deviceNamed(const QString &name) {
    return QBluetoothDeviceInfo(QBluetoothAddress(QStringLiteral("11:22:33:44:55:66")), name, 0);
}

} // namespace

TEST(ShimanoDi2DflyParserTest, FirstReportOfALinkCarriesAPress) {
    Di2DflyParser parser;
    parser.reset();

    auto pressed = feed(parser, {0x20, 0x11, 0xF0, 0xF0, 0xF0});
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 0);

    EXPECT_TRUE(feed(parser, {0x21, 0x01, 0xF0, 0xF0, 0xF0}).empty()); // Ch1 released

    pressed = feed(parser, {0x22, 0x01, 0x12, 0xF0, 0xF0}); // Ch2 short press
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 1);

    EXPECT_TRUE(feed(parser, {0x23, 0x01, 0x12, 0xF0, 0xF0}).empty()); // same value again

    pressed = feed(parser, {0x24, 0x01, 0x43, 0xF0, 0xF0}); // quick follow-up press
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 1);
}

TEST(ShimanoDi2DflyParserTest, MidLinkFirstReportOnlySeedsState) {
    Di2DflyParser parser;
    parser.reset();

    EXPECT_TRUE(feed(parser, {0x35, 0x15, 0x07, 0xF0, 0xF0}).empty());

    auto pressed = feed(parser, {0x36, 0x16, 0x07, 0xF0, 0xF0});
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 0);
}

TEST(ShimanoDi2DflyParserTest, LongPressShiftsOnceUntilReleased) {
    Di2DflyParser parser;
    parser.reset();
    feed(parser, {0x30, 0x01, 0x01, 0xF0, 0xF0});

    auto pressed = feed(parser, {0x31, 0x22, 0x01, 0xF0, 0xF0}); // long press
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 0);

    // The Di2 keeps sending short-press codes while the button is held
    EXPECT_TRUE(feed(parser, {0x32, 0x13, 0x01, 0xF0, 0xF0}).empty());
    EXPECT_TRUE(feed(parser, {0x33, 0x14, 0x01, 0xF0, 0xF0}).empty());
    EXPECT_TRUE(feed(parser, {0x34, 0x04, 0x01, 0xF0, 0xF0}).empty()); // released

    pressed = feed(parser, {0x35, 0x15, 0x01, 0xF0, 0xF0}); // a new short press counts again
    ASSERT_EQ(pressed.size(), 1u);
    EXPECT_EQ(pressed[0], 0);
}

TEST(ShimanoDi2DflyParserTest, ShortPacketsAndIdleChannelsAreIgnored) {
    Di2DflyParser parser;
    parser.reset();

    EXPECT_TRUE(feed(parser, {0x20}).empty());
    EXPECT_TRUE(feed(parser, {0x20, 0xF0, 0xF1}).empty());
}

TEST(ShimanoDi2ControllerTest, DetectsShimanoWirelessUnitsByName) {
    EXPECT_TRUE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("RDR8150 12345"))));
    EXPECT_TRUE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("RDR9250 00001"))));
    EXPECT_TRUE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("EWWU111 54321"))));
}

TEST(ShimanoDi2ControllerTest, IgnoresOtherDevices) {
    EXPECT_FALSE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("SRAM AXS"))));
    EXPECT_FALSE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("EW-BK 1234"))));
    EXPECT_FALSE(shimanodi2controller::isDi2(deviceNamed(QStringLiteral("Zwift Click"))));
    EXPECT_FALSE(shimanodi2controller::isDi2(deviceNamed(QString())));
}
