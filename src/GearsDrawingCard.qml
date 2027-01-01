import QtQuick 2.12

// A drawing of the tile Gears to choose in ChartTilePanel: a sample of it and its name
UiFrame {
    id: card

    // as homeform::gearsDrawing: "cassette", "chain"
    property string drawing: "cassette"
    property bool selected: false
    property string text: ""
    // A screen reader says it before the text
    property string caption: ""
    signal chosen()

    height: 68 + nameText.implicitHeight + 8
    radius: 12
    base: window.ui.surfaceHigh
    fill: selected ? window.ui.alpha(window.ui.accent, 0.14) : base
    stroke: Qt.tint(base, selected ? window.ui.alpha(window.ui.accent, 0.6) : window.ui.alpha(window.ui.textMuted, 0.75))
    strokeWidth: 1

    GearsDrive {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 12
        width: Math.min(parent.width - 24, card.drawing === "chain" ? 140 : 110)
        height: 44
        drive: ({ ring: 43, cog: 17, rings: [30, 43], cogs: [36, 32, 28, 24, 21, 19, 17, 15, 13, 11, 10], count: 15 })
        drawing: card.drawing
        numbers: false
        scaleUp: 1.2
        surface: card.solidFill
    }
    Text {
        id: nameText
        x: 8
        y: 68
        width: parent.width - 16
        text: card.text
        color: card.selected ? window.ui.accent : window.ui.textMain
        font.pixelSize: window.ui.fontLabelLarge
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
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
    Accessible.focusable: true
    Accessible.onPressAction: chosen()
}
