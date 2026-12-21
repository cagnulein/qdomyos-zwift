#include <gtest/gtest.h>
#include "devices/trxappgateusbbike/trxappgateusbbike.h"

TEST(ToorxSrx500Gatt, SelectsIsscWhenFff0IsMissing) {
    const QBluetoothUuid issc(QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455"));
    const auto selected = trxappgateusbbike::selectSrx500Gatt({issc});
    EXPECT_EQ(selected.service, issc);
    EXPECT_EQ(selected.write, QBluetoothUuid(QStringLiteral("49535343-8841-43f4-a8d4-ecbe34729bb3")));
    EXPECT_EQ(selected.notify, QBluetoothUuid(QStringLiteral("49535343-1e4d-4bd9-ba61-23c647249616")));
}

TEST(ToorxSrx500Gatt, KeepsFff0WhenPresentOrNoKnownService) {
    const QBluetoothUuid fff0(QStringLiteral("0000fff0-0000-1000-8000-00805f9b34fb"));
    const QBluetoothUuid issc(QStringLiteral("49535343-fe7d-4ae5-8fa9-9fafd205e455"));
    for (const QList<QBluetoothUuid> services : {QList<QBluetoothUuid>{fff0}, {fff0, issc}, {}}) {
        const auto selected = trxappgateusbbike::selectSrx500Gatt(services);
        EXPECT_EQ(selected.service, fff0);
        EXPECT_EQ(selected.write, QBluetoothUuid(QStringLiteral("0000fff2-0000-1000-8000-00805f9b34fb")));
        EXPECT_EQ(selected.notify, QBluetoothUuid(QStringLiteral("0000fff1-0000-1000-8000-00805f9b34fb")));
    }
}
