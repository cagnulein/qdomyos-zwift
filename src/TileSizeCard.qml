import QtQuick 2.12

// A size of a tile to choose in ChartTilePanel: the cells it takes of a square of four, and its numbers (width by height;
// rows 0.5: half a cell)
UiFrame {
    id: card

    property int columns: 1
    property real rows: 1
    property bool selected: false
    // A screen reader says it before the size
    property string caption: ""
    signal chosen()

    height: 52 + sizeText.implicitHeight
    radius: 12
    base: window.ui.surfaceHigh
    fill: selected ? window.ui.alpha(window.ui.accent, 0.14) : base
    stroke: Qt.tint(base, selected ? window.ui.alpha(window.ui.accent, 0.6) : window.ui.alpha(window.ui.textMuted, 0.75))
    strokeWidth: 1

    // the cells: wider than high, as those of the page
    Repeater {
        model: 4
        Rectangle {
            readonly property int col: index % 2
            readonly property int row: Math.floor(index / 2)
            x: card.width / 2 - 21 + col * 22
            y: 10 + row * 16
            width: 20
            height: 14
            radius: 3
            color: window.ui.alpha(window.ui.textMuted, 0.25)
            Accessible.ignored: true
        }
    }
    Rectangle {
        x: card.width / 2 - 21
        y: 10
        width: card.columns * 22 - 2
        height: card.rows * 16 - 2
        radius: 3
        color: card.selected ? window.ui.accent : window.ui.textMuted
        Accessible.ignored: true
    }
    Text {
        id: sizeText
        anchors.horizontalCenter: parent.horizontalCenter
        y: 44
        text: card.columns + "×" + (card.rows === 0.5 ? "½" : card.rows)
        color: card.selected ? window.ui.accent : window.ui.textMain
        font.pixelSize: window.ui.fontLabelLarge
        font.weight: Font.Medium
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
    // in words: "2×1" is read as a multiplication or as two numbers
    Accessible.name: caption + ": " + qsTr("width %1, height %2").arg(columns).arg(rows)
    Accessible.checkable: true
    Accessible.checked: selected
    Accessible.focusable: !window.modalOpen
    Accessible.ignored: window.modalOpen
    Accessible.onPressAction: chosen()
}
