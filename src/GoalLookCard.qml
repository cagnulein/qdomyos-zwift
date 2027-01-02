import QtQuick 2.12

// A look of the Goal tile to choose in ChartTilePanel: a picture of it and its name. The picture is always the same one
UiFrame {
    id: card

    // as the setting tile_workout_goal_look: "left", "done" or "ring"
    property string look: "left"
    property bool selected: false
    property string text: ""
    // A screen reader says it before the text
    property string caption: ""
    signal chosen()

    height: 76 + nameText.implicitHeight
    radius: 12
    base: window.ui.surfaceHigh
    fill: selected ? window.ui.alpha(window.ui.accent, 0.14) : base
    stroke: Qt.tint(base, selected ? window.ui.alpha(window.ui.accent, 0.6) : window.ui.alpha(window.ui.textMuted, 0.75))
    strokeWidth: 1

    // a part of the picture: it does not grow with the text size
    Text {
        visible: card.look !== "ring"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 12
        height: 30
        verticalAlignment: Text.AlignVCenter
        text: card.look === "done" ? "13.6" : "6.4"
        color: window.ui.textMain
        font.pixelSize: 24 // style-check: ok a part of the picture
        font.bold: true
        Accessible.ignored: true
    }
    Rectangle {
        visible: card.look !== "ring"
        x: 18
        y: 50
        width: parent.width - 36
        height: 5
        radius: 2.5
        color: window.ui.surfaceHighest
        Accessible.ignored: true
        Rectangle {
            width: parent.width * 0.68
            height: parent.height
            radius: parent.radius
            color: window.ui.accent
            Accessible.ignored: true
        }
    }
    GoalRing {
        visible: card.look === "ring"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 12
        radius: 24
        part: 0.68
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
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 10
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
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
    Accessible.name: caption + ": " + text
    Accessible.checkable: true
    Accessible.checked: selected
    Accessible.focusable: !window.modalOpen
    Accessible.ignored: window.modalOpen
    Accessible.onPressAction: chosen()
}
