import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.3
import "GearTableRules.js" as GearTableRules

// Wahoo Options (gears.qml), modern look: the gear of the real bike as a drawing, and the virtual gears as a preset, the
// chainrings and the cassette with a chart of the ratios. The settings are the ones of the classic page; the table gear by
// gear, the wheel size and the protocol are under Advanced
ColumnLayout {
    id: cards

    // gears.qml: gearRows, gearProfiles, stringToGearRows(), setGearRows(), selectedCranksetSize, selectedCogSize
    property var page
    property var settings

    // The saved table: every change of the page is written there at once
    readonly property var rows: GearTableRules.active(settings.gear_configuration ? page.stringToGearRows(settings.gear_configuration)
                                                                                  : page.gearRows)
    // the table of a new installation first, then the presets of the page
    readonly property var presets: [page.standardGears].concat(Object.keys(page.gearProfiles).map(function (key) {
        return page.gearProfiles[key].gears
    }))
    readonly property var rings: GearTableRules.teeth(rows, "crankset")
    readonly property var cogs: GearTableRules.teeth(rows, "cog")
    readonly property bool areTeeth: GearTableRules.ringsValid(rings) && GearTableRules.cogsValid(cogs)
    readonly property bool described: GearTableRules.described(rows, presets)

    // Chosen while the other list is still missing (a table that is not made of teeth): kept until both are there
    property var newRings: []
    property var newCogs: []
    onRowsChanged: forget()

    spacing: 8

    // The same teeth again change nothing: a table made gear by gear is not replaced by accident
    function take(ringList, cogList) {
        if (areTeeth && ringList.join() === rings.join() && cogList.join() === cogs.join())
            return
        newRings = ringList
        newCogs = cogList
        if (ringList.length === 0 || cogList.length === 0)
            return
        page.setGearRows(GearTableRules.build(ringList, cogList, presets))
        forget()
        toast.show(qsTranslate("settings", "Setting saved!"))
    }
    function forget() {
        newRings = []
        newCogs = []
    }

    UiGroupBox {
        framed: true
        title: qsTr("Your bike")
        Accessible.focusable: true
        Layout.fillWidth: true

        ColumnLayout {
            width: parent.width
            spacing: 8

            Label {
                Accessible.focusable: true
                text: qsTr("The teeth your chain sits on. It stays there while you ride. Zwift Ride: chainring 42, Zwift Cog: cog 14.")
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                color: window.ui.textMuted
                font.pixelSize: window.fontHint
            }
            GearsDrive {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                Layout.topMargin: 8
                Layout.bottomMargin: 8
                drive: ({ ring: cards.page.selectedCranksetSize, cog: cards.page.selectedCogSize })
                drawing: "chain"
                scaleUp: 1.6
                chainWidth: 220
                numberFont: Qt.font({ pixelSize: window.ui.fontTitle, weight: Font.Medium })
            }
            GridLayout {
                id: bikeFields
                Layout.fillWidth: true
                // two fields of 136 side by side, one under another where the screen or the text leaves no room
                columns: width >= 2 * 136 * Math.max(1, window.textScale) + columnSpacing ? 2 : 1
                columnSpacing: 16
                rowSpacing: 8
                Repeater {
                    // as in the drawing: the cog on the left
                    model: 2
                    ColumnLayout {
                        id: bikeField
                        readonly property bool front: index === 1
                        readonly property string caption: front ? qsTranslate("gears", "Chainring Size") : qsTranslate("gears", "Cog Size")
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignBottom
                        spacing: 4
                        Label {
                            text: bikeField.caption
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            color: window.ui.textMain
                            font.pixelSize: window.ui.fontLabelLarge
                            // said with the field
                            Accessible.ignored: true
                        }
                        UiSpinBox {
                            Layout.fillWidth: true
                            Accessible.name: bikeField.caption + ": " + value
                            // TalkBack changes the value with increase()/decrease(), which do not emit
                            // valueModified, the signal that saves the field
                            Accessible.onIncreaseAction: {
                                increase()
                                valueModified()
                            }
                            Accessible.onDecreaseAction: {
                                decrease()
                                valueModified()
                            }
                            from: 1
                            to: 999
                            value: bikeField.front ? cards.page.selectedCranksetSize : cards.page.selectedCogSize
                            onValueModified: {
                                if (bikeField.front)
                                    cards.page.selectedCranksetSize = value
                                else
                                    cards.page.selectedCogSize = value
                                cards.page.gearSettingsChanged()
                            }
                        }
                    }
                }
            }
        }
    }

    UiGroupBox {
        framed: true
        title: qsTr("Virtual gears")
        Accessible.focusable: true
        Layout.fillWidth: true

        ColumnLayout {
            width: parent.width
            spacing: 8

            UiComboBox {
                id: presetCombo
                Layout.fillWidth: true
                Accessible.name: qsTranslate("gears", "Preset Gear Profiles") + ": " + displayText
                savedIndex: {
                    for (var i = 0; i < cards.presets.length; i++)
                        if (GearTableRules.same(cards.rows, cards.presets[i]))
                            return i
                    return -1
                }
                displayText: currentIndex < 0 ? qsTr("Custom") : model[currentIndex]
                model: [qsTr("Standard (%1)").arg("38, 10 - 44")].concat(Object.keys(cards.page.gearProfiles).map(function (key) {
                    return cards.page.gearProfiles[key].name
                }))
                onActivated: {
                    if (index < 0)
                        return
                    cards.page.setGearRows(GearTableRules.copy(cards.presets[index]))
                    cards.forget()
                }
            }
            GearTeethField {
                id: ringsField
                Layout.fillWidth: true
                caption: qsTr("Chainrings")
                teeth: cards.areTeeth ? cards.rings : cards.newRings
                needed: cards.newCogs.length > 0
                onChosen: cards.take(list, cassetteField.teeth)
            }
            GearTeethField {
                id: cassetteField
                Layout.fillWidth: true
                cassette: true
                caption: qsTr("Cassette")
                teeth: cards.areTeeth ? cards.cogs : cards.newCogs
                needed: cards.newRings.length > 0
                onChosen: cards.take(ringsField.teeth, list)
            }
            Label {
                visible: !cards.described
                Accessible.focusable: true
                text: qsTr("This table was not made of chainrings and a cassette. It stays as it is until you save new ones here.")
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                color: window.ui.textMuted
                font.pixelSize: window.fontHint
            }

            // One bar per gear, as high as its ratio; a tap chooses the gear named below
            Item {
                id: chart
                visible: count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                Layout.topMargin: 4
                property int chosen: 0
                readonly property int count: cards.rows.length
                readonly property var row: cards.rows[chosen] || null
                readonly property real most: cards.rows.reduce(function (most, row) { return Math.max(most, row.crankset / row.cog) }, 0.01)
                readonly property string summary: row === null ? ""
                    : qsTr("Gear %1 · %2 · ×%3").arg(row.gear).arg(row.crankset + "/" + row.cog).arg((row.crankset / row.cog).toFixed(2))
                // What VoiceOver says after a swipe up or down (QAccessibleQuickItem::currentValue() reads it)
                readonly property string value: summary
                function choose(index) {
                    chosen = Math.max(0, Math.min(count - 1, index))
                }
                // The gear in use when the page opened, saved for the next start
                Component.onCompleted: {
                    for (var i = 0; i < count; i++)
                        if (cards.rows[i].gear === Math.floor(cards.settings.gears_current_value_f))
                            chosen = i
                }
                onCountChanged: choose(chosen)

                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Gear ratios") + ": " + summary
                Accessible.focusable: true
                Accessible.onIncreaseAction: choose(chosen + 1)
                Accessible.onDecreaseAction: choose(chosen - 1)

                Repeater {
                    model: cards.rows
                    Rectangle {
                        readonly property real step: chart.width / Math.max(1, chart.count)
                        x: index * step + step * 0.08
                        width: step * 0.84
                        height: Math.max(4, chart.height * modelData.crankset / modelData.cog / chart.most)
                        anchors.bottom: parent.bottom
                        radius: Math.min(width / 2, 4)
                        color: index === chart.chosen ? window.ui.accent : window.ui.outline
                        Accessible.ignored: true
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: chart.choose(Math.floor(mouse.x / width * chart.count))
                    Accessible.ignored: true
                }
            }
            RowLayout {
                visible: chart.count > 0
                Layout.fillWidth: true
                spacing: 8
                Label {
                    text: qsTr("Easier")
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontBodySmall
                    Accessible.ignored: true
                }
                Label {
                    text: chart.summary
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    color: window.ui.accent
                    font.pixelSize: window.ui.fontLabelLarge
                    font.weight: Font.Medium
                    // said by the chart
                    Accessible.ignored: true
                }
                Label {
                    text: qsTr("Harder")
                    color: window.ui.textMuted
                    font.pixelSize: window.ui.fontBodySmall
                    Accessible.ignored: true
                }
            }
        }
    }
}
