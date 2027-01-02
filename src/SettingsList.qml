import QtQuick 2.7
import QtQml 2.15
import Qt.labs.folderlistmodel 2.15
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0
import QtQuick.Dialogs 1.0

ColumnLayout {
    id: settingsListPage
    signal loadSettings(url name)

    // Modern look: a page title, a hint and the saved settings as cards (like the profile
    // list); a tap selects a file, a second tap or Load loads it
    readonly property int modernMargin: Math.max(16, window.contentSideMargin)

    Connections {
        target: rootItem
        function onAndroidDocumentPicked(kind, localUrl) {
            if (kind === "settings") {
                loadSettings(localUrl)
            }
        }
    }

    Component.onCompleted: rootItem.folderPageOpened()

    Loader {
        id: fileDialogLoader
        active: false
        sourceComponent: Component {
            FileDialog {
                title: qsTr("Please choose a file")
                folder: shortcuts.home
                visible: true
                onAccepted: {
                    console.log("You chose: " + fileUrl)
                    loadSettings(fileUrl)
                    close()
                    // Destroy and recreate the dialog for next use
                    fileDialogLoader.active = false
                }
                onRejected: {
                    console.log("Canceled")
                    close()
                    // Destroy the dialog
                    fileDialogLoader.active = false
                }
            }
        }
    }

    ColumnLayout {
        visible: window.ui.modern
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 8

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: settingsListPage.modernMargin
            Layout.rightMargin: settingsListPage.modernMargin
            text: qsTr("Settings folder")
            color: window.ui.textMain
            font.pixelSize: window.ui.fontHeadline
            font.weight: Font.DemiBold
            topPadding: 12
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: settingsListPage.modernMargin
            Layout.rightMargin: settingsListPage.modernMargin
            text: qsTr("Tap a file to select it, then Load.")
            color: window.ui.textMuted
            font.pixelSize: window.ui.fontCaption
            wrapMode: Text.WordWrap
        }

        // the restore of a previous install: above the list, which moves down for that time
        UiProgress {
            id: modernRestoreProgress
            Layout.fillWidth: true
            Layout.leftMargin: settingsListPage.modernMargin
            Layout.rightMargin: settingsListPage.modernMargin
            Layout.topMargin: 4
            done: rootItem.folderRestoreDone
            total: rootItem.folderRestoreTotal
        }

        ListView {
            id: modernList
            Layout.fillWidth: true
            Layout.fillHeight: true
            // the gap above the list is in the progress while it shows (UiProgress)
            Layout.topMargin: modernRestoreProgress.visible ? -parent.spacing : 4
            // To the screen edge on the right: the cards keep the page margin (their width), and
            // the scroll indicator, placed by Qt at the right edge of the list, goes into it as on
            // the settings page, not over the cards
            Layout.leftMargin: settingsListPage.modernMargin
            clip: true
            spacing: 8
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator {}

            FolderListModel {
                id: modernFolderModel
                nameFilters: ["*.qzs"]
                // Always the settings folder: an empty one makes FolderListModel watch the
                // working directory instead
                folder: rootItem.localFileUrl(rootItem.getWritableAppDir() + 'settings')
                showDotAndDotDot: false
                showDirs: false
                sortReversed: true
            }
            model: window.ui.modern ? modernFolderModel : null

            function loadAt(i) {
                let fileUrl = modernFolderModel.get(i, 'fileUrl') || modernFolderModel.get(i, 'fileURL');
                if (fileUrl)
                    loadSettings(fileUrl);
            }

            // UiFrame, not Rectangle.border: a thin border breaks up on Android
            delegate: UiFrame {
                id: settingsCard
                readonly property bool selected: ListView.isCurrentItem
                width: ListView.view.width - settingsListPage.modernMargin
                // Material 3 list item: one line at least 56, the icon and the button 16 from the
                // edges, the text 16 after the icon; a bigger text grows it, 8 above and below
                height: Math.max(56, Math.max(40, settingsName.implicitHeight) + 16)
                radius: 16
                fill: selected ? window.ui.alpha(window.ui.accent, 0.14)
                               : (cardArea.pressed ? window.ui.surfaceHigh : window.ui.surface)
                strokeWidth: selected ? 1 : 0
                stroke: window.ui.alpha(window.ui.accent, 0.6)

                // a tap selects a file, a second tap loads it
                function activate() {
                    if (index === modernList.currentIndex)
                        modernList.loadAt(index)
                    else
                        modernList.currentIndex = index
                }

                MouseArea {
                    id: cardArea
                    anchors.fill: parent
                    onClicked: settingsCard.activate()
                    Accessible.role: Accessible.Button
                    // "Selected" is the color of the card: in the name the screen reader says it
                    // after the first press
                    Accessible.name: settingsName.text + (settingsCard.selected ? ", " + qsTr("Selected") : "")
                    Accessible.onPressAction: settingsCard.activate()
                }

                Rectangle {
                    id: settingsAvatar
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 40
                    radius: 20
                    color: window.ui.surfaceHighest
                    UiIcon {
                        anchors.centerIn: parent
                        width: 22
                        height: 22
                        name: "settings"
                        color: settingsCard.selected ? window.ui.accent : window.ui.textMuted
                    }
                }

                Label {
                    id: settingsName
                    // the card is read through its MouseArea: a touch of the screen reader goes to
                    // the deepest accessible item under the finger, and this label, drawn above it,
                    // would take it from the card (the focus went to the whole window)
                    Accessible.ignored: true
                    anchors.left: settingsAvatar.right
                    anchors.leftMargin: 16
                    anchors.right: loadButton.visible ? loadButton.left : parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: fileName.substring(0, fileName.length-4)
                    color: settingsCard.selected ? window.ui.accent : window.ui.textMain
                    font.pixelSize: window.ui.fontBody
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                UiButton {
                    id: loadButton
                    visible: settingsCard.selected
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Load")
                    highlighted: true
                    onClicked: modernList.loadAt(index)
                }
            }

            Label {
                parent: modernList
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: -settingsListPage.modernMargin / 2
                // only once the folder is read: the model fills in asynchronously; not while a
                // restore copies the files of a previous install into it
                visible: modernList.count === 0 && modernFolderModel.status === FolderListModel.Ready
                         && rootItem.folderRestoreTotal === 0
                text: qsTr("No saved settings")
                color: window.ui.textMuted
            }
        }
    }

    StaticAccordionElement {
        visible: !window.ui.modern
        title: qsTr("Settings folder")
        indicatRectColor: Material.color(Material.Grey)
        textColor: Material.color(Material.Grey)
        color: Material.backgroundColor
        accordionContent: ColumnLayout {
            ListView {
                id: list
                anchors.fill: parent
                FolderListModel {
                    id: folderModel
                    nameFilters: ["*.qzs"]
                    folder: rootItem.localFileUrl(rootItem.getWritableAppDir() + 'settings')
                    showDotAndDotDot: false
                    showDirs: true
                    sortReversed: true
                }
                // files of a previous install were copied back into the QZ folder; reload the
                // models next to it - the classic one and the one of the modern look
                Connections {
                    target: rootItem
                    function onFolderFilesRestored() {
                        var currentFolder = folderModel.folder
                        folderModel.folder = ""
                        folderModel.folder = currentFolder
                        currentFolder = modernFolderModel.folder
                        modernFolderModel.folder = ""
                        modernFolderModel.folder = currentFolder
                    }
                }
                model: window.ui.modern ? null : folderModel
                delegate: Component {
                    Rectangle {
                        id: fileRow
                        readonly property bool selected: ListView.isCurrentItem
                        property alias textColor: fileTextBox.color
                        // not parent.width: while the folder is set again (onFolderFilesRestored)
                        // the rows go and have no parent for a moment
                        width: ListView.view.width
                        height: window.textScale !== 1 ? Math.max(40, fileTextBox.implicitHeight) : 40
                        color: Material.backgroundColor
                        z: 1
                        Text {
                            id: fileTextBox
                            color: Material.color(Material.Grey)
                            font.pixelSize: window.textScale === 1 ? Qt.application.font.pixelSize * 1.6 : (Qt.application.font.pixelSize > 0 ? window.fontPx(window.appFontPx * 1.6) : window.plainFontPx)
                            // a folder keeps its whole name: only a file loses its ".qzs"
                            text: folderModel.isFolder(index) ? fileName : fileName.substring(0, fileName.length-4)
                            leftPadding: window.contentSideMargin
                        }
                        MouseArea {
                            anchors.fill: parent
                            z: 100
                            // a screen reader presses the row as a finger does: the first press
                            // chooses it, the second loads it
                            Accessible.role: Accessible.Button
                            Accessible.name: fileTextBox.text + (fileRow.selected ? ", " + qsTr("Selected") : "")
                            Accessible.onPressAction: activate()
                            onClicked: activate()
                            function activate() {
                                console.log('onclicked ' + index+ " count "+list.count);
                                if (index == list.currentIndex) {
                                    let fileUrl = folderModel.get(list.currentIndex, 'fileUrl') || folderModel.get(list.currentIndex, 'fileURL');
                                    if (fileUrl) {
                                        loadSettings(fileUrl);
                                    }
                                }
                                else {
                                    if (list.currentItem)
                                        list.currentItem.textColor = Material.color(Material.Grey)
                                    list.currentIndex = index
                                }
                            }
                        }
                    }
                }
                highlight: Rectangle {
                    color: Material.color(Material.Green)
                    z:3
                    radius: 5
                    opacity: 0.4
                    focus: true
                    /*Text {
                        anchors.centerIn: parent
                        text: 'Selected ' + folderModel.get(list.currentIndex, "fileName")
                        color: "white"
                    }*/
                }
                focus: true
                onCurrentItemChanged: {
                    let fileUrl = folderModel.get(list.currentIndex, 'fileUrl') || folderModel.get(list.currentIndex, 'fileURL');
                    if (fileUrl) {
                        // no current row for a moment while a restore renames files under the open page
                        if (list.currentItem)
                            list.currentItem.textColor = Material.color(Material.Yellow)
                        console.log(fileUrl + ' selected');
                    }
                }
            }
        }
    }
    spacing: 10

    // Classic look: under the folder list, which takes the height it needs (the modern one has
    // it above its list)
    UiProgress {
        shown: !window.ui.modern
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        done: rootItem.folderRestoreDone
        total: rootItem.folderRestoreTotal
    }

    RowLayout {
        Layout.fillWidth: window.ui.modern
        Layout.leftMargin: window.ui.modern ? settingsListPage.modernMargin : 0
        Layout.rightMargin: window.ui.modern ? settingsListPage.modernMargin : 0
        // 16 to the pill: UiButton has a 6 inset below it
        Layout.bottomMargin: window.ui.modern ? 10 : 0
        // a layout in a layout fills the height by default, and the fillHeight of the pills lifts its
        // maximum: the row would take the height of the page; the pills fill the height of the taller one
        Layout.fillHeight: false
        Layout.alignment: Qt.AlignCenter | Qt.AlignVCenter
        // Modern look: placed by the layout (the list above fills the height), so its bottom
        // margin takes effect - an anchor would override it
        anchors {
            bottom: window.ui.modern ? undefined : parent.bottom
        }
        // Classic look: the platform default spacing, as before (8 dp on Android and iOS, 5 px
        // elsewhere) - a written value would replace it everywhere
        Binding on spacing { when: window.ui.modern; value: 8; restoreMode: Binding.RestoreBindingOrValue }

        UiButton {
            id: searchButton
            height: window.ui.modern ? implicitHeight : 50
            Layout.fillWidth: window.ui.modern
            // one height for both pills when only one label wraps
            Layout.fillHeight: window.ui.modern
            // modern look: a long label wraps instead of eliding
            wrapsText: true
            text: qsTr("Other folders")
            onClicked: {
                console.log("folder is " + rootItem.getWritableAppDir() + 'settings')
                if (Qt.platform.os === "android") {
                    rootItem.openAndroidDocumentPicker("settings")
                } else {
                    fileDialogLoader.active = true
                }
            }
        }

        // files of a previous install are found only on request; with a saved grant on the
        // QZ folder the page restores them by itself
        UiButton {
            height: window.ui.modern ? implicitHeight : 50
            Layout.fillWidth: window.ui.modern
            // one height for both pills when only one label wraps
            Layout.fillHeight: window.ui.modern
            wrapsText: true
            visible: rootItem.qzFolderRestorable && !rootItem.qzFolderGrantSaved
            // greyed out while a restore runs: a second one is refused
            // (CustomQtActivity.openRestoreFolderPicker); hidden after it, with the grant
            enabled: rootItem.folderRestoreTotal === 0
            // Qt 5.15 does not report a disabled item to TalkBack (fixed in Qt 6 by
            // qtdeclarative 20fd2902a6): left in, it would be read as a button that works
            Accessible.ignored: !enabled
            text: qsTr("Restore files")
            onClicked: rootItem.offerFolderRestore()
        }
    }
}
