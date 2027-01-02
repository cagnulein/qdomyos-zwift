#include <QtQuickTest>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QSettings>
#include <QTemporaryDir>
#include <QVariantMap>

#include "currentsetup.h"

// The settings pages of the app in Qt Quick Test, see tst_settingspages.qml

// AndroidStatusBar 1.0 of the app: what the pages read of it, on a phone without a curved screen
class StatusBar : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasWaterfallDisplay MEMBER m_waterfall CONSTANT)
    Q_PROPERTY(int waterfallLeftInset MEMBER m_inset CONSTANT)
    Q_PROPERTY(int waterfallRightInset MEMBER m_inset CONSTANT)

    bool m_waterfall = false;
    int m_inset = 0;
};

// "app" in the tests: the store of the settings and the machine of homeform, both in a folder of their own
class App : public QObject {
    Q_OBJECT

  public:
    App() { useFolder(); }

    // A fresh start with these settings and no machine
    Q_INVOKABLE void reset(const QVariantMap &values) {
        m_run++;
        useFolder();
        QSettings store;
        for (auto it = values.constBegin(); it != values.constEnd(); ++it)
            store.setValue(it.key(), it.value());
        store.sync();
    }

    // The files are read anew: in a copy of the folder, because QSettings keeps what it has read of a file
    Q_INVOKABLE bool restart() {
        QSettings().sync();
        const QString store = storeFile();
        const QString machine = machineFile();
        m_run++;
        QDir().mkpath(folder());
        const bool copied = QFile::copy(machine, machineFile()) || !QFile::exists(machine);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder());
        QDir().mkpath(QFileInfo(storeFile()).path());
        const bool stored = QFile::copy(store, storeFile());
        useFolder();
        return copied && stored;
    }

    // As homeform::saveConnectedDevices(), which comes every second
    Q_INVOKABLE void use(const QString &kind, bool connected) {
        m_inUse = kind == QLatin1String("bike")        ? BIKE
                  : kind == QLatin1String("treadmill") ? TREADMILL
                  : kind == QLatin1String("rower")     ? ROWING
                                                       : ELLIPTICAL;
        m_machine->use(m_inUse, connected ? CurrentSetup::Connected : CurrentSetup::NotConnected);
    }
    Q_INVOKABLE void disconnect() { m_inUse = UNKNOWN; }
    Q_INVOKABLE QString lastMachine() const { return m_machine->kind(m_inUse, {}); }

    Q_INVOKABLE QVariantMap stored() const {
        QSettings store;
        store.sync();
        QVariantMap values;
        const QStringList keys = store.allKeys();
        for (const QString &key : keys)
            values.insert(key, store.value(key).toString());
        return values;
    }

  private:
    QString folder() const { return m_dir.filePath(QString::number(m_run)); }
    QString machineFile() const { return folder() + QStringLiteral("/last-machine.txt"); }
    static QString storeFile() { return QSettings().fileName(); }
    void useFolder() {
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder());
        m_machine.reset(new LastMachine(machineFile()));
        m_inUse = UNKNOWN;
    }

    QTemporaryDir m_dir;
    int m_run = 0;
    QScopedPointer<LastMachine> m_machine;
    BLUETOOTH_TYPE m_inUse = UNKNOWN;
};

class Setup : public QObject {
    Q_OBJECT

  public:
    // Before anything reads a setting
    Setup() {
        QCoreApplication::setOrganizationName(QStringLiteral("QZ tests"));
        QCoreApplication::setApplicationName(QStringLiteral("pages"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QQuickStyle::setStyle(QStringLiteral("Material"));
        m_app.reset(new App);
    }

  public slots:
    void qmlEngineAvailable(QQmlEngine *engine) {
        qmlRegisterSingletonType<StatusBar>("AndroidStatusBar", 1, 0, "AndroidStatusBar",
                                            [](QQmlEngine *, QJSEngine *) -> QObject * { return new StatusBar; });
        engine->rootContext()->setContextProperty(QStringLiteral("app"), m_app.data());
        engine->rootContext()->setContextProperty(QStringLiteral("OS_VERSION"), QStringLiteral("Other"));
        engine->rootContext()->setContextProperty(QStringLiteral("CHARTJS"), true);
    }

  private:
    QScopedPointer<App> m_app;
};

int main(int argc, char **argv) {
    // The settings search reads the pages from the resources with XMLHttpRequest
    qputenv("QML_XHR_ALLOW_FILE_READ", "1");
    // Qt.labs.platform and QtQuick.Dialogs of the pages need widgets
    QApplication application(argc, argv);
    Setup setup;
    return quick_test_main_with_setup(argc, argv, "pages", QUICK_TEST_SOURCE_DIR, &setup);
}

#include "main.moc"
