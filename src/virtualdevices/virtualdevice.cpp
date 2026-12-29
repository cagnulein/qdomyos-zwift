#include "virtualdevice.h"
#include <QBluetoothLocalDevice>
#include <QDebug>
#include <QLowEnergyController>
#include <QLowEnergyService>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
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
    if (QNativeInterface::QAndroidApplication::sdkVersion() < 31)
        return false;
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const QJniObject permission = QJniObject::fromString(QStringLiteral("android.permission.BLUETOOTH_CONNECT"));
    return !context.isValid() || context.callMethod<jint>("checkSelfPermission", "(Ljava/lang/String;)I",
                                                          permission.object<jstring>()) != 0;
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

#ifdef Q_OS_ANDROID
bool virtualdevice::bluetoothOff() {
    const QJniObject adapter = QJniObject::callStaticObjectMethod(
        "android/bluetooth/BluetoothAdapter", "getDefaultAdapter", "()Landroid/bluetooth/BluetoothAdapter;");
    return !adapter.isValid() || adapter.callMethod<jint>("getState") != 12; // BluetoothAdapter.STATE_ON
}

QStringList virtualdevice::linkedDevices() {
    const QJniObject list = QJniObject::callStaticObjectMethod(
        "org/cagnulen/qdomyoszwift/BleAdvertiser", "linkedDevices", "(Landroid/content/Context;)Ljava/lang/String;",
        QNativeInterface::QAndroidApplication::context().object());
    return list.toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
}
#endif

bool virtualdevice::waitForClose(QLowEnergyController *controller, const std::function<void()> &next) {
#ifdef Q_OS_ANDROID
    if (m_waitsForClose)
        return true;
    if (controller->state() != QLowEnergyController::ClosingState)
        return false;
    m_waitsForClose = true;
    QObject *waiter = new QObject(this);
    // queued: Qt emits it in the middle of its own handling of the closed server
    connect(
        controller, &QLowEnergyController::stateChanged, waiter,
        [this, controller, waiter, next]() {
            if (!m_waitsForClose || controller->state() != QLowEnergyController::UnconnectedState)
                return;
            m_waitsForClose = false;
            waiter->deleteLater();
            next();
        },
        Qt::QueuedConnection);
    return true;
#else
    Q_UNUSED(controller)
    Q_UNUSED(next)
    return false;
#endif
}

void virtualdevice::followApps(const QList<QLowEnergyService *> &services) {
#ifdef Q_OS_ANDROID
    m_appLinks.clear(); // a new server has no clients
    for (QLowEnergyService *service : services) {
        if (!service)
            continue;
        connect(service, &QLowEnergyService::descriptorWritten, this,
                [this](const QLowEnergyDescriptor &descriptor, const QByteArray &value) {
                    // the first byte is 0 when a client unsubscribes
                    if (descriptor.uuid() ==
                            QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration) &&
                        !value.isEmpty() && value.at(0) != 0)
                        m_appLinks = linkedDevices();
                });
    }
#else
    Q_UNUSED(services)
#endif
}
