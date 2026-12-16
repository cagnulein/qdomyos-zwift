import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Controls.Material 2.12
import QtQuick.Dialogs 1.0
import QtGraphicalEffects 1.12
import Qt.labs.settings 1.0
import QtMultimedia 5.15
import QtQuick.Layouts 1.3
import QtWebView 1.1

Item {
    id: pelotonAuthPage
    anchors.fill: parent
    height: parent.height
    width: parent.width
    visible: true
    property bool callbackHandled: false

    // Signal to notify the parent stack when we want to go back
    signal goBack()

    WebView {
        id: pelotonWebView
        anchors.fill: parent
        // Off the screen while a QML popup is open over it (main.qml, popupsOverNativeViews).
        // Moved, not hidden: a hidden native view loses its surface (see ChartJsTest.qml)
        anchors.leftMargin: -window.nativeViewOffset
        anchors.rightMargin: window.nativeViewOffset
        height: parent.height
        width: parent.width
        visible: !rootItem.pelotonPopupVisible
        url: rootItem.getPelotonAuthUrl

        onLoadingChanged: {
            if (callbackHandled || !loadRequest.url) {
                return;
            }

            var currentUrl = loadRequest.url.toString()
            if (currentUrl.indexOf("https://www.qzfitness.com/peloton/callback") === 0) {
                callbackHandled = true
                rootItem.handleOAuthCallbackFromQml(currentUrl)
            }
        }
    }

    UiPopup {
        id: popupPelotonConnectedWeb
        parent: Overlay.overlay
        enabled: rootItem.pelotonPopupVisible
        onEnabledChanged: { if(rootItem.pelotonPopupVisible) popupPelotonConnectedWeb.open() }
        onClosed: {
            rootItem.pelotonPopupVisible = false;
            callbackHandled = false;
            pelotonWebView.url = "";
            // Attempt to go back to the previous view after the popup is closed
            goBack();
        }

        x: Math.round((parent.width - width) / 2)
        y: Math.round((parent.height - height) / 2)
        // With a bigger text and in the modern look: as wide as the screen allows, as tall as
        // the text; the fixed size cut the text
        width: window.ui.modern || window.textScale !== 1 ? Math.min(380, parent.width - 32) : 380
        height: window.ui.modern || window.textScale !== 1 ? Math.max(120, connectedText.height + topPadding + bottomPadding) : 120
        modal: true
        focus: true
        palette.text: "white"
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        enter: Transition
        {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0 }
        }
        exit: Transition
        {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0 }
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            Label {
                id: connectedText
                wrapMode: window.ui.modern ? Text.WordWrap : window.labelWrap
                anchors.horizontalCenter: parent.horizontalCenter
                width: window.ui.modern || window.textScale !== 1 ? popupPelotonConnectedWeb.availableWidth : 370
                height: window.ui.modern || window.textScale !== 1 ? undefined : 120
                text: qsTr("Your Peloton account is now connected!")
            }
        }

        // Add a MouseArea to capture clicks anywhere on the popup
        MouseArea {
            anchors.fill: parent
            onClicked: {
                popupPelotonConnectedWeb.close();
            }
        }
    }

    // Component is being completed
    Component.onCompleted: {
        console.log("WebPelotonAuth loaded")
        callbackHandled = false
    }
}
