import QtQuick 2.12

// The Goal tile in the modern look, over its card: what is left of the goal of the workout or what is done, with a bar or a
// ring (homeform::workoutGoal). The larger the tile, the more of it. The icon and the name are those of the tile (Home.qml)
Item {
    id: goalItem

    property real zoom: 1
    // The edit mode has a round button in the top right corner of the card and two in the lower ones
    property bool badges: false
    // A card of the tiles to add: in the secondary colour, as the values of the other cards
    property bool sample: false
    // The tile takes two cells across, two cells down
    property bool wide: false
    property bool tall: false

    // What Home.qml asks a chart for: the room the name leaves on its right, the circles of - and + (this tile has none)
    readonly property real nameRoom: 0
    readonly property real circle: 32
    readonly property real circleY: 59

    property var goal: ({})
    readonly property bool loaded: goal.value !== undefined
    function load() { goal = rootItem.workoutGoal() }
    Component.onCompleted: load()
    onVisibleChanged: if (visible) load()
    Connections {
        target: rootItem
        function onWorkoutGoalChanged() { if (goalItem.visible) goalItem.load() }
    }

    readonly property bool reached: loaded && goal.reached
    readonly property real part: loaded ? goal.part : 0
    readonly property bool ringed: loaded && goal.look === "ring"
    readonly property color main: sample ? window.ui.textMuted : window.ui.textMain
    readonly property color done: sample ? window.ui.textMuted : reached ? window.ui.ok : window.ui.accent

    // all in units of a tile of 100 %
    readonly property real cardWidth: width / zoom
    readonly property real cardHeight: height / zoom
    // What the buttons of the edit mode take in the lower corners: they stop shrinking at 75 %
    readonly property real side: Math.max(14, badges ? 38 * Math.min(1, Math.max(zoom, 0.75)) / zoom : 0)
    readonly property bool narrow: tall && !wide
    readonly property bool small: !tall && !wide

    // The ring: the middle and the radius. On the largest tile of a narrow phone smaller: a long time needs the room
    readonly property real ringRadius: wide && tall ? Math.max(62, Math.min(78, (cardWidth - 229) / 2)) : narrow ? 60 : 32
    // on a small tile in the edit mode alone, between the buttons
    readonly property bool ringAlone: ringed && small && badges
    readonly property real ringX: narrow || ringAlone ? cardWidth / 2 : side + ringRadius + 4
    readonly property real ringY: narrow ? 104 : wide && tall ? 140 : 78

    // The value and its line: beside the ring, in the middle, or on the left of a wide tile
    readonly property real textX: ringed && !narrow ? ringX + ringRadius + (tall ? 16 : 12) : wide && !tall ? 14 : 10
    readonly property real textWidth: wide && !tall ? cardWidth * 0.54 - textX : cardWidth - textX - 10
    readonly property int textAlign: wide && !tall ? Text.AlignLeft : Text.AlignHCenter

    Text {
        id: valueText
        visible: !goalItem.ringAlone
        x: goalItem.textX * goalItem.zoom
        y: (goalItem.narrow ? (goalItem.ringed ? 168 : 60) : goalItem.tall ? (goalItem.ringed ? 50 : 48) : 32) * goalItem.zoom
        width: Math.max(1, goalItem.textWidth * goalItem.zoom)
        height: (goalItem.narrow ? (goalItem.ringed ? 55 : 70) : goalItem.tall ? (goalItem.ringed ? 98 : 100) : 50) * goalItem.zoom
        text: goalItem.loaded ? goalItem.goal.value : ""
        color: goalItem.main
        font.pixelSize: Math.max(1, (goalItem.narrow ? (goalItem.ringed ? 46 : 56) : goalItem.tall ? (goalItem.ringed ? 82 : 88)
                                                     : goalItem.ringed && !goalItem.wide ? 34 : 47) * goalItem.zoom)
        fontSizeMode: Text.Fit
        minimumPixelSize: 8
        font.bold: true
        horizontalAlignment: goalItem.textAlign
        verticalAlignment: Text.AlignVCenter
        Accessible.ignored: true
    }
    GoalLine {
        id: lineText
        visible: valueText.visible
        // over the buttons of the edit mode, which reach the line of a tile one cell high and the one under the ring
        readonly property real inset: goalItem.badges && (goalItem.narrow ? goalItem.ringed : !goalItem.tall && !goalItem.ringed)
                                      ? Math.max(0, goalItem.side - goalItem.textX) * goalItem.zoom : 0
        x: valueText.x + inset
        anchors.top: valueText.bottom
        width: Math.max(1, valueText.width - (goalItem.wide ? 1 : 2) * inset)
        zoom: goalItem.zoom
        size: goalItem.tall && goalItem.wide ? 20 : 14
        text: goalItem.loaded ? goalItem.goal.line : ""
        color: goalItem.reached && !goalItem.sample ? window.ui.ok : window.ui.textMuted
        font.weight: goalItem.reached ? Font.DemiBold : Font.Normal
        horizontalAlignment: goalItem.textAlign
    }

    // The larger tiles: the other number and the time to go
    GoalLine {
        id: moreText
        visible: (goalItem.wide || goalItem.tall) && !(goalItem.narrow && goalItem.ringed)
        x: goalItem.wide && !goalItem.tall ? goalItem.cardWidth * 0.55 * goalItem.zoom : valueText.x
        y: goalItem.wide && !goalItem.tall ? 47 * goalItem.zoom
                                           : lineText.y + lineText.height + (goalItem.narrow ? 14 : 4) * goalItem.zoom
        width: goalItem.wide && !goalItem.tall ? Math.max(1, (goalItem.cardWidth * 0.45 - 14) * goalItem.zoom) : valueText.width
        zoom: goalItem.zoom
        size: 16
        text: goalItem.loaded ? goalItem.goal.more : ""
        color: goalItem.main
        font.weight: Font.Medium
        horizontalAlignment: goalItem.wide && !goalItem.tall ? Text.AlignRight : goalItem.textAlign
    }
    GoalLine {
        visible: moreText.visible
        x: moreText.x
        anchors.top: moreText.bottom
        width: moreText.width
        zoom: goalItem.zoom
        size: 14
        text: goalItem.loaded ? goalItem.goal.eta : ""
        horizontalAlignment: moreText.horizontalAlignment
    }

    Rectangle {
        visible: goalItem.loaded && !goalItem.ringed
        x: goalItem.side * goalItem.zoom
        y: (goalItem.cardHeight - (goalItem.tall ? 22 : 13)) * goalItem.zoom
        width: Math.max(0, parent.width - 2 * x)
        height: (goalItem.tall ? 8 : 5) * goalItem.zoom
        radius: height / 2
        color: window.ui.surfaceHighest
        Accessible.ignored: true
        Rectangle {
            visible: goalItem.part > 0
            width: Math.max(parent.height, parent.width * Math.min(1, goalItem.part))
            height: parent.height
            radius: parent.radius
            color: goalItem.done
            Accessible.ignored: true
        }
    }

    GoalRing {
        id: ring
        visible: goalItem.ringed
        radius: goalItem.ringRadius * goalItem.zoom
        x: goalItem.ringX * goalItem.zoom - width / 2
        y: goalItem.ringY * goalItem.zoom - height / 2
        part: goalItem.part
        done: goalItem.done
        ink: goalItem.main
    }
}
