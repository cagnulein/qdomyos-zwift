#ifndef ACCESSIBLETEXTEDIT_H
#define ACCESSIBLETEXTEDIT_H

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>
#include <QTimer>
#include <QValidator>
#include <QVariant>

// The edits of a text field (TextField, TextArea) that an accessibility service of Android asks for
// (AccessibilityNodeInfo actions): Voice Access types, selects and pastes with them, where a finger would
// use the keyboard. main.cpp calls these on the Qt thread for CustomQtActivity (nativeAccessibleEdit);
// here, apart from Android, so tst/ runs them. The lines of Qt named below are of 5.15.0.
namespace accessibleTextEdit {

enum class Kind { None, SetText, Select, Deselect, Paste, Cut, Copy };

// AccessibilityNodeInfo.ACTION_...
enum Action {
    ActionCopy = 0x00004000,
    ActionPaste = 0x00008000,
    ActionCut = 0x00010000,
    ActionSetSelection = 0x00020000,
    ActionSetText = 0x00200000
};

// A password: its text is given to no service. TextEdit has no echoMode: 0, Normal
inline bool isPassword(const QQuickItem *field) { return field->property("echoMode").toInt() != 0; }

// A word the keyboard is still composing: on the screen, but not in the text property yet
inline QString composedText(const QQuickItem *field) { return field->property("preeditText").toString(); }

// Where the cursor is in the word being composed, set by ComposedCursorFilter; not set: after the word
constexpr const char *ComposedCursorProperty = "qzComposedCursor";

// Keeps the cursor of the word being composed. The keyboard also takes a word already typed to compose it,
// with the cursor before it or inside (setComposingRegion(), qandroidinputcontext.cpp:1501-1558, 1148-1182),
// and no property of the field gives that position: cursorPosition is the start of the word. So it is read
// from the input method event, as the field reads it (qquicktextinput.cpp:3472-3480,
// qquicktextcontrol.cpp:1362-1369). The filter runs before the field takes the event
// (qcoreapplication.cpp:1216-1222), the timer it starts only after that, from the event loop. The other
// signals are not enough: a move of the cursor inside the word (qandroidinputcontext.cpp:1571-1590) emits
// neither preeditTextChanged nor cursorPositionChanged
class ComposedCursorFilter : public QObject {
  public:
    explicit ComposedCursorFilter(QTimer *refresh) : m_refresh(refresh) {}

    bool eventFilter(QObject *field, QEvent *event) override {
        if (event->type() != QEvent::InputMethod)
            return false;
        const QInputMethodEvent *input = static_cast<QInputMethodEvent *>(event);
        QVariant cursor;
        if (!input->preeditString().isEmpty()) {
            for (const QInputMethodEvent::Attribute &attribute : input->attributes()) {
                if (attribute.type == QInputMethodEvent::Cursor)
                    cursor = attribute.start;
            }
        }
        if (field->property(ComposedCursorProperty) != cursor) {
            field->setProperty(ComposedCursorProperty, cursor);
            if (m_refresh)
                m_refresh->start();
        }
        return false;
    }

