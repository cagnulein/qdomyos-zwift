import QtQuick 2.14
import QtTest 1.14
import "../../src"

// Toast.qml and ToastManager.qml: how long a message stays, two in a row, a repeat and a series.
// Run: qmltestrunner -input tst/qml   (QT_QPA_PLATFORM=offscreen)
Item {
    // the names main.qml gives to the toasts
    id: window
    width: 400
    height: 800
    property var ui: ({ modern: false })
    property real scaledFontPx: 0
    property real plainFontPx: 14
    property var spoken: []
    property var rootItem: ({ announceForAccessibility: function(text) { window.spoken.push(text) } })
    function getBottomPadding() { return 0 }

    Component {
        id: manager
        ToastManager {}
    }

    TestCase {
        name: "Toasts"
        when: windowShown

        property var toast

        function init() {
            window.spoken = []
            toast = createTemporaryObject(manager, window)
        }

        // the text on the screen, the newest first
        function texts() {
            var all = []
            for (var i = 0; i < toast.model.count; i++)
                all.push(toast.model.get(i).text)
            return all
        }

        function item(index) {
            toast.forceLayout()
            return toast.itemAtIndex(index)
        }

        function letters(count) {
            return new Array(count + 1).join("a")
        }

        function test_reading_time_data() {
            return [
                { tag: "short", length: 4, time: 3000 },
                { tag: "last with the least time", length: 33, time: 3000 },
                { tag: "first with more", length: 34, time: 3020 },
                { tag: "sentence", length: 100, time: 5000 },
                { tag: "first with the most time", length: 200, time: 8000 },
                { tag: "very long", length: 900, time: 8000 }
            ]
        }
        function test_reading_time(data) {
            toast.show(letters(data.length))
            compare(item(0).time, data.time)
        }

        function test_given_duration() {
            toast.show(letters(200), 1500)
            compare(item(0).time, 1500)
            // 0 is "not given": main.qml passes it with a series
            toast.show(letters(100), 0)
            compare(item(0).time, 5000)
        }

        function test_shown_and_removed() {
            toast.show("first", 2000)
            compare(texts(), ["first"])
            tryVerify(function() { return item(0) !== null && item(0).opacity > 0.8 }, 1700)
            tryCompare(toast, "count", 0, 4000)
            // the list gives the height back with its next layout
            tryCompare(toast, "room", 0)
        }

        function test_two_in_a_row() {
            toast.show("first")
            toast.show("second")
            compare(texts(), ["second", "first"])
            compare(window.spoken, ["first", "second"])
        }

        function test_repeat_stays_longer() {
            toast.show("same", 2400)
            wait(1600)
            toast.show("same", 2400)
            compare(texts(), ["same"])
            compare(window.spoken, ["same", "same"])
            // the first showing would be over by now
            wait(1400)
            compare(toast.count, 1)
            verify(item(0).opacity > 0.8)
            tryCompare(toast, "count", 0, 4000)
        }

        function test_only_a_repeat_blinks() {
            toast.show("same")
            toast.show("step 1", 0, "steps")
            tryVerify(function() { return item(0).opacity > 0.8 && item(1).opacity > 0.8 }, 2000)
            toast.show("same")
            toast.show("step 2", 0, "steps")
            verify(item(1).opacity < 0.5, "the repeat")
            verify(item(0).opacity > 0.8, "the series")
            tryVerify(function() { return item(1).opacity > 0.8 }, 2000)
        }

        function test_series_is_one_line() {
            toast.show("step 1", 0, "steps")
            toast.show("other")
            toast.show("step 2", 0, "steps")
            compare(texts(), ["other", "step 2"])
            // the time follows the new text
            toast.show(letters(100), 0, "steps")
            compare(item(1).time, 5000)
        }

        function test_new_toast_after_the_series_is_gone() {
            toast.show("step 1", 700, "steps")
            tryCompare(toast, "count", 0, 2000)
            toast.show("step 2", 700, "steps")
            compare(texts(), ["step 2"])
            tryCompare(toast, "count", 0, 2000)
        }

        // the middle one goes first: the others keep their own time and text
        function test_removed_in_any_order() {
            toast.show("long", 1800)
            toast.show("short", 700)
            toast.show("last", 1800)
            tryCompare(toast, "count", 2, 1500)
            compare(texts(), ["last", "long"])
            tryCompare(toast, "count", 0, 3000)
        }
    }
}
