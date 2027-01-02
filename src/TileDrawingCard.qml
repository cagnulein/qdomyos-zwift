import QtQuick 2.12

// A drawing of a tile (Gears, Resistance) to choose in ChartTilePanel: a sample of it and its name
UiFrame {
    id: card

    // the drawing with an example in it, and its width; 44 high
    property Component sample: null
    property real sampleWidth: 110
    property bool selected: false
    property string text: ""
    // A narrow card, one of three: a long name gets smaller instead of a second line
    property bool oneLine: false
    // A screen reader says it before the text
    property string caption: ""
    signal chosen()

    height: 68 + (oneLine ? Math.ceil(window.ui.fontLabelLarge * 1.4) : nameText.implicitHeight) + 8
    radius: 12
    base: window.ui.surfaceHigh
    fill: selected ? window.ui.alpha(window.ui.accent, 0.14) : base
    stroke: Qt.tint(base, selected ? window.ui.alpha(window.ui.accent, 0.6) : window.ui.alpha(window.ui.textMuted, 0.75))
    strokeWidth: 1

    Loader {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 12
        width: Math.min(parent.width - 24, card.sampleWidth)
        height: 44
        sourceComponent: card.sample
    }
    Text {
        id: nameText
        x: 8
        y: 68
        width: parent.width - 16
        height: card.height - 68 - 8
        text: card.text
        color: card.selected ? window.ui.accent : window.ui.textMain
        font.pixelSize: window.ui.fontLabelLarge
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        fontSizeMode: card.oneLine ? Text.HorizontalFit : Text.FixedSize
        minimumPixelSize: 9
        wrapMode: card.oneLine ? Text.NoWrap : Text.WordWrap
        Accessible.ignored: true
    }
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: window.ui.textMain
        opacity: 0.10
        visible: cardArea.pressed
    }
    MouseArea {
        id: cardArea
        anchors.fill: parent
        onClicked: card.chosen()
        Accessible.ignored: true
    }
    Accessible.role: Accessible.RadioButton
    Accessible.name: (caption !== "" ? caption + ": " : "") + text
    Accessible.checkable: true
    Accessible.checked: selected
    Accessible.focusable: !window.modalOpen
    Accessible.ignored: window.modalOpen
    Accessible.onPressAction: chosen()
}
