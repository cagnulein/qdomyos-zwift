import QtQuick 2.12
import QtQuick.Controls 2.5

// Modern look, edit mode of the home page: the size and the chart of a tile at the bottom of the page, over the tiles.
// The chart options are the ones of the tile settings (TileChartRows); a tap stores and shows them at once
// (homeform::setTileCells, setTileAveragesShown, setGearsDrawing, setResistanceDrawing, setTileChart), there is no OK. The page is not dimmed and stays usable:
// the tile changes in sight, a tap on another tile brings its options here
Item {
    id: panel

    // The tile, null: closed
    property QtObject tile: null
    property string title: ""
    // What the tile settings say about the tile, where its name does not say it already
    property string description: ""
    // The page leaves room for the tile above the panel; what does not fit scrolls
    property real maxHeight: 0
    // The page is wider than high: the style and the minutes side by side
    property bool twoColumns: false
    // The tile can show a chart
    property bool hasChart: true
    // Goal: it has looks of its own in the place of the chart
    property bool isGoal: false
    readonly property int tileColumns: tile ? Math.max(1, tile.cellColumns) : 1
    readonly property real tileRows: !tile ? 1 : half ? 0.5 : Math.max(1, tile.cellRows)
    // The tile may be half a row high, and it is: the icon and the value. Its chart, AVG and MAX stay stored for the larger
    // sizes, their options are off
    property bool canBeHalf: false
    readonly property bool half: canBeHalf && tile !== null && tile.cellRows === 0.5
    // The tile has AVG and MAX to show or to hide
    readonly property bool hasAverages: tile !== null && tile.averages.maximum !== undefined
    // The page has room for two cells side by side: with one column a tile of two is shown in one
    property bool twoCells: true
    // Two cells across, one down: the Gears tile has two drawings. Not with a table without teeth (wheelCircumference::gearsDrive)
    readonly property bool hasDrawings: tile !== null && tile.identificator === "gears" && twoCells && tileColumns === 2 && tileRows === 1
                                        && tile.drive.rings !== undefined
    // The Resistance tile has three, also two cells high. Not when the limit of the machine is not known, and not under a chart
    readonly property bool hasLevels: tile !== null && tile.identificator === "resistance" && twoCells && tileColumns === 2
                                      && style === "off" && tile.level.limit !== undefined
    signal closeRequested()
    signal sizeChosen(int columns, real rows)

    // where a screen reader starts
    readonly property Item heading: titleText

    readonly property string sizeCaption: qsTr("Size")
    //: The picture on the Gears tile: "Cassette" (the sprockets from behind) or "Chain" (side view); on the Resistance tile: "Steps", "Arc" or "Bar"
    readonly property string drawingCaption: qsTr("Drawing")
    readonly property string styleCaption: qsTranslate("settings-tiles", "Chart style:")
    readonly property string minutesCaption: qsTranslate("settings-tiles", "Minutes shown (all chart tiles):")
    // as homeform::tileChartStyle
    readonly property string style: !tile || tile.chartMetric === "" ? "off" : tile.chartFull ? "full" : "curve"

    function store(newStyle, minutes) {
        if (tile && !half)
            rootItem.setTileChart(tile, newStyle, minutes)
    }

    visible: tile !== null
    height: Math.min(header.height + scroller.contentHeight, maxHeight)
    onTileChanged: scroller.contentY = 0
    // Android: a finger of TalkBack between the controls finds the panel, not the tile under it. No name: there is
    // nothing to read here, and iOS makes no element of it that would lie over the controls
    Accessible.role: Accessible.Pane

    // Down to the edge of the window, under the system bar too (the page ends above it), the lower round corners
    // past it. The shadow of the chart strip (footerItem in Home.qml). The layer stays on while the panel is
    // hidden: turned off, it deletes the shadow at once, and Close hides the panel within the delivery of a touch
    // (QTBUG-91272, see tileInfoTip in Home.qml)
    UiMenuBackground {
        anchors.fill: parent
        anchors.bottomMargin: -(radius + window.getBottomPadding())
        radius: 28
        shadowOffset: -1
        shadowOpacity: window.ui.dark ? 0.45 : 0.10
        layer.enabled: true
        Accessible.ignored: true
    }
    // The panel takes the presses on it, not the tiles under it
    MouseArea {
        anchors.fill: parent
        Accessible.ignored: true
    }

    Item {
        id: header
        width: parent.width
        height: Math.max(56, titleText.implicitHeight + 24)
        Text {
            id: titleText
            x: 16
            width: closeButton.x - x
            anchors.verticalCenter: parent.verticalCenter
            text: panel.title
            color: window.ui.textMain
            font.pixelSize: window.ui.fontTitle
            font.weight: Font.Medium
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
            Accessible.name: text
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
        }
        // 48 of touch around an icon of 24, which ends 16 from the edge
        Item {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 48
            height: 48
            Rectangle {
                anchors.centerIn: parent
                width: 40
                height: 40
                radius: 20
                color: window.ui.textMuted
                opacity: 0.10
                visible: closeArea.pressed
            }
            UiIcon {
                anchors.centerIn: parent
                name: "close"
                color: window.ui.textMuted
            }
            MouseArea {
                id: closeArea
                anchors.fill: parent
                onClicked: panel.closeRequested()
                Accessible.ignored: true
            }
            Accessible.role: Accessible.Button
            Accessible.name: qsTranslate("WorkoutsHistory", "Close")
            Accessible.focusable: !window.modalOpen
            Accessible.ignored: window.modalOpen
            Accessible.onPressAction: panel.closeRequested()
        }
    }

    Flickable {
        id: scroller
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        contentHeight: body.height + 16
        clip: true
        // a node of its own: TalkBack does not find the options scrolled out of it
        Accessible.role: Accessible.Pane
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.AutoFlickIfNeeded
        ScrollIndicator.vertical: ScrollIndicator {}

        Item {
            id: body
            x: 16
            width: panel.width - 32
            // To the bottom of the last chips: they are 8 above the end of their touch area
            height: goalLooks.visible ? Math.max(goalLooks.y + goalLooks.height, sizes.y + sizes.height)
                                    : !panel.hasChart ? sizes.y + sizes.height
                                    : Math.max(styles.y + styles.height, minutes.y + minutes.height - 8)

            Text {
                id: descriptionText
                visible: text !== ""
                width: parent.width
                text: panel.description
                color: window.ui.textMuted
                font.pixelSize: window.ui.fontCaption
                wrapMode: Text.WordWrap
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Accessible.focusable: !window.modalOpen
                Accessible.ignored: window.modalOpen
            }
            Column {
                id: sizes
                y: descriptionText.visible ? descriptionText.height + 12 : 0
                width: panel.twoColumns ? (parent.width - 24) / 2 : parent.width
                spacing: 4
                Text {
                    width: parent.width
                    text: panel.sizeCaption
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    Accessible.ignored: true
                }
                Row {
                    spacing: 8
                    Repeater {
                        id: sizeCards
                        model: panel.canBeHalf ? [[1, 0.5], [1, 1], [2, 1], [1, 2], [2, 2]] : [[1, 1], [2, 1], [1, 2], [2, 2]]
                        TileSizeCard {
                            width: (sizes.width - (sizeCards.count - 1) * 8) / sizeCards.count
                            columns: modelData[0]
                            rows: modelData[1]
                            caption: panel.sizeCaption
                            selected: panel.tileColumns === columns && panel.tileRows === rows
                            onChosen: panel.sizeChosen(columns, rows)
                        }
                    }
                }
                Text {
                    visible: panel.half && (panel.hasAverages || panel.hasChart)
                    width: parent.width
                    topPadding: 4
                    text: qsTr("This size shows only the value. For AVG, MAX or a chart choose a larger one.")
                    color: window.ui.textMain
                    font.pixelSize: window.ui.fontCaption
                    wrapMode: Text.WordWrap
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                }
                UiSwitchDelegate {
                    visible: panel.hasAverages
                    enabled: !panel.half
                    width: parent.width
                    text: qsTr("Show AVG and MAX")
                    font.pixelSize: window.ui.fontBody
                    // a long title goes on to the next line, as on the settings pages
                    pageWrap: true
                    leftPadding: 0
                    rightPadding: 0
                    checked: panel.tile !== null && panel.tile.averagesShown
                    onClicked: {
                        // a screen reader presses it also while it is off
                        if (enabled)
                            rootItem.setTileAveragesShown(panel.tile, checked)
                        // the tap has taken the place of the binding: the next tile has its own
                        checked = Qt.binding(function() { return panel.tile !== null && panel.tile.averagesShown })
                    }
                    Accessible.name: text
                    Accessible.checkable: true
                    Accessible.checked: checked
                    Accessible.focusable: !window.modalOpen
                    Accessible.ignored: window.modalOpen
                    Accessible.onPressAction: { toggle(); clicked() }
                }
                Text {
                    visible: panel.hasDrawings || panel.hasLevels
                    width: parent.width
                    topPadding: 12
                    text: panel.drawingCaption
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    wrapMode: Text.WordWrap
                    Accessible.ignored: true
                }
                Row {
                    visible: panel.hasDrawings
                    spacing: 8
                    Repeater {
                        model: [{ drawing: "cassette", text: qsTr("Cassette") }, { drawing: "chain", text: qsTr("Chain") }]
                        TileDrawingCard {
                            id: gearsCard
                            width: (sizes.width - 8) / 2
                            text: modelData.text
                            caption: panel.drawingCaption
                            selected: panel.tile !== null && panel.tile.drawing === modelData.drawing
                            onChosen: rootItem.setGearsDrawing(modelData.drawing)
                            sampleWidth: modelData.drawing === "chain" ? 140 : 110
                            sample: GearsDrive {
                                drive: ({ ring: 43, cog: 17, rings: [30, 43], cogs: [36, 32, 28, 24, 21, 19, 17, 15, 13, 11, 10], count: 15 })
                                drawing: modelData.drawing
                                numbers: false
                                scaleUp: 1.2
                                surface: gearsCard.solidFill
                            }
                        }
                    }
                }
                Row {
                    visible: panel.hasLevels
                    spacing: 8
                    Repeater {
                        model: [
                            //: The level on the Resistance tile as bars that grow to the right, like a staircase. Not the steps of a walk
                            { drawing: "steps", text: qsTr("Steps") },
                            //: The level on the Resistance tile as a dial, like a speedometer
                            { drawing: "arc", text: qsTr("Arc") },
                            //: The level on the Resistance tile as a straight horizontal scale
                            { drawing: "bar", text: qsTr("Bar") }
                        ]
                        TileDrawingCard {
                            id: levelCard
                            oneLine: true
                            width: (sizes.width - 16) / 3
                            text: modelData.text
                            caption: panel.drawingCaption
                            selected: panel.tile !== null && panel.tile.drawing === modelData.drawing
                            onChosen: rootItem.setResistanceDrawing(modelData.drawing)
                            sampleWidth: 90
                            sample: ResistanceLevel {
                                level: ({ now: 6, limit: 12, target: 8 })
                                drawing: modelData.drawing
                                numbers: false
                                surface: levelCard.solidFill
                            }
                        }
                    }
                }
            }
            Column {
                id: goalLooks
                // half a row shows only the value
                visible: panel.isGoal && !panel.half
                x: panel.twoColumns ? sizes.width + 24 : 0
                y: panel.twoColumns ? sizes.y : sizes.y + sizes.height + 16
                width: sizes.width
                spacing: 4
                readonly property string caption: qsTr("Look")
                property string look: ""
                function load() { look = rootItem.workoutGoal().look || "left" }
                Component.onCompleted: load()
                Connections {
                    target: rootItem
                    function onWorkoutGoalChanged() { goalLooks.load() }
                }
                Text {
                    width: parent.width
                    text: goalLooks.caption
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    wrapMode: Text.WordWrap
                    Accessible.ignored: true
                }
                Row {
                    spacing: 8
                    Repeater {
                        model: [
                            //: Look of the Goal tile: the large number is what is left of the distance or the time
                            ["left", qsTr("Left")],
                            //: Look of the Goal tile: the large number is the distance or the time done so far, not "finished"
                            ["done", qsTr("Done")],
                            //: Look of the Goal tile: a ring that fills up
                            ["ring", qsTr("Ring")]
                        ]
                        GoalLookCard {
                            width: (goalLooks.width - 16) / 3
                            look: modelData[0]
                            text: modelData[1]
                            caption: goalLooks.caption
                            selected: goalLooks.look === look
                            onChosen: rootItem.setWorkoutGoalLook(look)
                        }
                    }
                }
            }
            Column {
                id: styles
                visible: panel.hasChart
                enabled: !panel.half
                opacity: enabled ? 1 : 0.38
                x: panel.twoColumns ? sizes.width + 24 : 0
                y: panel.twoColumns ? sizes.y : sizes.y + sizes.height + 16
                width: sizes.width
                spacing: 4
                Text {
                    width: parent.width
                    text: panel.styleCaption
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    wrapMode: Text.WordWrap
                    Accessible.ignored: true
                }
                Row {
                    id: cards
                    spacing: 8
                    // all as high as the one with the longest name
                    readonly property real nameHeight: Math.max(offCard.nameHeight, curveCard.nameHeight, fullCard.nameHeight)
                    readonly property real cardWidth: (styles.width - 2 * spacing) / 3
                    // one size for the three names: with a large text the longest word was wider than its card
                    readonly property real nameSize: Math.max(10, Math.min(window.ui.fontLabelLarge,
                        nameMetrics.font.pixelSize * (cardWidth - 16) / nameMetrics.widestWord(offCard.text + " " + curveCard.text + " " + fullCard.text)))
                    FontMetrics {
                        id: nameMetrics
                        font.pixelSize: window.ui.fontLabelLarge
                        font.weight: Font.Medium
                        function widestWord(text) {
                            var widest = 1
                            var words = text.split(" ")
                            for (var i = 0; i < words.length; i++) {
                                // Chinese, Japanese and Korean lines break inside a word
                                if (words[i].charCodeAt(0) < 0x2E80)
                                    widest = Math.max(widest, advanceWidth(words[i]))
                            }
                            return widest
                        }
                    }
                    ChartStyleCard {
                        id: offCard
                        style: "off"
                        nameSize: cards.nameSize
                        width: cards.cardWidth
                        height: 68 + cards.nameHeight + 8
                        text: qsTranslate("settings-tiles", "Off")
                        caption: panel.styleCaption
                        selected: panel.style === style
                        onChosen: panel.store(style, panel.tile.chartMinutes)
                    }
                    ChartStyleCard {
                        id: curveCard
                        style: "curve"
                        nameSize: cards.nameSize
                        width: cards.cardWidth
                        height: offCard.height
                        text: qsTranslate("settings-tiles", "Value and curve")
                        caption: panel.styleCaption
                        selected: panel.style === style
                        onChosen: panel.store(style, panel.tile.chartMinutes)
                    }
                    ChartStyleCard {
                        id: fullCard
                        style: "full"
                        nameSize: cards.nameSize
                        width: cards.cardWidth
                        height: offCard.height
                        text: qsTranslate("settings-tiles", "Full tile chart")
                        caption: panel.styleCaption
                        selected: panel.style === style
                        onChosen: panel.store(style, panel.tile.chartMinutes)
                    }
                }
            }
            Column {
                id: minutes
                visible: panel.hasChart
                enabled: !panel.half
                opacity: enabled ? 1 : 0.38
                // The caption says that they are of all the charts
                y: panel.twoColumns ? sizes.y + sizes.height + 16 : styles.y + styles.height + 16
                width: sizes.width
                Text {
                    width: parent.width
                    text: panel.minutesCaption
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    wrapMode: Text.WordWrap
                    Accessible.ignored: true
                }
                UiChips {
                    width: parent.width + 8
                    base: window.ui.surfaceHigh
                    caption: panel.minutesCaption
                    values: [3, 5, 10, 20]
                    current: panel.tile ? panel.tile.chartMinutes : 0
                    onChosen: (value) => panel.store(panel.style, value)
                }
            }
        }
    }
}
