#include <gtest/gtest.h>

#include "devices/fitshowtreadmill/fitshowadvertisement.h"

// Manufacturer data from real FitShow (FS-) modules, as QZ logs it in deviceDiscovered: company id, then the
// 10 bytes Qt returns for it.
static int typeOf(uint16_t companyId, const char *hex) { return fitshowAdvertisedType(companyId, QByteArray::fromHex(hex)); }

TEST(FitShowAdvertisement, RealBikesSayBike) {
    EXPECT_EQ(typeOf(0x4E26, "4f20044d50300000002e"), FITSHOW_TYPE_INDOOR_BIKE); // FS-495B40
    EXPECT_EQ(typeOf(0x0450, "6d202157734a0f780021"), FITSHOW_TYPE_INDOOR_BIKE); // FS-FFE423
    EXPECT_EQ(typeOf(0x07EA, "842086b8013100000047"), FITSHOW_TYPE_INDOOR_BIKE); // FS-E31A0B
    EXPECT_TRUE(fitshowAdvertisedTypeIsBike(typeOf(0x4E26, "4f20044d50300000002e")));
}

TEST(FitShowAdvertisement, RealTreadmillsAndRowerAreNotBikes) {
    EXPECT_EQ(typeOf(0x099D, "3b0059be72e985230075"), FITSHOW_TYPE_TREADMILL); // FS-519833
    EXPECT_EQ(typeOf(0x03F8, "3c0075b37e7a00000005"), FITSHOW_TYPE_TREADMILL); // TR510-T
    EXPECT_EQ(typeOf(0x03EA, "733044290000000000c7"), FITSHOW_TYPE_ROWER);     // FS-442900
    EXPECT_FALSE(fitshowAdvertisedTypeIsBike(FITSHOW_TYPE_TREADMILL));
    EXPECT_FALSE(fitshowAdvertisedTypeIsBike(FITSHOW_TYPE_ROWER));
    EXPECT_FALSE(fitshowAdvertisedTypeIsBike(FITSHOW_TYPE_UNKNOWN));
}

TEST(FitShowAdvertisement, OnlyTheRowerSaysRower) {
    EXPECT_TRUE(fitshowAdvertisedTypeIsRower(typeOf(0x03EA, "733044290000000000c7"))); // FS-442900
    EXPECT_FALSE(fitshowAdvertisedTypeIsRower(typeOf(0x4E26, "4f20044d50300000002e"))); // FS-495B40, bike
    EXPECT_FALSE(fitshowAdvertisedTypeIsRower(typeOf(0x099D, "3b0059be72e985230075"))); // FS-519833, treadmill
    EXPECT_FALSE(fitshowAdvertisedTypeIsRower(FITSHOW_TYPE_BIKE));
    EXPECT_FALSE(fitshowAdvertisedTypeIsRower(FITSHOW_TYPE_UNKNOWN));
}

TEST(FitShowAdvertisement, BikeTypeFour) {
    // FS-495B40 with type 4 in byte 1 (0x20 -> 0x40), checksum fixed accordingly (0x2e ^ 0x20 ^ 0x40)
    EXPECT_EQ(typeOf(0x4E26, "4f40044d50300000004e"), FITSHOW_TYPE_BIKE);
    EXPECT_TRUE(fitshowAdvertisedTypeIsBike(FITSHOW_TYPE_BIKE));
}

TEST(FitShowAdvertisement, OtherDataIsUnknown) {
    EXPECT_EQ(typeOf(0x4E26, "4f20044d50300000002f"), FITSHOW_TYPE_UNKNOWN); // wrong checksum
    EXPECT_EQ(typeOf(0x4E27, "4f20044d50300000002e"), FITSHOW_TYPE_UNKNOWN); // checksum covers the company id
    EXPECT_EQ(typeOf(0x4E26, "4f20044d503000000000"), FITSHOW_TYPE_UNKNOWN); // checksum must be in byte 9
    EXPECT_EQ(typeOf(0x4E26, "4f20044d50300000002e00"), FITSHOW_TYPE_UNKNOWN); // 11 bytes
    EXPECT_EQ(typeOf(0x4E26, "4f20044d503000002e"), FITSHOW_TYPE_UNKNOWN);     // 9 bytes
    EXPECT_EQ(typeOf(0x4E26, ""), FITSHOW_TYPE_UNKNOWN);
    // 0x90CB uses another layout: a valid-looking checksum must not be read as a type
    EXPECT_EQ(typeOf(0x90CB, "0020000000000000007b"), FITSHOW_TYPE_UNKNOWN);
}
