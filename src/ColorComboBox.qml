import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.15
import QtQuick.Layouts 1.15

// List of colours for a colour setting (the preset buttons, the theme). The setting keeps what it kept before: a
// colour name of Qt or a code like "#3366cc". A colour of the list is saved by its name, "Other color..." turns the
// text of the box into a field for a code. It is in place of a text field that opened a colour palette, except on
// Android, where one had to know the name or the code; on iOS the palette is the one of Qt Quick, whose map and
// sliders have no name for VoiceOver, and a double tap did not open it. The row saves `value`, as with ValueComboBox
ValueComboBox {
    id: control

    // The name of the row for the screen reader, without the value ("Preset Resistance 1, color:")
    property string name: ""

    // not a colour, only the item that opens the field
    readonly property string other: "other"
    model: [other, "white", "grey", "black", "gold", "orange", "darkorange", "orangered", "red", "hotpink",
            "mediumpurple", "dodgerblue", "turquoise", "limegreen"]
    labels: ({
        "other": qsTr("Other color…"),
        "white": qsTr("White"),
        "grey": qsTr("Grey"),
        "black": qsTr("Black"),
        "gold": qsTr("Gold"),
        "orange": qsTr("Orange"),
        "darkorange": qsTr("Dark orange"),
        "orangered": qsTr("Orange red"),
        "red": qsTr("Red"),
        "hotpink": qsTr("Pink"),
        "mediumpurple": qsTr("Purple"),
        "dodgerblue": qsTr("Blue"),
        "turquoise": qsTr("Turquoise"),
        "limegreen": qsTr("Lime green")
    })
    swatchOf: function(raw) { return raw === other ? "" : raw }
    fitWidestItem: true
    boxInset: boxSwatch.width + 8 - (modern ? 4 : 0)
    // UiComboBox gives the box half the window at most; the swatch takes its part of it, so a bit more here
    Layout.minimumWidth: modern || window.textScale !== 1 || ownCode ? wantedWidth : 0
    Layout.preferredWidth: inTypeScalePage || ownCode ? wantedWidth : -1
    // With a code the box holds a code too, not only "Other color...", which is short in some languages. In the modern
    // look the OK of the row is there only with a code: the box is then no wider than a code, and wider without OK
    readonly property real wantedWidth: Math.min(window.width * (modern && !ownCode ? 0.65 : 0.6),
                                                 modern && ownCode ? codeWidth : Math.max(implicitWidth, ownCode ? codeWidth : 0))
    readonly property real codeWidth: Math.ceil(codeField.x + codeField.leftPadding + codeMetrics.advanceWidth) + 2 + 48
    TextMetrics {
        id: codeMetrics
        font: codeField.font
        text: "#9C27B0"
    }

    // The box is a field for a code: "Other color..." was taken, or the saved value is not one of the list
    property bool typing: false
    readonly property bool ownCode: typing || (value !== other && model.indexOf(value) < 0)
    // the value before "Other color..." was taken: the field begins with it
    property string lastValue: ""
    readonly property bool valid: boxSwatch.valid

    displayText: ownCode ? labelFor(other) : labelFor(value)
    // a text that is not a colour is not saved: the OK of the row stays grey
    dirty: savedText !== undefined && value !== String(savedText) && valid
    Accessible.role: Accessible.ComboBox
    Accessible.name: name + " " + displayText
    // TalkBack: with no press action it touches the middle of the box, and there is the field for a code. On iOS
    // UiComboBox connects the press action itself
    Accessible.onPressAction: if (Qt.platform.os !== "ios" && control.enabled) control.popup.open()

    onValueChanged: {
        if (value === other)
            return
        lastValue = value
        if (codeField.displayText !== value)
            codeField.text = value
    }
    // The saved colour is shown again after OK: a name of the list typed by hand is an item of it now
    onSavedTextChanged: typing = false
    // The handler of ValueComboBox runs first: value is the item taken
    onActivated: {
        typing = value === other
        if (!typing)
            return
        value = lastValue
        // With VoiceOver the field is the next element, its double tap opens the native field. The focus given here
        // would open the keyboard of Qt, which says no typed characters
        if (OS_VERSION === "iOS" && rootItem.isVoiceOverRunning())
            return
        codeField.forceActiveFocus()
        codeField.selectAll()
    }

    // The keyboard goes away under the open list
    Connections {
        target: control.popup
        function onAboutToShow() { codeField.focus = false }
    }

    // the text of the box gives its place to the field
    Binding {
        target: control.contentItem
        property: "opacity"
        value: control.ownCode ? 0 : 1
    }

    ColorSwatch {
        id: boxSwatch
        width: 20
        x: control.modern ? 12 : 10
        y: control.topInset + (control.height - control.topInset - control.bottomInset - height) / 2
        value: control.value
    }

    // The code is being typed: as the focus of UiTextField, a ring in the modern look and a line in the classic one
    Rectangle {
        visible: codeField.activeFocus
        y: control.modern ? control.topInset : control.height - control.bottomInset - height
        width: control.width
        height: control.modern ? control.height - control.topInset - control.bottomInset : 2
        radius: control.modern ? 12 : 0
        color: control.modern ? "transparent" : border.color
        border.width: 2
        border.color: control.Material.accentColor
    }

    // Over the text of the box and as tall as the box; the arrow with the place around it (48) opens the list again
    SettingsTextField {
        id: codeField
        visible: control.ownCode
        // Qt 5.15 leaves the focus on a hidden item: the keyboard would stay and type into it
        onVisibleChanged: if (!visible) focus = false
        wideText: false
        x: control.contentItem.x + control.contentItem.leftPadding - leftPadding
        width: control.width - 48 - x
        height: control.height
        leftPadding: 4
        rightPadding: 0
        topPadding: 8
        bottomPadding: 8
        background: Item { }
        // only drawn: a screen reader would say the placeholderText after every code
        shownPlaceholder: "#3366cc"
        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        // A text field leaves these keys to the box, which would take the next colour of the list over the typed code
        Keys.onDownPressed: control.popup.open()
        Keys.onUpPressed: {}
        onDisplayTextChanged: {
            if (!visible || displayText === control.value)
                return
            control.typing = true
            control.value = displayText
        }
        Accessible.name: control.name + " " + qsTr("color code") + ": " + text
    }
}
