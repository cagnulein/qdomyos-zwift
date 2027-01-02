#include <gtest/gtest.h>
#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QResource>
#include <QScopedPointer>
#include <QTimer>
#include "Devices/devicetestdataindex.h"
#include "accessibletextedit.h"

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

// The edits Voice Access asks for on Android (accessibletextedit.h), on a real TextField and TextArea. Each
// failed check is printed; the exit code is their number. The fields are in no window, so they have no
// keyboard focus and the reset of the keyboard in run() is not tested here
static int runAccessibleTextEditProbe(int argc, char *argv[])
{
    using namespace accessibleTextEdit;

    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick 2.12\n"
                      "import QtQuick.Controls 2.12\n"
                      "Item {\n"
                      "    property int edits: 0\n"
                      "    TextField { objectName: \"plain\"; text: \"pulse\"; onTextEdited: parent.edits++ }\n"
                      "    TextField { objectName: \"number\"; text: \"72\"; maximumLength: 4\n"
                      "        validator: IntValidator { bottom: 0; top: 9999 } }\n"
                      "    TextField { objectName: \"password\"; text: \"secret\"; echoMode: TextInput.Password }\n"
                      "    TextArea { objectName: \"area\"; text: \"one\" }\n"
                      "}\n",
                      QUrl());
    QScopedPointer<QObject> root(component.create());
    if (!root) {
        qWarning() << component.errorString();
        return 100;
    }

    int failed = 0;
    const auto check = [&failed](bool ok, const char *what) {
        if (ok)
            return;
        ++failed;
        qWarning() << "accessible text edit failed:" << what;
    };
    const auto text = [](QQuickItem *field) { return field->property("text").toString(); };
    const auto cursor = [](QQuickItem *field) { return field->property("cursorPosition").toInt(); };
    // as nativeAccessibleEdit() does it: whether the service is told that the edit was made
    const auto edit = [](QQuickItem *field, int action, const QString &value = QString(), int start = -1, int end = -1,
                         bool editing = true) {
        const Kind kind = kindOf(field, editing, action, value, start, end);
        run(field, kind, value, start, end);
        return kind != Kind::None;
    };
    QQuickItem *plain = root->findChild<QQuickItem *>("plain");
    QQuickItem *number = root->findChild<QQuickItem *>("number");
    QQuickItem *password = root->findChild<QQuickItem *>("password");
    QQuickItem *area = root->findChild<QQuickItem *>("area");
    if (!plain || !number || !password || !area)
        return 101;

    check(edit(plain, ActionSetText, "speed zone") && text(plain) == "speed zone", "text set");
    check(root->property("edits").toInt() == 1, "textEdited once for a text set");
    check(cursor(plain) == 10, "cursor after the text set");
    check(edit(plain, ActionSetText, "speed zone") && root->property("edits").toInt() == 1,
          "no textEdited for the same text");
    check(!edit(plain, ActionSetText, "lost", -1, -1, false) && text(plain) == "speed zone",
          "no text set in a field that is not edited");
    check(!edit(plain, ActionSetSelection, QString(), 0, 5, false), "no selection in a field that is not edited");

    check(edit(plain, ActionSetSelection, QString(), 0, 5) && plain->property("selectedText").toString() == "speed",
          "selection");
    check(edit(plain, ActionSetSelection) && plain->property("selectedText").toString().isEmpty(), "selection cleared");
    check(edit(plain, ActionSetSelection, QString(), 3, 3) && cursor(plain) == 3, "cursor moved");
    check(!edit(plain, ActionSetSelection, QString(), 0, 11) && !edit(plain, ActionSetSelection, QString(), -1, 2),
          "selection out of the text refused");
    check(!edit(plain, ActionCut) && !edit(plain, ActionCopy), "nothing to cut or copy without a selection");
    check(edit(plain, ActionSetSelection, QString(), 5, 10) && edit(plain, ActionCut) && text(plain) == "speed", "cut");
    QGuiApplication::clipboard()->setText(" up");
    check(edit(plain, ActionPaste) && text(plain) == "speed up", "paste at the cursor");
    check(edit(plain, ActionSetSelection, QString(), 0, 5) && edit(plain, ActionSetText, "x") && text(plain) == "x",
          "text set over a selection");
    check(edit(plain, ActionSetText, QString()) && text(plain).isEmpty() && cursor(plain) == 0, "text cleared");
    check(edit(plain, ActionSetText, "hel") && text(plain) == "hel", "text set in an empty field");

    // a word being composed is on the screen, not in the text
    QInputMethodEvent composing("lo", {});
    QCoreApplication::sendEvent(plain, &composing);
    const Content shown = content(plain, text(plain));
    check(text(plain) == "hel" && shown.text == "hello" && shown.cursor == 5, "word being composed read");
    check(kindOf(plain, true, ActionSetSelection, QString(), 5, 5) == Kind::Select, "word being composed counted");

    // the cursor inside that word, as the keyboard gives it
    QTimer refresh;
    refresh.setSingleShot(true);
    refresh.setInterval(0);
    ComposedCursorFilter filter(&refresh);
    const auto compose = [&refresh](QQuickItem *field, const QString &word, int cursorInWord = -1) {
        QList<QInputMethodEvent::Attribute> attributes;
        if (cursorInWord != -1)
            attributes.append(QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, cursorInWord, 1, QVariant()));
        QInputMethodEvent event(word, attributes);
        refresh.stop();
        QCoreApplication::sendEvent(field, &event);
    };
    const auto shownCursor = [&text](QQuickItem *field) { return content(field, text(field)).cursor; };
    for (QQuickItem *field : {plain, area}) {
        // twice, as at each focus of the field
        field->installEventFilter(&filter);
        field->installEventFilter(&filter);
        field->setProperty("text", "hel");
        field->setProperty("cursorPosition", 3);
        compose(field, "lo", 0);
        check(content(field, text(field)).text == "hello" && shownCursor(field) == 3 && refresh.isActive(),
              "cursor before the word being composed");
        compose(field, "lo", 1);
        check(shownCursor(field) == 4 && refresh.isActive(), "cursor inside the word being composed");
        compose(field, "lo");
        check(shownCursor(field) == 5 && refresh.isActive(), "cursor after the word being composed");
        compose(field, "lo", 0);
        const bool kept = field->property(ComposedCursorProperty).isValid();
        compose(field, QString());
        check(kept && text(field) == "hel" && shownCursor(field) == 3 &&
                  !field->property(ComposedCursorProperty).isValid(),
              "cursor in the word forgotten with the word");
        // a word of the text taken back to be composed, in one event (focusObjectStartComposing(),
        // qandroidinputcontext.cpp:1174-1181): its cursor stays where it was
        for (const int position : {5, 2}) {
            field->setProperty("text", "hello");
            field->setProperty("cursorPosition", position);
            QInputMethodEvent taken("hello", {QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, position, 1)});
            taken.setCommitString(QString(), -position, 5);
            refresh.stop();
            QCoreApplication::sendEvent(field, &taken);
            check(text(field).isEmpty() && content(field, text(field)).text == "hello" &&
                      shownCursor(field) == position && refresh.isActive() &&
                      field->property(ComposedCursorProperty).toInt() == position,
                  "cursor of a word taken back to be composed");
            compose(field, QString());
        }
    }

    check(!edit(number, ActionSetText, "7a") && text(number) == "72", "text the validator refuses");
    check(edit(number, ActionSetText, "80") && text(number) == "80", "number set");
    check(edit(number, ActionSetText, "12345") && text(number) == "1234", "text cut to maximumLength");

    check(isPassword(password) && !isPassword(plain) && !isPassword(area), "password told");
    check(!edit(password, ActionSetText, "other") && text(password) == "secret", "password not replaced");
    check(!edit(password, ActionSetSelection, QString(), 0, 6), "password not selected");
    QMetaObject::invokeMethod(password, "selectAll");
    check(!edit(password, ActionCopy) && !edit(password, ActionCut) && text(password) == "secret", "password not copied");
    password->setProperty("text", QString());
    check(edit(password, ActionSetText, "other") && text(password) == "other", "password set in an empty field");

    check(edit(area, ActionSetText, "one\ntwo") && text(area) == "one\ntwo" && cursor(area) == 7, "text area set");
    check(edit(area, ActionSetSelection, QString(), 4, 7) && area->property("selectedText").toString() == "two",
          "text area selection");
    check(edit(area, ActionSetText, "new") && text(area) == "new" && cursor(area) == 3,
          "text area replaced from its second line");
    QMetaObject::invokeMethod(area, "undo");
    check(text(area) == "one\ntwo", "text area undone at once");
    // Qt keeps the paragraph of the cursor over a replacement that ends with a new line
    area->setProperty("text", "one\ntwo\nthree\nfour");
    area->setProperty("cursorPosition", 0);
    check(edit(area, ActionSetText, "a\n") && text(area) == "a\n" && cursor(area) == 2,
          "text area of four paragraphs replaced by a text with a new line at its end");
    area->setProperty("text", "one\ntwo\nthree\nfour");
    check(edit(area, ActionSetSelection, QString(), 5, 18) && edit(area, ActionSetText, "b\n") && text(area) == "b\n",
          "text area replaced over a selection up to its end");

    return failed;
}

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--settings-label-layout-probe"))
            return runSettingsLabelLayoutProbe(argc, argv);
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--ui-button-press-probe"))
            return runUiButtonPressProbe(argc, argv);
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--accessible-text-edit-probe"))
            return runAccessibleTextEditProbe(argc, argv);
    }

    QCoreApplication app{argc, argv};
    // Without an organization QSettings has no registry key on Windows: what a test writes is lost
    QCoreApplication::setOrganizationName(QStringLiteral("QDomyosZwiftTests"));
    QCoreApplication::setApplicationName(QStringLiteral("qdomyos-zwift-tests"));

    DeviceTestDataIndex::Initialize();

    QTimer::singleShot(0, [&]()
                       {
                           ::testing::InitGoogleTest(&argc, argv);
                           auto testResult = RUN_ALL_TESTS();
                           app.exit(testResult);
                       });

    return app.exec();
}
