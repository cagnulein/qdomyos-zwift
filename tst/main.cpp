#include <gtest/gtest.h>
#include <QAccessible>
#include <QApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QResource>
#include <QScopedPointer>
#include <QTimer>
#include <QSettings>
#include <QTemporaryDir>
#include "Devices/devicetestdataindex.h"

// https://forum.qt.io/topic/84229/is-there-a-canonical-way-to-set-up-qapplication-and-google-test-together/2

static int runSettingsLabelLayoutProbe(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    Q_INIT_RESOURCE(qml);

    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/IndicatorOnlySwitch.qml")));
    if (component.isError())
        return 10;

    QScopedPointer<QObject> object(component.create());
    if (!object)
        return 11;

    object->setProperty("width", 280.0);
    object->setProperty(
        "text",
        QStringLiteral("Nutze Apple Watch Cadence für gefälschte Laufbandgeschwindigkeitsberechnung mit Donaudampfschifffahrtsgesellschaftskapitän"));

    // Let Component.onCompleted / Qt.callLater apply the wrapping settings and
    // let the Material IconLabel recalculate its implicit size.
    for (int i = 0; i < 3; ++i)
        app.processEvents();

    QObject *contentItem = object->property("contentItem").value<QObject *>();
    QObject *label = object->findChild<QObject *>(QStringLiteral("label"), Qt::FindChildrenRecursively);
    if (!contentItem || !label)
        return 12;

    const int lineCount = label->property("lineCount").toInt();
    if (lineCount != 2)
        return 13;

    if (!label->property("truncated").toBool())
        return 14;

    const qreal implicitHeight = object->property("implicitHeight").toReal();
    object->setProperty("height", implicitHeight);
    app.processEvents();

    const qreal contentWidth = contentItem->property("width").toReal();
    const qreal contentHeight = contentItem->property("height").toReal();
    const qreal labelX = label->property("x").toReal();
    const qreal labelY = label->property("y").toReal();
    const qreal labelWidth = label->property("width").toReal();
    const qreal labelHeight = label->property("height").toReal();

    constexpr qreal epsilon = 0.5;
    if (labelX < -epsilon || labelY < -epsilon ||
        labelX + labelWidth > contentWidth + epsilon ||
        labelY + labelHeight > contentHeight + epsilon)
        return 15;

    const qreal contentImplicitHeight = contentItem->property("implicitHeight").toReal();
    const qreal topPadding = object->property("topPadding").toReal();
    const qreal bottomPadding = object->property("bottomPadding").toReal();
    if (implicitHeight + epsilon < contentImplicitHeight + topPadding + bottomPadding)
        return 16;

    return 0;
}

// A screen reader's press of a UiButton, the way VoiceOver's double tap does it (the press action of
// the button's accessible interface): one clicked() while enabled, none while disabled or hidden
static int runUiButtonPressProbe(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    Q_INIT_RESOURCE(qml);

    QQmlEngine engine;
    QQmlComponent component(&engine);
    // In qrc:/ next to UiButton.qml, so the type resolves; the name gives the button an accessible
    // object of its own, as a screen reader that is on does
    component.setData("import QtQuick 2.12\n"
                      "UiButton { property int clicks: 0; property bool checkedAtClick: false; text: \"OK\";\n"
                      "    Accessible.name: text; onClicked: { clicks++; checkedAtClick = checked } }\n",
                      QUrl(QStringLiteral("qrc:/UiButtonPressProbe.qml")));
    if (component.isError())
        return 20;

    QScopedPointer<QObject> object(component.create());
    if (!object)
        return 21;
    app.processEvents();

    auto press = [&]() {
        QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(object.data());
        if (!iface || !iface->actionInterface())
            return false;
        iface->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
        app.processEvents();
        return true;
    };

    if (!press())
        return 22;
    if (object->property("clicks").toInt() != 1)
        return 23;

    object->setProperty("enabled", false);
    if (!press())
        return 22;
    if (object->property("clicks").toInt() != 1)
        return 24;

    object->setProperty("enabled", true);
    object->setProperty("visible", false);
    if (!press())
        return 22;
    if (object->property("clicks").toInt() != 1)
        return 25;

    // A checkable button (Changed on the settings page): the press changes checked before clicked(),
    // as a finger's release does, so onClicked reads the new state
    object->setProperty("visible", true);
    object->setProperty("checkable", true);
    if (!press())
        return 22;
    if (object->property("clicks").toInt() != 2 || !object->property("checked").toBool()
            || object->property("checkedAtClick").toBool() != true)
        return 26;

    return 0;
}

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--settings-label-layout-probe"))
            return runSettingsLabelLayoutProbe(argc, argv);
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--ui-button-press-probe"))
            return runUiButtonPressProbe(argc, argv);
    }

    QCoreApplication app{argc, argv};

    QTemporaryDir settingsDir;
    if (!settingsDir.isValid()) return 1;
    QCoreApplication::setOrganizationName(QStringLiteral("QZ-CI"));
    QCoreApplication::setApplicationName(QStringLiteral("QZ-tests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());

    DeviceTestDataIndex::Initialize();

    QTimer::singleShot(0, [&]()
                       {
                           ::testing::InitGoogleTest(&argc, argv);
                           auto testResult = RUN_ALL_TESTS();
                           app.exit(testResult);
                       });

    return app.exec();
}
