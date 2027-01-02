import QtQuick 2.7
import Qt.labs.folderlistmodel 2.15
import QtQuick.Layouts 1.3
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0
import QtQuick.Dialogs 1.0
import Qt.labs.platform 1.1 as P
import QtCharts 2.2
import Qt.labs.settings 1.0

ColumnLayout {
    signal trainprogram_open_clicked(url name)
    signal trainprogram_open_other_folder(url name)
    signal trainprogram_preview(url name)
    signal trainprogram_autostart_requested()
    property url selectedWorkoutUrl: ""
    property url initialWorkoutUrl: ""

    Connections {
        target: rootItem
        function onAndroidDocumentPicked(kind, localUrl) {
            if (kind === "training") {
                trainprogram_open_clicked(localUrl)
            }
        }
        // programs of a previous install were copied back into the training folder
        function onFolderFilesRestored() {
            var currentFolder = folderModel.folder
            folderModel.folder = ""
            folderModel.folder = currentFolder
        }
    }

    function openWorkoutPreview(fileUrl) {
        if (!fileUrl || fileUrl.toString() === "") {
            return
        }
        selectedWorkoutUrl = fileUrl
        trainprogram_preview(fileUrl)
        powerSeries.clear();
        for(var i=0;i<rootItem.preview_workout_points;i+=10)
        {
            powerSeries.append(i * 1000, rootItem.preview_workout_watt[i]);
        }
        rootItem.update_chart_power(powerChart);
    }

    Component.onCompleted: {
        Qt.callLater(function() {
            openWorkoutPreview(initialWorkoutUrl)
        })
        rootItem.folderPageOpened()
    }

    // UiMessageDialog as in TrainingProgramsListJS.qml: modern look - Cancel / Delete in red,
    // as the other questions that cannot be undone; classic look - the native Yes / No
    UiMessageDialog {
        id: deleteDialog
        text: qsTr("Delete workout?")
        informativeText: qsTr("This cannot be undone.")
        buttons: modern ? (P.MessageDialog.Yes | P.MessageDialog.Cancel) : (P.MessageDialog.Yes | P.MessageDialog.No)
        yesText: qsTr("Delete")
        destructive: true
        onYesClicked: {
            if (rootItem.deleteTrainingProgramFile(selectedWorkoutUrl)) {
                selectedWorkoutUrl = ""
                var currentFolder = folderModel.folder
                folderModel.folder = ""
                folderModel.folder = currentFolder
            }
            visible = false
        }
        onNoClicked: visible = false
    }

    Loader {
        id: fileDialogLoader
        active: false
        sourceComponent: Component {
            FileDialog {
                title: qsTr("Please choose a file")
                folder: shortcuts.home
                nameFilters: [qsTr("Training programs") + " (*.xml *.zwo *.mrc *.erg *.json *.xsr *.fit *.FIT)", qsTr("All files (*)")]
                visible: true
                onAccepted: {
                    console.log("You chose: " + fileUrl)
                    if(OS_VERSION === "Android") {
                        trainprogram_open_other_folder(fileUrl)
                    } else {
                        trainprogram_open_clicked(fileUrl)
                    }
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

    RowLayout{
        spacing: 2
        Layout.fillWidth: true
        Layout.fillHeight: true

        ColumnLayout {
            spacing: 0
            Layout.fillHeight: true

            Row
            {
                spacing: 5
                leftPadding: window.contentSideMargin
                Text
                {
                    text:qsTr("Filter")
                    color: window.ui.ink("white")
                    verticalAlignment: Text.AlignVCenter
                }
                TextField
                {
                    function updateFilter()
                    {
                        var text = filterField.text
                        var filter = "*"
                        for(var i = 0; i<text.length; i++)
                           filter+= "[%1%2]".arg(text[i].toUpperCase()).arg(text[i].toLowerCase())
                        filter+="*"
                        print(filter)
                        folderModel.nameFilters = [filter + ".zwo", filter + ".xml", filter + ".mrc", filter + ".erg", filter + ".json", filter + ".xsr", filter + ".fit", filter + ".FIT"]
                    }
                    id: filterField
                    // the "Filter" label next to it is not tied to the field: without a name the screen reader read only what was typed
                    Accessible.name: qsTr("Filter") + ": " + text
                    // the field kept its 120 of Material and showed less of the hint as the text grew.
                    // The list column has no width of its own here: at most half of the window, so
                    // the back button stays on a narrow screen
                    width: window.textScale !== 1
                           ? Math.max(implicitWidth, Math.min(window.fontPx(implicitWidth), window.width / 2))
                           : implicitWidth
                    onTextChanged: updateFilter()
                }
                     Button {
                         anchors.left: mainRect.right
                          anchors.leftMargin: 5
                          text: "←"
                          Accessible.name: qsTr("Parent folder")
                          onClicked: folderModel.folder = folderModel.parentFolder
                        }
            }

            // the restore of a previous install: above the list, which moves down for that time
            UiProgress {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                topPadding: 8
                done: rootItem.folderRestoreDone
                total: rootItem.folderRestoreTotal
            }

            ListView {
                Layout.fillWidth: true
                Layout.minimumWidth: 50
                Layout.preferredWidth: 100
                Layout.minimumHeight: 150
                Layout.fillHeight: true
                // Modern look: a thin bar while the list moves, as in the other lists of the modern look; the
                // Material bar that can be dragged is 13 dp with a 16 dp track
                ScrollBar.vertical: ScrollBar { interactive: !window.ui.modern }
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
                model: folderModel
                delegate: Component {
                    Rectangle {
                        property alias textColor: fileTextBox.color
                        width: parent.width
                        height: window.textScale !== 1 ? Math.max(40, fileTextBox.implicitHeight) : 40
                                color: Material.backgroundColor
                        z: 1
                        Item {
                            id: root
                            x: window.contentSideMargin
                            property alias text: fileTextBox.text
                            property int spacing: 30
                            width: fileTextBox.width + spacing
                            height: fileTextBox.height
                            clip: true
                            Text {
                                id: fileTextBox
                                color: (!folderModel.isFolder(index)?Material.color(Material.Grey):Material.color(Material.Orange))
                                font.pixelSize: window.textScale === 1 ? Qt.application.font.pixelSize * 1.6 : (Qt.application.font.pixelSize > 0 ? window.fontPx(window.appFontPx * 1.6) : window.plainFontPx)
                                text: (!folderModel.isFolder(index)?fileName.substring(0, fileName.lastIndexOf(".")):fileName)
                                NumberAnimation on x {
                                    Component.onCompleted: {
                                        if(fileName.length > 30) {
                                            running: true;
                                        } else {
                                            stop();
                                        }
                                    }
                                    from: 0; to: -root.width; duration: 20000; loops: Animation.Infinite
                                }
                                Text {
                                  x: root.width
                                  text: fileTextBox.text
                                  color: Material.color(Material.Grey)
                                  font.pixelSize: window.textScale === 1 ? Qt.application.font.pixelSize * 1.6 : (Qt.application.font.pixelSize > 0 ? window.fontPx(window.appFontPx * 1.6) : window.plainFontPx)
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            z: 100
                            // a screen reader presses the row as a finger does: the first press
                            // chooses it, the second opens it
                            Accessible.role: Accessible.Button
                            Accessible.name: fileTextBox.text
                            Accessible.onPressAction: activate()
                            onClicked: activate()
                            function activate() {
                                console.log('onclicked ' + index+ " count "+list.count);
                                if (index == list.currentIndex) {
                                    let fileUrl = folderModel.get(list.currentIndex, 'fileUrl') || folderModel.get(list.currentIndex, 'fileURL');
                                                if (fileUrl && !folderModel.isFolder(list.currentIndex)) {
                                        trainprogram_open_clicked(fileUrl);
                                        popup.open()
                                                } else {
                                                    folderModel.folder = fileURL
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
                    if (fileUrl && !folderModel.isFolder(list.currentIndex)) {
                        selectedWorkoutUrl = fileUrl
                        // no current row for a moment while a restore renames files under the open page
                        if (list.currentItem)
                            list.currentItem.textColor = window.ui.modern && !window.ui.dark ? window.ui.accent : Material.color(Material.Yellow)
                        console.log(fileUrl + ' selected');
                        trainprogram_preview(fileUrl)
                        powerSeries.clear();
                        for(var i=0;i<rootItem.preview_workout_points;i+=10)
                        {
                            powerSeries.append(i * 1000, rootItem.preview_workout_watt[i]);
                        }
                        rootItem.update_chart_power(powerChart);
                        //trainprogram_open_clicked(fileUrl);
                        //popup.open()
                    } else {
                        selectedWorkoutUrl = ""
                    }
                }
                Component.onCompleted: {

                }
            }
        }

        ScrollView {
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn
            // Padding, not a margin: the content moves in, the scroll bar stays at the edge
            rightPadding: window.contentSideMargin
            contentHeight: date.height + description.height + powerChart.height
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.minimumWidth: 100
            Layout.preferredWidth: 200

            property alias powerSeries: powerSeries
            property alias powerChart: powerChart

            Settings {
                id: settings
                property real ftp: 200.0
            }

            Row {
                id: row
                anchors.fill: parent

                Text {
                    id: date
                    width: parent.width
                    text: rootItem.previewWorkoutDescription
                    font.pixelSize: window.fontPx(14)
                    color: window.ui.ink("white")
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    anchors.horizontalCenter: parent.horizontalCenter
                }

                Text {
                    anchors.top: date.bottom
                    id: description
                    width: parent.width
                    text: rootItem.previewWorkoutTags
                    font.pixelSize: window.fontPx(10)
                    wrapMode: Text.WordWrap
                    color: window.ui.modern ? window.ui.textMuted : "white"
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    anchors.horizontalCenter: parent.horizontalCenter
                }

                Item {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: description.bottom
                    anchors.bottom: parent.bottom

                    ChartView {
                        id: powerChart
                        objectName: "powerChart"
                        antialiasing: true
                        legend.visible: false
                        height: 400
                        width: parent.width
                        title: qsTr("Power")
                        titleFont.pixelSize: window.fontPx(20)

                        DateTimeAxis {
                            id: valueAxisX
                            tickCount: 7
                            min: new Date(0)
                            max: new Date(rootItem.preview_workout_points * 1000)
                            format: "mm:ss"
                            //labelsVisible: false
                            gridVisible: false
                            //lineVisible: false
                            labelsFont.pixelSize: window.fontPx(10)
                        }

                        ValueAxis {
                            id: valueAxisY
                            min: 0
                            max: rootItem.wattMaxChart
                            //tickCount: 60
                            tickCount: 8
                            labelFormat: "%.0f"
                            //labelsVisible: false
                            //gridVisible: false
                            //lineVisible: false
                            labelsFont.pixelSize: window.fontPx(10)
                        }

                        LineSeries {
                            //name: "Power"
                            id: powerSeries
                            visible: true
                            axisX: valueAxisX
                            axisY: valueAxisY
                            color: "black"
                            width: 1
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 50

        Button {
            Layout.fillWidth: true
            text: qsTr("Start Workout")
            visible: selectedWorkoutUrl != ""
            onClicked: {
                trainprogram_open_clicked(selectedWorkoutUrl)
                trainprogram_autostart_requested()
            }
        }

        Button {
            id: deleteButton
            Layout.fillWidth: true
            text: qsTr("Delete")
            visible: selectedWorkoutUrl != ""
            onClicked: deleteDialog.visible = true
        }

        Button {
            id: searchButton
            Layout.fillWidth: true
            text: qsTr("Other folders")
            onClicked: {
                console.log("folder is " + rootItem.getWritableAppDir() + 'training')
                if (Qt.platform.os === "android") {
                    rootItem.openAndroidDocumentPicker("training")
                } else {
                    fileDialogLoader.active = true
                }
            }
        }
    }
}
