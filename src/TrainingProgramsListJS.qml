import QtQuick 2.7
import QtQml 2.15
import Qt.labs.folderlistmodel 2.15
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0
import QtQuick.Dialogs 1.0
import Qt.labs.settings 1.0
import Qt.labs.platform 1.1
import QtWebView 1.1

ColumnLayout {
    id: programsPage
    signal trainprogram_open_clicked(url name)
    signal trainprogram_open_other_folder(url name)
    signal trainprogram_preview(url name)
    signal trainprogram_autostart_requested()

    property url pendingWorkoutUrl: ""
    property url initialWorkoutUrl: ""

    Settings {
        id: settings
        property real ftp: 200.0
    }

    property var selectedFileUrl: ""
    property bool isSearching: false

    // Modern look: a filled search field, the workouts as cards, pill buttons and the
    // preview page in the app theme; the classic look keeps its list and buttons
    readonly property int modernMargin: Math.max(16, window.contentSideMargin)

    Connections {
        target: rootItem
        function onAndroidDocumentPicked(kind, localUrl) {
            if (kind === "training") {
                trainprogram_open_clicked(localUrl)
            }
        }
    }

    // Called by main.qml on the Android back button: leave the workout preview first
    function handleBack() {
        if (stackView.depth > 1) {
            stackView.pop()
            return true
        }
        return false
    }

    function openWorkoutPreview(fileUrl) {
        if (!fileUrl || fileUrl.toString() === "") {
            return
        }
        pendingWorkoutUrl = fileUrl
        trainprogram_preview(fileUrl)
        stackView.push(detailView)
    }

    Component.onCompleted: {
        Qt.callLater(function() {
            openWorkoutPreview(initialWorkoutUrl)
        })
        rootItem.folderPageOpened()
    }

    // Model for search results
    ListModel {
        id: searchResultsModel
    }

    // Function to perform C++-based recursive search
    function searchRecursively(folderUrl, filter) {
        searchResultsModel.clear()

        if (!filter || filter.trim() === "") {
            isSearching = false
            return
        }

        isSearching = true

        // Call C++ FileSearcher for fast recursive search
        var results = fileSearcher.searchRecursively(folderUrl, filter, ["*.xml", "*.zwo", "*.mrc", "*.erg", "*.json", "*.xsr", "*.fit", "*.FIT"])

        // Populate search results model
        for (var i = 0; i < results.length; i++) {
            searchResultsModel.append(results[i])
        }
    }

    Loader {
        id: fileDialogLoader
        active: false
        sourceComponent: Component {
            FileDialog {
                id: fileDialog
                title: qsTr("Please choose a file")
                folder: shortcuts.home
                nameFilters: [qsTr("Training programs") + " (*.xml *.zwo *.mrc *.erg *.json *.xsr *.fit *.FIT)", qsTr("All files (*)")]
                // Not "visible: true": this is the FileDialog of Qt.labs.platform (the later import), which then
                // opens before the title and the filters above are set: Windows would show every file
                Component.onCompleted: open()
                onAccepted: {
                    var chosenFile = fileDialog.fileUrl || fileDialog.file || (fileDialog.fileUrls && fileDialog.fileUrls.length > 0 ? fileDialog.fileUrls[0] : "")
                    console.log("You chose: " + chosenFile)
                    selectedFileUrl = chosenFile
                    if(OS_VERSION === "Android") {
                        trainprogram_open_other_folder(chosenFile)
                    } else {
                        trainprogram_open_clicked(chosenFile)
                    }
                    close()
                    fileDialogLoader.active = false
                }
                onRejected: {
                    console.log("Canceled")
                    close()
                    fileDialogLoader.active = false
                }
            }
        }
    }

    UiMessageDialog {
        id: deleteDialog
        property url fileUrl: ""
        text: qsTr("Delete workout?")
        informativeText: qsTr("This cannot be undone.")
        // modern look: Cancel / Delete in red, as the other questions that cannot be undone;
        // the native dialog of the classic look keeps its Yes / No
        buttons: modern ? (MessageDialog.Yes | MessageDialog.Cancel) : (MessageDialog.Yes | MessageDialog.No)
        yesText: qsTr("Delete")
        destructive: true
        onYesClicked: {
            if (rootItem.deleteTrainingProgramFile(fileUrl)) {
                pendingWorkoutUrl = ""
                isSearching = false
                stackView.clear()
                stackView.push(masterView)
            }
            visible = false
        }
        onNoClicked: visible = false
    }

    StackView {
        id: stackView
        Layout.fillWidth: true
        Layout.fillHeight: true
        initialItem: masterView

        // MASTER VIEW - Lista Workout
        Component {
            id: masterView

            ColumnLayout {
                spacing: window.ui.modern ? 8 : 5

                // files of a previous install were copied back into the QZ folder
                Connections {
                    target: rootItem
                    function onFolderFilesRestored() {
                        var currentFolder = folderModel.folder
                        folderModel.folder = ""
                        folderModel.folder = currentFolder
                    }
                }

                Row {
                    id: filterRow
                    Layout.fillWidth: true
                    Layout.topMargin: window.ui.modern ? 8 : 0
                    spacing: window.ui.modern ? 8 : 5
                    leftPadding: window.ui.modern ? programsPage.modernMargin : 0
                    rightPadding: window.ui.modern ? programsPage.modernMargin : 0

                    Text {
                        // a plain Text does not inherit the window font: the text size while it is not 100 %
                        Binding on font.pixelSize { when: window.scaledFontPx > 0; value: window.plainFontPx; restoreMode: Binding.RestoreBindingOrValue }
                        visible: !window.ui.modern
                        text: qsTr("Filter")
                        color: "white"
                        verticalAlignment: Text.AlignVCenter
                    }

                    UiTextField {
                        id: filterField
                        // Qt puts placeholderText into the description, not the name: without a name the
                        // screen reader read only what was typed (VoiceOver: an empty label)
                        Accessible.name: qsTr("Filter") + ": " + text
                        Accessible.ignored: window.modalOpen
                        Layout.fillWidth: true
                        // Row has no fill: the modern field takes what the up button leaves. In a Row
                        // fillWidth does nothing: the classic field kept its 120 of Material and
                        // showed less of the hint as the text grew. It grows with the text, but
                        // leaves room for the back button on a narrow screen
                        width: window.ui.modern ? filterRow.width - filterRow.leftPadding - filterRow.rightPadding
                                         - (upButton.visible ? upButton.width + filterRow.spacing : 0)
                               : window.textScale !== 1
                               ? Math.max(implicitWidth, Math.min(window.fontPx(implicitWidth),
                                     parent.width - x - (upButton.visible ? upButton.width + parent.spacing : 0)))
                               : implicitWidth
                        leftPadding: window.ui.modern ? 44 : padding
                        placeholderText: qsTr("Search (recursive)...")

                        UiIcon {
                            visible: window.ui.modern
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22
                            height: 22
                            name: "search"
                            color: window.ui.textMuted
                        }

                        function updateFilter() {
                            var text = filterField.displayText.trim()

                            if (text === "") {
                                // No filter - use normal folder browsing
                                isSearching = false
                            } else {
                                // Trigger recursive C++ search
                                var baseFolder = rootItem.getWritableAppDir() + 'training'
                                searchRecursively(baseFolder, text)
                            }
                        }

                        // The text the search below was last started for
                        property string searchedText: ""
                        // displayText, not text: also the word still being composed (underlined).
                        // Its signal comes for every input method event, also with the text
                        // unchanged: the same text is not searched again
                        onDisplayTextChanged: {
                            if (displayText === searchedText)
                                return
                            searchedText = displayText
                            searchTimer.restart()
                        }

                        Timer {
                            id: searchTimer
                            interval: 300
                            repeat: false
                            onTriggered: filterField.updateFilter()
                        }
                    }

                    UiButton {
                        id: upButton
                        text: window.ui.modern ? "" : "←"
                        width: window.ui.modern ? 48 : implicitWidth
                        leftPadding: window.ui.modern ? 0 : horizontalPadding
                        rightPadding: window.ui.modern ? 0 : horizontalPadding
                        visible: !isSearching
                        onClicked: folderModel.folder = folderModel.parentFolder
                        // an icon or an arrow, the screen reader needs a name
                        Accessible.name: qsTr("Parent folder")
                        Accessible.ignored: window.modalOpen
                        UiIcon {
                            visible: window.ui.modern
                            anchors.centerIn: parent
                            width: 22
                            height: 22
                            // As the parent folder button of the GPX list: arrow_back is the Back of
                            // the page header right above it
                            name: "drive_folder_upload"
                            color: window.ui.textMain
                        }
                    }
                }

                // the restore of a previous install: above the list, which moves down for that time
                UiProgress {
                    id: restoreProgress
                    Layout.fillWidth: true
                    Layout.leftMargin: window.ui.modern ? programsPage.modernMargin : 16
                    Layout.rightMargin: window.ui.modern ? programsPage.modernMargin : 16
                    topPadding: window.ui.modern ? 0 : 8
                    done: rootItem.folderRestoreDone
                    total: rootItem.folderRestoreTotal
                }

                // The list in a box of the full page width: in the modern look the cards keep the page
                // margin and the scroll bar goes into it, at the screen edge as on the settings page,
                // not over the right edge of the cards
                Item {
                    id: listBox
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // the gap above the list is in the progress while it shows (UiProgress)
                    Layout.topMargin: restoreProgress.visible ? -parent.spacing : 0

                    ListView {
                        anchors.fill: parent
                        anchors.leftMargin: window.ui.modern ? programsPage.modernMargin : 0
                        anchors.rightMargin: window.ui.modern ? programsPage.modernMargin : 0
                        spacing: window.ui.modern ? 8 : 0
                        // both looks: a row half out of the list was drawn over the filter and took its touches
                        clip: true
                        // Modern look: a thin bar while the list moves, as in the other lists of the modern look (the
                        // Material bar that can be dragged is 13 dp with a 16 dp track), at the screen edge. A bar
                        // with another parent is not placed by Qt (QQuickScrollBarAttachedPrivate::layoutVertical),
                        // so x, y and height are set here; in the classic look they are what Qt sets
                        ScrollBar.vertical: ScrollBar {
                            interactive: !window.ui.modern
                            parent: window.ui.modern ? listBox : list
                            x: mirrored ? 0 : (window.ui.modern ? listBox.width - width : list.width - width)
                            y: window.ui.modern ? list.y : 0
                            height: list.height
                        }
                        id: list

                        FolderListModel {
                            id: folderModel
                            nameFilters: ["*.xml", "*.zwo", "*.mrc", "*.erg", "*.json", "*.xsr", "*.fit", "*.FIT"]
                            folder: rootItem.localFileUrl(rootItem.getWritableAppDir() + 'training')
                            showDotAndDotDot: false
                            showDirs: true
                            sortField: "Name"
                            showDirsFirst: true
                        }

                        model: isSearching ? searchResultsModel : folderModel

                        delegate: ItemDelegate {
                            id: workoutDelegate
                            width: ListView.view.width
                            // a bigger text: the row grows with the name and the path of a search result
                            height: window.ui.modern ? Math.max(itemRelativePath !== "" ? 72 : 56, implicitContentHeight + topPadding + bottomPadding) : (window.textScale !== 1 ? Math.max(50, implicitContentHeight + topPadding + bottomPadding) : 50)

                            // Determine item properties based on which model is active
                            property bool isItemFolder: isSearching ? model.isFolder : folderModel.isFolder(index)
                            // || "": while the folder is set again (onFolderFilesRestored) the model
                            // is empty for a moment and get() gives undefined to the rows still shown
                            property string itemFileName: isSearching ? model.fileName : (folderModel.get(index, "fileName") || "")
                            property string itemFileUrl: isSearching ? model.filePath : (folderModel.get(index, 'fileUrl') || folderModel.get(index, 'fileURL') || "")
                            property string itemRelativePath: isSearching ? model.relativePath : ""

                            // The row is read under its name, with the folder of a search result: the text
                            // of the delegate is not set (contentItem shows the name), and in Qt 5.15 a plain
                            // Text has no accessible name of its own. A connected press action makes the row
                            // clickable for the screen reader, and Qt 5.15 then only emits it, so it opens
                            // the row as a tap does
                            Accessible.name: itemRelativePath !== "" ? fileName.text + ", " + itemRelativePath : fileName.text
                            Accessible.onPressAction: workoutDelegate.clicked()
                            Accessible.ignored: window.modalOpen

                            background: Rectangle {
                                radius: window.ui.modern ? 16 : 0
                                color: window.ui.modern ? (workoutDelegate.pressed ? window.ui.surfaceHigh : window.ui.surface)
                                             : (ListView.isCurrentItem ? Material.color(Material.Green, Material.Shade800) : Material.backgroundColor)
                            }

                            // Modern look (Material 3 list item: one line at least 56, a search result with its
                            // folder two lines at least 72, a bigger text grows it): the icon 16 from the card edge and 16 from the text, as on the
                            // GPX, settings file and profile cards; the classic row as before
                            leftPadding: window.ui.modern ? 16 : horizontalPadding

                            contentItem: RowLayout {
                                spacing: window.ui.modern ? 16 : 10

                                // hidden, not zero-wide, in the modern look: a visible empty item still
                                // takes the spacing of the row
                                Item {
                                    visible: !window.ui.modern
                                    width: 10
                                    height: 1
                                }

                                Text {
                                    id: fileIcon
                                    visible: !window.ui.modern
                                    text: isItemFolder ? "📁" : "📄"
                                    font.pixelSize: window.fontPx(24)
                                }

                                Rectangle {
                                    visible: window.ui.modern
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40
                                    radius: 20
                                    color: window.ui.surfaceHighest
                                    UiIcon {
                                        anchors.centerIn: parent
                                        width: 22
                                        height: 22
                                        name: isItemFolder ? "folder" : "list_alt"
                                        color: window.ui.textMuted
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        id: fileName
                                        // the row is read through the delegate; a touch of the screen
                                        // reader goes to the deepest accessible item under the finger,
                                        // and the texts would take it from the row
                                        Accessible.ignored: true
                                        Layout.fillWidth: true
                                        text: !isItemFolder ?
                                              itemFileName.substring(0, itemFileName.lastIndexOf(".")) :
                                              itemFileName
                                        color: window.ui.modern ? window.ui.textMain
                                             : isItemFolder ? Material.color(Material.Orange)
                                             : "white"
                                        font.pixelSize: window.ui.fontBody
                                        font.weight: window.ui.modern ? Font.DemiBold : Font.Normal
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Accessible.ignored: true
                                        Layout.fillWidth: true
                                        text: itemRelativePath
                                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Grey)
                                        font.pixelSize: window.ui.modern ? window.ui.fontCaption : window.fontPx(12)
                                        elide: Text.ElideMiddle
                                        visible: isSearching && itemRelativePath !== ""
                                    }
                                }

                                Text {
                                    text: "›"
                                    font.pixelSize: window.fontPx(24)
                                    color: Material.color(Material.Grey)
                                    visible: !window.ui.modern && !ListView.isCurrentItem
                                }

                                UiIcon {
                                    visible: window.ui.modern
                                    Layout.preferredWidth: 22
                                    Layout.preferredHeight: 22
                                    name: "chevron_right"
                                    color: window.ui.textMuted
                                }
                            }

                            onClicked: {
                                list.currentIndex = index

                                if (isItemFolder) {
                                    // Navigate to folder (only in browse mode)
                                    if (!isSearching) {
                                        folderModel.folder = itemFileUrl
                                    }
                                } else if (itemFileUrl) {
                                    // Load preview and show detail view
                                    openWorkoutPreview(itemFileUrl)
                                }
                            }
                        }

                        focus: true

                        Label {
                            parent: list
                            anchors.centerIn: parent
                            // only once the folder is read: the model fills in asynchronously; not while
                            // a restore copies the files of a previous install into it
                            visible: window.ui.modern && list.count === 0
                                     && (isSearching || folderModel.status === FolderListModel.Ready)
                                     && rootItem.folderRestoreTotal === 0
                            Accessible.ignored: window.modalOpen
                            text: isSearching ? qsTr("No workouts found") : qsTr("No workouts here")
                            color: window.ui.textMuted
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: window.ui.modern ? programsPage.modernMargin : 0
                    Layout.rightMargin: window.ui.modern ? programsPage.modernMargin : 0
                    // 16 to the pill: UiButton has a 6 inset below it
                    Layout.bottomMargin: window.ui.modern ? 10 : 0
                    // Classic look: the platform default spacing, as before (8 dp on Android and
                    // iOS, 5 px elsewhere) - a written value would replace it everywhere
                    Binding on spacing { when: window.ui.modern; value: 8; restoreMode: Binding.RestoreBindingOrValue }
                    // a layout in a layout fills the height by default, and the fillHeight of the pills
                    // lifts its maximum: the row would take the height of the page
                    Layout.fillHeight: false

                    UiButton {
                        Layout.fillWidth: true
                        height: 50
                        // modern look: one height for both pills, a long label wraps instead of eliding
                        Layout.fillHeight: window.ui.modern
                        wrapsText: true
                        Accessible.ignored: window.modalOpen
                        text: qsTr("Other folders")
                        onClicked: {
                            if (Qt.platform.os === "android") {
                                rootItem.openAndroidDocumentPicker("training")
                            } else {
                                fileDialogLoader.active = true
                            }
                        }
                    }

                    // files of a previous install that no bundled file points to are found
                    // only on request; with a saved grant on the QZ folder the page restores
                    // them by itself
                    UiButton {
                        Layout.fillWidth: true
                        height: 50
                        // modern look: one height for both pills, a long label wraps instead of eliding
                        Layout.fillHeight: window.ui.modern
                        wrapsText: true
                        visible: rootItem.qzFolderRestorable && !rootItem.qzFolderGrantSaved
                        // greyed out while a restore runs: a second one is refused
                        // (CustomQtActivity.openRestoreFolderPicker); hidden after it, with the grant
                        enabled: rootItem.folderRestoreTotal === 0
                        // Qt 5.15 does not report a disabled item to TalkBack (fixed in Qt 6 by
                        // qtdeclarative 20fd2902a6): left in, it would be read as a button that works
                        Accessible.ignored: !enabled || window.modalOpen
                        text: qsTr("Restore files")
                        onClicked: rootItem.offerFolderRestore()
                    }
                }
            }
        }

        // DETAIL VIEW - Anteprima Workout
        Component {
            id: detailView

            ColumnLayout {
                id: detailColumn
                spacing: 10
                // Landscape: the description with the tags on the left, the chart over the whole
                // height on the right, as the GPX page; upright one under another
                readonly property bool sideBySide: width > height

                // Header con pulsanti
                // The buttons row: here over the page upright, over the chart in the right column side by
                // side, where the description takes the left column from the top of the page (the buttons
                // are right-aligned, the left of their row was empty). One component in two places, not
                // explicit grid cells that change on turning: with those (row, column and span set by
                // sideBySide) Qt 5.15 on Android left the native chart view over the whole width under the
                // buttons, covering the text, while Qt 6 laid the same grid out right
                Component {
                    id: detailButtons

                    RowLayout {
                        spacing: window.ui.modern ? 8 : 10

                        UiButton {
                            Accessible.ignored: window.modalOpen
                            text: qsTr("← Back")
                            // Modern look: the toolbar arrow goes back to the list (main.qml)
                            visible: !window.ui.modern
                            onClicked: stackView.pop()
                        }

                        Item { Layout.fillWidth: true }

                        // Start Workout stays on the right, but is declared first: TalkBack and VoiceOver
                        // follow the order of the children (QAccessibleQuickItem::childItems), so the main
                        // action comes before Delete, as on TrainingProgramsList.qml. Laid out from the
                        // right, as the buttons of UiMessageDialog
                        RowLayout {
                            spacing: parent.spacing
                            layoutDirection: Qt.RightToLeft

                            UiButton {
                                Accessible.ignored: window.modalOpen
                                text: qsTr("Start Workout")
                                highlighted: true
                                Material.background: Material.Green
                                onClicked: {
                                    trainprogram_open_clicked(pendingWorkoutUrl)
                                    trainprogram_autostart_requested()
                                    stackView.pop()
                                }
                            }

                            UiButton {
                                Accessible.ignored: window.modalOpen
                                text: qsTr("Delete")
                                visible: pendingWorkoutUrl.toString() !== ""
                                danger: true
                                Material.background: Material.Red
                                onClicked: {
                                    deleteDialog.fileUrl = pendingWorkoutUrl
                                    deleteDialog.visible = true
                                }
                            }
                        }
                    }
                }

                Loader {
                    id: detailHeader
                    active: !detailBody.split
                    visible: active
                    Layout.fillWidth: true
                    Layout.margins: 5
                    Layout.leftMargin: window.ui.modern ? programsPage.modernMargin - 8 : 5
                    Layout.rightMargin: window.ui.modern ? programsPage.modernMargin : 5
                    sourceComponent: detailButtons
                }

                GridLayout {
                    id: detailBody
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // side by side only with a text to show: without it the chart takes the page under the
                    // buttons, as upright (the classic look keeps its empty lines above it, as on master)
                    readonly property bool split: detailColumn.sideBySide
                        && (rootItem.previewWorkoutDescription !== "" || rootItem.previewWorkoutTags !== "")
                    // the cells are placed in order, the text first: an explicit Layout.column 1 was
                    // warned about for a moment on turning upright, the columns already 1
                    columns: split ? 2 : 1
                    columnSpacing: 6
                    rowSpacing: detailColumn.spacing

                    ColumnLayout {
                        id: textColumn
                        Layout.fillWidth: true
                        Layout.fillHeight: detailBody.split
                        // the two columns share the width equally
                        Layout.preferredWidth: 1
                        spacing: detailColumn.spacing
                        // from the data, not from the children: their visibility follows this one
                        visible: !window.ui.modern || rootItem.previewWorkoutDescription !== ""
                            || rootItem.previewWorkoutTags !== ""

                        // Descrizione workout
                        // Upright: folded to at most 8 lines, and to no more than 30 % of the page below the
                        // buttons, with "Show more" under its right end: the chart below is a native view
                        // that takes only the height left, and a long description (the bundled programs cite
                        // their sources) left it little. Unfolded, the text scrolls in at most half of the
                        // page below the buttons. Either way it keeps to textRoom: on a low page the button
                        // and the tags stay on the page and the chart keeps 80. Side by side: the whole text,
                        // no fold, scrolled in its column above the tags
                        ColumnLayout {
                            id: descriptionBlock
                            property bool expanded: false
                            // side by side: the whole page height (the buttons are over the chart) less the
                            // own margins (20), the tags and the spacing before the filler under them.
                            // Not from textColumn.height: the column grows to its content, and the text
                            // pushed the tags and the chart past the bottom of the page
                            readonly property real sideRoom: Math.max(descriptionMetrics.lineSpacing,
                                detailColumn.height - 20
                                - (tagsText.visible ? tagsText.height + textColumn.spacing : 0) - textColumn.spacing)
                            readonly property real pageBelowButtons: Math.max(0, detailColumn.height - detailHeader.height)
                            // the page below the buttons less all but the text: the margins of the buttons row (10),
                            // the spacing of the page, the own margins (20), the button (48), the tags, the chart
                            readonly property real textRoom: Math.max(descriptionMetrics.lineSpacing,
                                pageBelowButtons - 10 - 3 * detailColumn.spacing - 20 - 48
                                - (tagsText.visible ? tagsText.height : 0) - 80)
                            readonly property int foldedLines: Math.max(1, Math.min(8,
                                Math.floor(Math.min(pageBelowButtons * 0.3, textRoom) / Math.max(1, descriptionMetrics.lineSpacing))))
                            // the height of the whole lines that fit in h: the line pitch as the text
                            // lays it out (lineSpacing is a little off, and over ten lines the top of
                            // the next one showed under the last)
                            function wholeLines(h) {
                                var line = descriptionText.lineCount > 0
                                    ? descriptionText.contentHeight / descriptionText.lineCount
                                    : descriptionMetrics.lineSpacing
                                line = Math.max(1, line)
                                return Math.max(1, Math.floor(h / line)) * line
                            }
                            Layout.fillWidth: true
                            Layout.margins: 10
                            // side by side the scroll bar ends the column: no margin after it, the column
                            // spacing and the frame of the chart are the gap to the chart (16 with the modern frame)
                            Layout.rightMargin: detailBody.split ? 0 : 10
                            spacing: 0
                            // Modern look: an empty line kept its height and margins, a gap above the chart
                            visible: !window.ui.modern || rootItem.previewWorkoutDescription !== ""

                            Flickable {
                                id: descriptionFlick
                                Layout.fillWidth: true
                                // never 0 high: Qt 5.15 lays out no children of a layout with a zero
                                // width or height (QTBUG-112740, fixed in 6.5.2). Opened right in landscape
                                // the text had no height yet, the block was 0 high and left this view at
                                // width 0, so the text never got a width and a height - the description
                                // was not shown. Not by the width of the text from the block: that made a
                                // binding loop on turning
                                Layout.minimumHeight: 1
                                // whole lines, so the last one shown is not cut in half
                                Layout.preferredHeight: detailColumn.sideBySide
                                    ? Math.min(contentHeight, descriptionBlock.wholeLines(descriptionBlock.sideRoom))
                                    : descriptionBlock.expanded
                                    ? Math.min(contentHeight, descriptionBlock.wholeLines(
                                        Math.min(descriptionBlock.pageBelowButtons / 2, descriptionBlock.textRoom)))
                                    : contentHeight
                                contentHeight: descriptionText.height
                                interactive: contentHeight > height
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds
                                // When the text scrolls, a bar that stays: a ScrollIndicator shows only while
                                // it moves (an active binding is overwritten after every move), the Material
                                // ScrollBar keeps showing for AlwaysOn
                                ScrollBar.vertical: ScrollBar {
                                    id: descriptionBar
                                    z: 1
                                    interactive: false
                                    policy: descriptionFlick.interactive ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                                }

                                // and the last line shown fades into the page until the end of the text is reached
                                Rectangle {
                                    id: descriptionFade
                                    readonly property color page: window.ui.modern ? window.ui.bg : Material.backgroundColor
                                    // over the Flickable, not in its scrolled content
                                    parent: descriptionFlick
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: Math.min(descriptionFlick.height / 2, descriptionBlock.wholeLines(1))
                                    visible: descriptionFlick.interactive && !descriptionFlick.atYEnd
                                    gradient: Gradient {
                                        GradientStop { position: 0; color: window.ui.alpha(descriptionFade.page, 0) }
                                        GradientStop { position: 1; color: descriptionFade.page }
                                    }
                                }

                                Text {
                                    id: descriptionText
                                    width: descriptionFlick.width
                                    // where the text may scroll (side by side, unfolded), room for the bar on
                                    // its right: the lines ran under it. Not by interactive: that follows the
                                    // height of the text, and the height this width
                                    rightPadding: detailColumn.sideBySide || descriptionBlock.expanded
                                        ? descriptionBar.width + 6 : 0
                                    text: rootItem.previewWorkoutDescription
                                    // a plain Text has no accessible name of its own; read whole, also when folded
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: text
                                    Accessible.ignored: window.modalOpen
                                    font.pixelSize: window.ui.modern ? window.ui.fontBody : window.fontPx(14)
                                    font.weight: window.ui.modern ? Font.DemiBold : Font.Bold
                                    color: window.ui.ink("white")
                                    // Wrap, not WordWrap: a word wider than the column (a link) is broken, not
                                    // cut on one line - that cut set truncated, and "Show more" unfolded nothing
                                    wrapMode: Text.Wrap
                                    maximumLineCount: detailColumn.sideBySide || descriptionBlock.expanded
                                        ? 100000 : descriptionBlock.foldedLines
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignLeft
                                }

                                FontMetrics {
                                    id: descriptionMetrics
                                    font: descriptionText.font
                                }
                            }

                            // Shown only when the folded text is really cut. Modern look: a tonal pill (the
                            // accent at 16 %, 28 % pressed, as the profile chip of the drawer) ending at the
                            // right edge of the text; classic: the bare label, its touch area past the text
                            AbstractButton {
                                id: moreButton
                                Layout.alignment: Qt.AlignRight
                                Layout.rightMargin: window.ui.modern ? 0 : -8
                                visible: !detailColumn.sideBySide && (descriptionBlock.expanded || descriptionText.truncated)
                                implicitHeight: 48
                                leftPadding: window.ui.modern ? 12 : 8
                                rightPadding: 8
                                implicitWidth: moreRow.implicitWidth + leftPadding + rightPadding
                                text: descriptionBlock.expanded ? qsTr("Show less") : qsTr("Show more")
                                Accessible.ignored: window.modalOpen
                                Accessible.onPressAction: clicked()
                                onClicked: {
                                    descriptionBlock.expanded = !descriptionBlock.expanded
                                    if (!descriptionBlock.expanded)
                                        descriptionFlick.contentY = 0
                                }

                                background: Item {
                                    Rectangle {
                                        visible: window.ui.modern
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width
                                        height: 32
                                        radius: height / 2
                                        color: window.ui.alpha(window.ui.accent, moreButton.pressed ? 0.28 : 0.16)
                                    }
                                }

                                contentItem: Row {
                                    id: moreRow
                                    spacing: 4
                                    opacity: !window.ui.modern && moreButton.pressed ? 0.6 : 1

                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        // the button carries the name; the label is no second node for TalkBack
                                        Accessible.ignored: true
                                        text: moreButton.text
                                        font.pixelSize: window.ui.modern ? window.ui.fontLabel : window.fontPx(14)
                                        font.weight: Font.Medium
                                        color: window.ui.modern ? window.ui.accent : Material.accent
                                    }

                                    // turned over when unfolded, as the chevron of a settings section
                                    UiIcon {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 20
                                        height: 20
                                        name: "expand_more"
                                        color: window.ui.modern ? window.ui.accent : Material.accent
                                        rotation: descriptionBlock.expanded ? 180 : 0
                                        Behavior on rotation { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }
                                    }
                                }
                            }
                        }

                        Text {
                            id: tagsText
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            text: rootItem.previewWorkoutTags
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                            Accessible.ignored: window.modalOpen
                            visible: !window.ui.modern || text !== ""
                            font.pixelSize: window.ui.modern ? window.ui.fontCaption : window.fontPx(12)
                            wrapMode: Text.WordWrap
                            color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Grey, Material.Shade400)
                            horizontalAlignment: Text.AlignLeft
                        }

                        // side by side: the rest of the column, so the tags stay under the text
                        Item {
                            Layout.fillHeight: true
                            visible: detailBody.split
                        }
                    }

                    // WebView con grafico
                    // Preview data is now loaded via WebSocket, no runJavaScript needed
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        spacing: detailColumn.spacing

                        Loader {
                            active: detailBody.split
                            visible: active
                            Layout.fillWidth: true
                            Layout.margins: 5
                            Layout.leftMargin: 5
                            Layout.rightMargin: window.ui.modern ? programsPage.modernMargin : 5
                            // modern look: the chart card right under the buttons (15 to the pill: the
                            // inset of the pill in its button and the spacing), not 28 with this margin
                            Layout.bottomMargin: window.ui.modern ? 0 : 5
                            sourceComponent: detailButtons
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            // Modern look: the chart card 16 from the sides of the page, as the cards of
                            // the other pages (the web page draws the card edge to edge); side by side
                            // 8 from the text column - its spacing 6 and 2 here
                            Layout.leftMargin: window.ui.modern ? (detailBody.split ? 2 : programsPage.modernMargin) : 0
                            Layout.rightMargin: window.ui.modern ? programsPage.modernMargin : 0

                            // Modern look: the native view is white until the page is loaded, so it is
                            // kept hidden till then, as in WorkoutEditor.qml. It is also drawn above every
                            // QML item, so it hides while the card-styled delete question is open
                            BusyIndicator {
                                anchors.centerIn: parent
                                visible: window.ui.modern && !previewWebView.pageLoaded && !webNotice.missing
                                running: visible
                            }

                            // Only the reason: the rest of the page works without the preview
                            WebViewNotice {
                                id: webNotice
                                view: previewWebView
                                showTitle: false
                                showBack: false
                            }

                            WebView {
                                id: previewWebView
                                anchors.fill: parent
                                // Off the screen while a QML popup is open over it (main.qml,
                                // popupsOverNativeViews). Moved, not hidden: a hidden native view
                                // loses its surface (see ChartJsTest.qml)
                                anchors.leftMargin: -window.nativeViewOffset
                                anchors.rightMargin: window.nativeViewOffset
                                visible: !window.ui.modern || (pageLoaded && !deleteDialog.visible)
                                // modern look: the page in the app theme (qz-theme-bridge.js), so the frame
                                // merges with the page; the classic look keeps the dark frame of the page.
                                // The theme reaches the page in the URL fragment; a later change of the theme
                                // only moves the fragment (no reload), so it also goes through runJavaScript.
                                // Switching the modern look off drops the fragment and loads the page again,
                                // which asks for its program itself (below)
                                url: "http://localhost:" + settings.value("template_inner_QZWS_port") + "/workoutpreview/preview.html"
                                    + window.ui.webThemeFragment()
                                Component.onCompleted: webNotice.check()
                                property bool pageLoaded: false
                                // null (the modern look switched off) takes the theme off the page
                                readonly property var pageTheme: window.ui.webTheme
                                onPageThemeChanged: if (pageLoaded) runJavaScript(window.ui.webThemeScript())
                                // a failed load is shown too: the page tells why, not an endless spinner
                                onLoadingChanged: {
                                    if (loadRequest.status === WebView.LoadSucceededStatus
                                            || loadRequest.status === WebView.LoadFailedStatus) {
                                        pageLoaded = true
                                        if (pageTheme)
                                            runJavaScript(window.ui.webThemeScript())
                                    }
                                }

                                // a new app language: the page takes its texts when loaded and asks the server
                                // for the program itself, so a reload loses nothing
                                Connections {
                                    target: rootItem
                                    function onAppLanguageChanged() {
                                        // hidden again until loaded, as at the first load
                                        previewWebView.pageLoaded = false
                                        previewWebView.reload()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
