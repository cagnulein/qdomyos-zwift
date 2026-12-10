import QtQuick 2.12
import QtQuick.Templates 2.12 as T
import QtQuick.Controls 2.12
import QtQuick.Controls.impl 2.12
import QtQuick.Controls.Material 2.12
import QtQuick.Controls.Material.impl 2.12
import QtQuick.Layouts 1.12
// after QtQuick: Binding.restoreMode (passwordCharacter)
import QtQml 2.15

// TextField of the settings pages and the lists: the Qt 5.15 Material TextField, copied as
// is (qtquickcontrols2 5.15, src/imports/controls/material/TextField.qml), so nothing
// changes with the modern look off. Modern look: a filled field with rounded corners, like
// the ones of the workout editor, instead of the underline; the accent ring shows focus.
T.TextField {
    id: control

    readonly property bool modern: window.ui.modern
    readonly property int modernInset: modern ? 6 : 0
    // The placeholder as drawn: a narrow field can show a shorter one ("–" for "None")
    // while placeholderText, which the screen reader reads, keeps the word
    property string shownPlaceholder: passwordName !== "" ? "" : placeholderText
    // The name of a password field for the screen reader. Qt drops Accessible.name of a password field
    // (QQuickAccessibleAttached::name(), qquickaccessibleattached_p.h:120 v5.15.2, the same in Qt 6), and the
    // iOS plugin makes no element of an item with no name, value and description (quiview_accessibility.mm:49 v5.15.2):
    // an empty password field was not there for VoiceOver, the double tap opened no keyboard. The TextField
    // gives its placeholder as the description (qquicktextfield.cpp:552 v5.15.2; an Accessible.description set
    // here is overwritten by it in componentComplete): passwordName becomes the placeholder, not drawn.
    // VoiceOver reads it as the hint, TalkBack reads the description when the name is empty
    property string passwordName: ""
    placeholderText: passwordName
    // A field for a long free text - an e-mail, a login, a password, an address (set by
    // SettingsTextField and SettingsFormatField "ip"/"host"). In a settings row of the modern look
    // (UiSettingsRow) it goes under the label, across the row (the rows put its text from the left
    // there): at 120 with the padding of the filled field only the end of an address or of a password
    // showed. The classic look and the other rows - as before
    property bool wideText: false
    Layout.fillWidth: wideText && modern && !!parent && parent.stackedRow === true

    // Modern look: a password shows U+2022, as the password fields of Android. The default U+25CF
    // (qplatformtheme.cpp v5.15.0:498) is not in Roboto and comes from a fallback font with a larger
    // ascent, and Qt 5.15 draws such a line higher instead of lower (qquicktextinput.cpp v5.15.0:1923,
    // QTBUG-141251, fixed in Qt 6.12): the dots sat ~3 dp above the middle of the filled field. The
    // classic look keeps the default
    Binding {
        target: control
        property: "passwordCharacter"
        value: "•"
        when: control.modern
        restoreMode: Binding.RestoreBindingOrValue
    }

    implicitWidth: implicitBackgroundWidth + leftInset + rightInset
                   || Math.max(contentWidth, placeholder.implicitWidth) + leftPadding + rightPadding
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding,
                             placeholder.implicitHeight + topPadding + bottomPadding)

    // Modern: 48 tall with the 6 inset of Material buttons and combo boxes, so the visible
    // field is 36 like the OK button and the combo box next to it
    topInset: modernInset
    bottomInset: modernInset
    topPadding: modern ? 12 : 8
    bottomPadding: modern ? 12 : 16
    leftPadding: modern ? 14 : padding
    rightPadding: modern ? 14 : padding

    color: enabled ? Material.foreground : Material.hintTextColor
    selectionColor: Material.accentColor
    selectedTextColor: Material.primaryHighlightedTextColor
    placeholderTextColor: modern ? window.ui.textMuted : Material.hintTextColor
    verticalAlignment: TextInput.AlignVCenter

    // What a value may be – a number, a time, an address – is checked by the field that uses
    // this one (SettingsNumberField, SettingsFormatField); here only how the modern look
    // shows them.
    // A number field (set by the caller): modern look – the narrow width, a number
    // fits in 88, the 120 of the text fields left the long labels next to "75" or "35" wrapping
    property bool numberField: false
    readonly property bool narrow: modern && numberField && !timeShaped
    // The value is not valid (set by the caller): modern look –
    // a red ring around the field; the classic look draws its red line itself
    property bool invalid: false
    // A time field ("04:12:00"); set only when the text shows it: a page may bind it itself (the
    // search results field is created with no text), an assignment of false would break that
    // binding
    property bool timeShaped: false
    // "h:mm" or "h:mm:ss": digits only, the hours any length, minutes and seconds two digits
    function isTime(s) {
        var parts = String(s).split(":")
        if (parts.length < 2 || parts.length > 3)
            return false
        for (var i = 0; i < parts.length; i++) {
            var p = parts[i]
            if (p.length === 0 || (i > 0 && p.length !== 2))
                return false
            for (var j = 0; j < p.length; j++) {
                if (p[j] < "0" || p[j] > "9")
                    return false
            }
        }
        return true
    }
    Component.onCompleted: {
        if (!timeShaped && isTime(text))
            timeShaped = true
    }

    // VoiceOver and TalkBack: a double tap on the field is its press action. A text field has
    // none of its own (qaccessiblequickitem.cpp v5.15.2:231-259), so VoiceOver tapped the
    // middle of the field instead (quiaccessibilityelement.mm v5.15.2:170-183): for a field below
    // the visible part of a page that tap hit nothing, and the keyboard did not open. On
    // Android TalkBack's double tap comes to the same action through nativeAccessibleClick()
    // (main.cpp), in place of TalkBack's own tap on the middle of the field.
    Accessible.onPressAction: {
        if (!control.enabled)
            return
        if (control.modern && control.timeShaped) {
            pickerLoader.item.openFor(control.text)
            return
        }
        // iOS only: on Android the page is already scrolled to the item TalkBack is on
        // (scrollItemIntoView() in main.cpp) and the window pans for the keyboard
        if (Qt.platform.os === "ios")
            control.scrollOnScreen()
        control.forceActiveFocus()
        if (!control.readOnly)
            Qt.inputMethod.show()
    }
    // Scrolls the nearest Flickable that scrolls (a settings page, a list) so the field is in its
    // upper half, above the on-screen keyboard; nothing moves when the field is already there
    function scrollOnScreen() {
        for (var p = control.parent; p; p = p.parent) {
            if (typeof p.flick !== "function" || !p.contentItem || !p.interactive)
                continue
            var top = control.mapToItem(p.contentItem, 0, 0).y
            var visibleTop = p.contentY
            var visibleBottom = p.contentY + p.height / 2
            if (top >= visibleTop && top + control.height <= visibleBottom)
                return
            var lowest = p.originY + Math.max(0, p.contentHeight - p.height)
            p.contentY = Math.max(p.originY, Math.min(top - p.height / 4, lowest))
            return
        }
    }

    // Modern look: a time field ("00:32:00", the paces) is picked on wheels instead of typed:
    // the text keyboard had no digits row and the digit one no colon, and a bare "320" was
    // saved as garbage. The picker writes the text; the OK button of the row saves it as before
    readOnly: modern && timeShaped
    TapHandler {
        enabled: control.modern && control.timeShaped && control.enabled
        onTapped: pickerLoader.item.openFor(control.text)
    }
    // Made only for the time fields: a settings page has hundreds of text fields
    Loader {
        id: pickerLoader
        active: control.modern && control.timeShaped
        sourceComponent: pickerComponent
    }
    Component {
        id: pickerComponent
    UiPopup {
        id: timePicker
        parent: Overlay.overlay
        modal: true
        // Placed by x/y, not anchors.centerIn: centred by anchors, the popup grew out of the
        // corner while it opened. The wheels have a fixed size, so the height is known before
        // the first open and still follows the text of the labels and buttons; the width
        // never runs past a narrow screen
        x: Math.round((parent.width - width) / 2)
        y: Math.max(0, Math.round((parent.height - height) / 2))
        width: Math.min(292, parent.width - 16)
        height: Math.min(topPadding + contentItem.implicitHeight + bottomPadding, parent.height)
        padding: 16
        property bool withSeconds: true

        function openFor(value) {
            var parts = String(value).split(":").map(function (v) { return parseInt(v, 10) || 0 })
            withSeconds = parts.length > 2
            hours.currentIndex = Math.min(parts[0], 99)
            minutes.currentIndex = Math.min(parts[1] || 0, 59)
            seconds.currentIndex = withSeconds ? Math.min(parts[2] || 0, 59) : 0
            open()
        }
        function pad(n) { return n < 10 ? "0" + n : "" + n }

        contentItem: Column {
            spacing: 12
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 4
                // Which wheel is what: "00" alone does not say hours or minutes
                Row {
                    spacing: 4
                    Label { text: qsTr("hours"); width: 64; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: window.ui.fontCaption; color: window.ui.textMuted }
                    Item { width: timeColon.width; height: 1 }
                    Label { text: qsTr("min"); width: 64; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: window.ui.fontCaption; color: window.ui.textMuted }
                    Item { width: timeColon.width; height: 1; visible: timePicker.withSeconds }
                    Label { text: qsTr("sec"); width: 64; horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: window.ui.fontCaption; color: window.ui.textMuted; visible: timePicker.withSeconds }
                }
                Row {
                    spacing: 4
                    height: 200
                    Tumbler { id: hours; model: 100; visibleItemCount: 5; width: 64; height: 200
                              delegate: timeDigit; Accessible.name: qsTr("hours") + ": " + currentIndex }
                    Label { id: timeColon; text: ":"; font.pixelSize: window.ui.fontPx(24); anchors.verticalCenter: parent.verticalCenter }
                    Tumbler { id: minutes; model: 60; visibleItemCount: 5; width: 64; height: 200
                              delegate: timeDigit; Accessible.name: qsTr("min") + ": " + currentIndex }
                    Label { text: ":"; font.pixelSize: window.ui.fontPx(24); visible: timePicker.withSeconds
                            anchors.verticalCenter: parent.verticalCenter }
                    Tumbler { id: seconds; model: 60; visibleItemCount: 5; width: 64; height: 200
                              visible: timePicker.withSeconds; delegate: timeDigit; Accessible.name: qsTr("sec") + ": " + currentIndex }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                UiButton { text: qsTranslate("settings", "Cancel"); flat: true; onClicked: timePicker.close() }
                UiButton {
                    text: qsTranslate("settings", "OK")
                    highlighted: true
                    onClicked: {
                        control.text = timePicker.pad(hours.currentIndex) + ":" + timePicker.pad(minutes.currentIndex)
                                       + (timePicker.withSeconds ? ":" + timePicker.pad(seconds.currentIndex) : "")
                        timePicker.close()
                    }
                }
            }
        }
    }
    }
    Component {
        id: timeDigit
        Label {
            text: index < 10 ? "0" + index : index
            font.pixelSize: window.ui.fontHeadline
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: Tumbler.tumbler && Tumbler.tumbler.currentIndex === index ? window.ui.accent : window.ui.textMain
            opacity: 1.0 - Math.abs(Tumbler.displacement) / (Tumbler.tumbler ? Tumbler.tumbler.visibleItemCount / 2 : 3)
        }
    }
    cursorDelegate: CursorDelegate { }

    PlaceholderText {
        id: placeholder
        x: control.leftPadding
        y: control.topPadding
        width: control.width - (control.leftPadding + control.rightPadding)
        height: control.height - (control.topPadding + control.bottomPadding)
        text: control.shownPlaceholder
        font: control.font
        color: control.placeholderTextColor
        verticalAlignment: control.verticalAlignment
        elide: Text.ElideRight
        renderType: control.renderType
        visible: !control.length && !control.preeditText && (!control.activeFocus || control.horizontalAlignment !== Qt.AlignHCenter)
    }

    background: Item {
        implicitWidth: control.narrow ? 88 : 120
        implicitHeight: control.modern ? 48 - 2 * control.modernInset : 0

        // Classic: the Material underline
        Rectangle {
            visible: !control.modern
            y: control.height - height - control.bottomPadding + 8
            width: parent.width
            height: control.activeFocus || control.hovered ? 2 : 1
            color: control.activeFocus ? control.Material.accentColor
                                       : (control.hovered ? control.Material.primaryTextColor : control.Material.hintTextColor)
        }

        // Modern: a filled rounded field, the accent ring while it has the focus, a red one
        // while the value is not valid
        UiFrame {
            visible: control.modern
            anchors.fill: parent
            radius: 12
            fill: window.ui.surfaceHighest
            stroke: control.invalid ? window.ui.danger : window.ui.accent
            strokeWidth: control.activeFocus || control.invalid ? 2 : 0
            opacity: control.enabled ? 1 : 0.5
        }
    }
}