  private:
    QPointer<QTimer> m_refresh;
};

// What the field shows, value being its text without the word being composed, and the cursor in it
struct Content {
    QString text;
    int cursor = 0;
};

inline Content content(const QQuickItem *field, const QString &value) {
    const QString composed = composedText(field);
    Content found;
    const int cursor = qBound(0, field->property("cursorPosition").toInt(), value.size());
    found.text = value;
    found.text.insert(cursor, composed);
    const QVariant inWord = field->property(ComposedCursorProperty);
    found.cursor = cursor + (inWord.isValid() ? qBound(0, inWord.toInt(), composed.size()) : composed.size());
    return found;
}

// Whether a service may set the text and the selection of a field that can be edited: only where it can read
// the text. It puts the word it adds into the text it read and sets the whole, which would erase a text it
// could not read. So the field being edited (editing: it has the keyboard focus), as only that one gives its
// text (nodeData() of main.cpp), and of a password, which none gives, only an empty one: a paste still adds
// to the others.
inline bool isReplaceable(const QQuickItem *field, bool editing) {
    return editing &&
           (!isPassword(field) || (field->property("length").toInt() == 0 && composedText(field).isEmpty()));
}

// What an action with these arguments does to a field that can be edited, or None when it cannot
inline Kind kindOf(const QQuickItem *field, bool editing, int action, const QString &text, int start, int end) {
    // with the word being composed, as the service reads the text (content()): run() commits it first
    const int length = field->property("length").toInt() + composedText(field).size();
    // a password field copies nothing (TextInput copies and cuts with echoMode Normal only)
    const bool hasSelection = !isPassword(field) && !field->property("selectedText").toString().isEmpty();
    switch (action) {
    case ActionSetText:
        if (!isReplaceable(field, editing))
            return Kind::None;
        // not a text the validator of the field refuses: the field would stay as it was, as with the
        // keyboard (finishChange() undoes it, qquicktextinput.cpp:3589-3594), and the service is told so
        if (const QValidator *validator =
                qobject_cast<QValidator *>(field->property("validator").value<QObject *>())) {
            // the field cuts it to maximumLength before it is validated (TextEdit has no such property)
            const QVariant longest = field->property("maximumLength");
            QString checked = longest.isValid() ? text.left(longest.toInt()) : text;
            int pos = checked.size();
            if (validator->validate(checked, pos) == QValidator::Invalid)
                return Kind::None;
        }
        return Kind::SetText;
    case ActionSetSelection:
        if (!isReplaceable(field, editing))
            return Kind::None;
        // none given clears the selection, as an EditText does; out of the text it is refused
        if (start == -1 && end == -1)
            return Kind::Deselect;
        if (start < 0 || end < 0 || start > length || end > length)
            return Kind::None;
        return Kind::Select;
    case ActionPaste:
        // always, though an empty clipboard or the validator can leave the field as it is: the clipboard is
        // read by the paste itself, not here, where the Android UI thread waits for the answer. Not by
        // canPaste: Qt keeps it until the clipboard tells of a change (canPasteValid,
        // qquicktextinput.cpp:2466-2475), and text copied in another app may not have
        return Kind::Paste;
    case ActionCut:
        return hasSelection ? Kind::Cut : Kind::None;
    case ActionCopy:
        return hasSelection ? Kind::Copy : Kind::None;
    default:
        return Kind::None;
    }
}

// The edit, as the keyboard would make it. The text is replaced by one input method event, as for VoiceOver
// (textChanged of QZNativeTextEditor, ios_app_delegate.mm), not set (Qt's QAccessibleQuickItem::setText()
// sets the text property): so the validator and maximumLength of a TextField work, it emits textEdited for
// the replacement, as typing does (a word still being composed, taken into the text before, emits its own),
// while a text set emits none (internalSetText(s, -1, false), qquicktextinput.cpp:148), and a field that
// keeps its value on textEdited (the keys of settings-shortcuts.qml) would not keep it. A TextArea counts the
// replacement from its cursor too (QQuickTextControlPrivate::inputMethodEvent(), qquicktextcontrol.cpp) and
// keeps its undo history, which a text set clears. The cursor ends after the text, as an EditText puts it.
// select() and deselect() because Qt 5.15's setSelection() is empty (qaccessiblequickitem.cpp:603).
inline void run(QQuickItem *item, Kind kind, const QString &text, int start, int end) {
    if (!item || kind == Kind::None)
        return;
    // a handler of textEdited may remove the field (a delegate of a filtered list)
    const QPointer<QQuickItem> field(item);
    // the keyboard is reset first, as setText() does (cancelPreedit(), qquicktextinput.cpp:146): on
    // Android reset() puts a word still being composed into the text, forgets it and has the keyboard
    // read the field anew (qandroidinputcontext.cpp:559-573), so the edit counts that word too and it does
    // not come back with the next key; commit() alone keeps the word it had (:575-578, 1184-1206)
    if (item->hasActiveFocus() && (kind == Kind::SetText || !composedText(item).isEmpty()))
        QGuiApplication::inputMethod()->reset();
    if (!field)
        return;
    switch (kind) {
    case Kind::SetText:
        // the same text is no edit: textEdited would come for it too
        if (field->property("text").toString() != text) {
            // from the end of the text: for a text that ends with a new line a TextArea keeps the paragraph of its
            // cursor over the replacement (inputMethodEvent(), qquicktextcontrol.cpp), and of the paragraphs
            // removed only the last one stays (remove_block(), qtextdocument_p.cpp:534): the others are freed.
            // This clears a selection too, which the event would remove before it counts
            field->setProperty("cursorPosition", field->property("length"));
            if (!field)
                return;
            const int length = field->property("length").toInt();
            QInputMethodEvent event;
            event.setCommitString(text, -length, length);
            QCoreApplication::sendEvent(field.data(), &event);
        }
        if (field)
            field->setProperty("cursorPosition", field->property("length"));
        break;
    case Kind::Select:
        QMetaObject::invokeMethod(field.data(), "select", Q_ARG(int, start), Q_ARG(int, end));
        break;
    case Kind::Deselect:
        QMetaObject::invokeMethod(field.data(), "deselect");
        break;
    case Kind::Paste:
        QMetaObject::invokeMethod(field.data(), "paste");
        break;
    case Kind::Cut:
        QMetaObject::invokeMethod(field.data(), "cut");
        break;
    case Kind::Copy:
        QMetaObject::invokeMethod(field.data(), "copy");
        break;
    case Kind::None:
        break;
    }
}

} // namespace accessibleTextEdit

#endif // ACCESSIBLETEXTEDIT_H
