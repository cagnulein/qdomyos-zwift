#include "virtualdevice.h"
#include <QBluetoothLocalDevice>
#include <QDebug>
#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif

virtualdevice::virtualdevice(QObject *parent)
    : QObject{parent}
{

}

virtualdevice::~virtualdevice() {
    qDebug() << "Deleting virtual device";
}

// BLUETOOTH_CONNECT only: it is what reading the adapter and the GATT server need. BLUETOOTH_SCAN may still be
// denied with it granted (Don't allow on the first request at start, Allow on the next one): then the scan asks
// for it again by itself (qt-patches/android/5.15.0/0006). Below Android 12 the permission does not exist and
// would read as denied.
bool virtualdevice::bluetoothPermissionDenied() {
#ifdef Q_OS_ANDROID
    return QtAndroid::androidSdkVersion() >= 31 &&
           QtAndroid::checkPermission(QStringLiteral("android.permission.BLUETOOTH_CONNECT")) ==
               QtAndroid::PermissionResult::Denied;
#else
    return false;
#endif
}

// Without an adapter (Android emulators, Waydroid) the GATT server cannot open and Android aborts QZ,
// so a virtual device then runs as with virtual_device_bluetooth off. Also used by bluetooth.cpp.
// Without the permission the adapter cannot be used either, and allDevices() must not be called: it reads
// the name and the address of the adapter, both throw a SecurityException, and Qt 5 leaves it pending,
// so the next JNI call aborts QZ (QTBUG-122135, fixed in Qt 6.7.1).
bool virtualdevice::noBluetoothAdapter() {
#if !defined(WIN32) && !defined(Q_OS_IOS)
    return bluetoothPermissionDenied() || QBluetoothLocalDevice::allDevices().isEmpty();
#else
    return false;
#endif
}

QString virtualdevice::nameOnAir(const QString &name) {
#ifdef Q_OS_ANDROID
    Q_UNUSED(name)
    const QList<QBluetoothHostInfo> adapters = QBluetoothLocalDevice::allDevices();
    return adapters.isEmpty() ? QString() : adapters.first().name();
#else
    return name;
#endif
}
