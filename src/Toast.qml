import QtQuick 2.12
import QtQml 2.15

/**
 * adapted from StackOverflow:
 * http://stackoverflow.com/questions/26879266/make-toast-in-android-by-qml
 */

/**
  * @brief An Android-like timed message text in a box that self-destroys when finished if desired
  */
Rectangle {

    /**
      * Public
      */

    /**
      * @brief Shows this Toast
      *
      * @param {string} text Text to show
      * @param {real} duration Duration to show in milliseconds, defaults to the time to read the text
      */
    function show(text, duration) {
        message.text = text;
        if (untilTapped) {
            animation.stop();
            fadeIn.restart();
            return;
        }
        if (typeof duration !== "undefined") { // checks if parameter was passed
            time = Math.max(duration, 2 * fadeTime);
        }
        else {
            time = readingTime(text);
        }
        animation.restart();
    }

    /**
      * @brief Stays until it is tapped, with a cross on the right: the message asks to do something
      */
    property bool untilTapped: false
    signal tapped()

    /**
      * Private
      */

    id: root

    // 2 s to notice the message and 30 ms a character to read it, from 3 to 8 s
    function readingTime(text) { return Math.min(8000, Math.max(3000, 2000 + 30 * text.length)) }
    property real time: 3000
    readonly property real fadeTime: 300

    property real margin: 10

    anchors {
        left: (parent != null) ? parent.left : undefined
        right: (parent != null) ? parent.right : undefined
        margins: margin
    }

    height: untilTapped ? Math.max(48, message.height + 16) : message.height + margin
    radius: window.ui.modern ? 14 : margin

    opacity: 0
    // Modern look: inverse of the theme, dark on a light page and light on a dark one
    color: window.ui.modern ? window.ui.inverseSurface : "#222222"

    Text {
        // a plain Text does not inherit the window font: the text size while it is not 100 %;
        // modern look: Body (16) of the type scale
        Binding on font.pixelSize { when: window.ui.modern || window.scaledFontPx > 0; value: window.ui.modern ? window.ui.fontBody : window.plainFontPx; restoreMode: Binding.RestoreBindingOrValue }
        id: message
        color: window.ui.modern ? window.ui.inverseText : "white"
        wrapMode: Text.Wrap
        horizontalAlignment: root.untilTapped ? Text.AlignLeft : Text.AlignHCenter
        y: root.untilTapped ? Math.round((root.height - height) / 2) : root.margin / 2
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: root.untilTapped ? 16 : root.margin / 2
            rightMargin: root.untilTapped ? 48 : root.margin / 2
        }
    }

    // Only for a message until tapped. A timed message has nothing for a screen reader, and for each new element Qt
    // asks VoiceOver to read the accessibility tree again (iOS)
    Loader {
        anchors.fill: parent
        active: root.untilTapped
        sourceComponent: Item {
            // in the classic look too: the system font of an older Android has no U+2715 and draws a box
            UiIcon {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 24
                height: 24
                name: "close"
                color: message.color
            }

            // the whole message, not only the cross. A timed message takes no taps: the page under it does
            MouseArea {
                anchors.fill: parent
                onClicked: root.tapped()
                Accessible.role: Accessible.Button
                Accessible.name: message.text
                // the message lies under the side menu and a question: like the page, it leaves the accessibility tree then
                Accessible.ignored: window.modalOpen
                Accessible.onPressAction: root.tapped()
            }
        }
    }

    NumberAnimation {
        id: fadeIn
        target: root
        property: "opacity"
        to: 1
        duration: fadeTime
    }

    SequentialAnimation on opacity {
        id: animation
        running: false


        NumberAnimation {
            to: .9
            duration: fadeTime
        }

        PauseAnimation {
            duration: time - 2 * fadeTime
        }

        NumberAnimation {
            to: 0
            duration: fadeTime
        }

        // the toast is a delegate of ToastManager: drop it from the list once faded. Not onRunningChanged:
        // restart() of a repeated message stops it too
        onFinished: root.ListView.view.model.remove(index)
    }
}
