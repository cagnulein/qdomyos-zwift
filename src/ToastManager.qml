import QtQuick 2.0
import QtQuick.Window 2.12

/**
  * adapted from StackOverflow:
  * http://stackoverflow.com/questions/26879266/make-toast-in-android-by-qml
  * @brief Manager that creates Toasts dynamically
  */
ListView {
    /**
      * Public
      */

    /**
      * @brief Shows a Toast
      *
      * @param {string} text Text to show
      * @param {real} duration Duration to show in milliseconds, defaults to the time to read the text
      * @param {string} series Name of a series: its new message replaces the one on the screen. The same text
      * again does not add a toast either: it blinks and stays longer
      * @param {bool} untilTapped The message stays until it is tapped. With a series, its repeats are not shown for
      * 5 minutes after the tap, or until clear()
      */
    function show(text, duration, series, untilTapped) {
        var name = series || "";
        var tappedLately = untilTapped === true && Date.now() - (tappedAt[tapKey(name, text)] || 0) < 300000;
        // a driver that tries again and again sends its message at every try: not shown for 5 minutes after the
        // tap, or until clear(). Without a series it is an answer to something new: shown, but it goes by itself
        if (tappedLately && name !== "")
            return;
        var stay = untilTapped === true && !tappedLately;
        // Always a number: a ListModel role takes its type from the first insert, so after one
        // toast with a duration an undefined one came back as 0 and the toast lasted 0.6 s
        var time = (typeof duration === "number" && duration > 0) ? duration : 0;
        var shown = -1;
        for (var i = 0; i < model.count && shown < 0; i++) {
            if (name !== "" ? model.get(i).series === name : model.get(i).text === text)
                shown = i;
        }
        // still there, and it was read out already
        if (shown >= 0 && model.get(shown).stay && model.get(shown).text === text)
            return;
        if (shown >= 0)
            model.set(shown, {text: text, duration: time, series: name, stay: stay, times: model.get(shown).times + 1});
        else
            model.insert(0, {text: text, duration: time, series: name, stay: stay, times: 1});
        // The toast is drawn by QML only: a screen reader (TalkBack, VoiceOver) says nothing about it
        if (typeof rootItem !== "undefined" && rootItem) {
            rootItem.announceForAccessibility(text);
        }
    }

    /**
      * @brief Removes the toast of a series: what it told about is over. If it comes back, it is shown at once
      */
    function clear(series) {
        if (!series)
            return;
        var keys = Object.keys(tappedAt);
        for (var k = 0; k < keys.length; k++) {
            if (keys[k].indexOf(tapKey(series, "")) === 0)
                delete tappedAt[keys[k]];
        }
        for (var i = model.count - 1; i >= 0; i--) {
            if (model.get(i).series === series)
                model.remove(i);
        }
    }

    /**
      * @brief Height that the toasts on the screen take from the bottom of the page area, their margins
      * included; 0 without a toast. For a page with a native web view, which is drawn over the toasts
      */
    readonly property real room: contentHeight > 0 ? contentHeight + 2 * edgeMargin : 0

    /**
      * Private
      */

    id: root

    readonly property real edgeMargin: 10
    // tapKey() of a message that stays until tapped -> when it was tapped
    property var tappedAt: ({})
    function tapKey(series, text) { return series + "|" + text; }

    z: Infinity
    spacing: 5
    anchors.fill: parent
    // Above the bottom system bar in any orientation (as the page stack in main.qml)
    anchors.bottomMargin: window.getBottomPadding() + edgeMargin
    verticalLayoutDirection: ListView.BottomToTop

    interactive: false

    displaced: Transition {
        NumberAnimation {
            properties: "y"
            easing.type: Easing.InOutQuad
        }
    }
    
    delegate: Toast {
        // grows with every repeat of the message
        readonly property int timesShown: times
        onTapped: {
            root.tappedAt[root.tapKey(series, text)] = Date.now();
            root.model.remove(index);
        }
        function display() {
            untilTapped = stay;
            // the same text again: from almost transparent, show() fades it in from here
            if (times > 1 && series === "")
                opacity = 0.25;
            if (typeof duration === "undefined" || !(duration > 0)) {
                show(text);
            }
            else {
                show(text, duration);
            }
        }
        onTimesShownChanged: display()
    }

    model: ListModel {id: model}
}
