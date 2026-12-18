#include <QBluetoothUuid>
#include <QCoreApplication>
#include <QDebug>
#include <QPluginLoader>
#include <QSslSocket>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2)
        return 2;

    const QBluetoothUuid heartRate(QBluetoothUuid::HeartRate);
    if (heartRate.isNull() || !QSslSocket::supportsSsl()) {
        qCritical() << "Qt Bluetooth or SSL backend failed";
        return 1;
    }

    QPluginLoader media(app.arguments().at(1)
                        + "/mediaservice/libqavfmediaplayer.dylib");
    if (!media.instance()) {
        qCritical() << media.errorString();
        return 1;
    }

    qInfo() << "QZ_QT_BACKENDS_OK" << QSslSocket::sslLibraryVersionString();
    return 0;
}
