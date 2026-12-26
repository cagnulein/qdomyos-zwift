import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.impl 2.15
import QtQuick.Templates 2.15 as T
import QtQuick.Controls.Material 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls.Material.impl 2.15
import QtGraphicalEffects 1.12

// ComboBox of the settings pages and the wizard: the Qt 5.15 Material ComboBox, copied as
// is (qtquickcontrols2 5.15, src/imports/controls/material/ComboBox.qml), so nothing changes
// with the modern look off. Modern look: the box is one step lighter than the page (Material
// painted it with dialogColor = the page colour, and it vanished into the page), rounded
// like the text fields and without the shadow; the list is a Material 3 menu: the container
// of UiMenuBackground, items in rounded blocks inset by 8, the chosen one tinted by the accent.
T.ComboBox {
    id: control

    readonly property bool modern: window.ui.modern
    // on a settings page of the modern look (the items Label Large)
    readonly property bool inTypeScalePage: modern && window.ui.onTypeScalePage(control)

    // Shown text for a raw value: ValueComboBox puts its translated labels here; values
    // missing from the map are shown unchanged
    property var itemLabels: null
    function labelFor(v) {
        return itemLabels && itemLabels.hasOwnProperty(v) ? itemLabels[v] : v
    }

    // A settings row binds the saved setting here instead of displayText (savedText) or
    // currentIndex (savedIndex); the list shows it and shows it again whenever the setting
    // changes (after OK too). `dirty` - another item is picked than the saved one, the OK button
    // of the row is enabled by it: a grey OK means there is nothing to save. A list without
    // either (the wizard) is never dirty
    property var savedText: undefined
    property var savedIndex: undefined
    property bool dirty: (savedText !== undefined && displayText !== String(savedText))
                         || (savedIndex !== undefined && currentIndex !== savedIndex)
    // ValueComboBox shows a saved raw value through its `value`
    function showSaved() {
        if (savedText !== undefined)
            displayText = savedText
        if (savedIndex !== undefined)
            currentIndex = savedIndex
    }
    // iOS debug log: whether the box loses the keyboard focus around a VoiceOver double tap (see the press action)
    onActiveFocusChanged: if (Qt.platform.os === "ios") console.log("QZ combo focus:", control.Accessible.name, control.activeFocus)
    onSavedTextChanged: control.showSaved()
    onSavedIndexChanged: control.showSaved()
    Component.onCompleted: {
        control.showSaved()
        if (control.fitWidestItem)
            control.measureItems()
        // Screen reader: the text inside the box (the Material style's TextField) is a node of
        // its own, so a TalkBack swipe also stopped on it and read the bare value ("75"); the box
        // itself already reads its name and value. None of these boxes is editable
        if (!control.editable && control.contentItem)
            control.contentItem.Accessible.ignored = true
        // VoiceOver: Qt 5.15 gives a combo box no press action (QAccessibleQuickItem::actionNames()),
        // so accessibilityActivate said NO and VoiceOver fell back to a touch at the middle of the
        // box: the tester's list did not open. With the press action a double tap opens the list. iOS only: on Android a TalkBack double tap on the box
        // already opens it, and the press action would route it another way. Connected here, not
        // with Accessible.onPressAction, as a handler declared in QML would give the action on
        // every platform
        if (Qt.platform.os === "ios")
            control.Accessible.pressAction.connect(function() {
                // Qt 5.15 does not tell VoiceOver a disabled box (no disabled state), so the action
                // checks it itself; on an open list a double tap closes it, as a touch on the box does
                // The log lines: on an iPhone a VoiceOver double tap did not open the list and VoiceOver
                // went to the Back button at the top, while in the simulator the list opens; they show
                // in the debug log which of these steps the device takes
                console.log("QZ combo press:", control.Accessible.name, "enabled", control.enabled,
                            "list visible", control.popup.visible)
                if (!control.enabled)
                    return
                if (control.popup.visible)
                    control.popup.close()
                else
                    control.popup.open()
                console.log("QZ combo press done: list visible", control.popup.visible)
            })
    }

    // Screen reader: the item of the shown value, set when the list opens; its item is selected and
    // VoiceOver starts on it in the open list (libqios, qtbase-qz-a11y-dialog-focus.patch). -1 - none
    property int selectedItem: -1
    // The item showing the value: by the shown text, not currentIndex - a list bound to savedText
    // (ValueComboBox) shows the saved value and leaves currentIndex at 0, the first item.
    // DeviceComboBox gives its own: its rows have the signal after the name
    function shownIndex() {
        for (var i = 0; i < control.count; ++i) {
            if (control.labelFor(control.textAt(i)) === control.displayText)
                return i
        }
        return -1
    }

    // ColorComboBox: the colour of the swatch before the text of an item by its raw value, "" - an item with the
    // sign # instead (a code of one's own). null - no swatches, the list as before
    property var swatchOf: null
    readonly property real swatchRoom: swatchOf ? (modern ? 40 : 36) : 0
    // the room left of the text in the box itself, for its own swatch
    property real boxInset: 0

    // Width of the widest item, measured when the list opens (#5236); with fitWidestItem also when the
    // box is created and when its items or font change
    property real widestItem: 0

    // Roles of the model (DeviceComboBox's lists of the fitness machine), "" - none, the list as before:
    // noteRole - a second line under the item, in the size and colour of the hints of the settings ("recognized as an
    // elliptical"); sectionRole - a header above the first item of each group of items with the same text there
    // ("" - no header)
    property string noteRole: ""
    property string sectionRole: ""
    FontMetrics {
        id: noteFontMetrics
        font.pixelSize: window.fontHint
    }
    readonly property real noteHeight: Math.ceil(noteFontMetrics.height)
    readonly property real sectionHeight: noteHeight + 16
    // The height the notes and the headers add to the list, measured with the items
    property real extraHeight: 0
    function roleAt(i, role) {
        if (role === "")
            return ""
        var item = control.delegateModel.items.get(i)
        return item && item.model[role] ? String(item.model[role]) : ""
    }

    // A list with no width of its own (the wizard): the box is as wide as its widest item, so a
    // long translation is not cut ("Metric" in Russian showed half a word in the box of 120). The
    // items are measured whenever they or the font change, not only when the list opens; a layout
    // still keeps the box inside its column
    property bool fitWidestItem: false
    // (a new font - in itemMetrics below: TextMetrics updates its metrics before fontChanged, so the
    // items are measured with the new font)
    onCountChanged: if (fitWidestItem) measureItems()
    onModelChanged: if (fitWidestItem) measureItems()
    onItemLabelsChanged: if (fitWidestItem) measureItems()

    // Modern: the two items of the list pressed last while it is open (-1 - none) - they keep the
    // rounded mask of their ripple (see the delegate)
    property int pressedItemIndex: -1
    property int previousPressedItemIndex: -1
    // Modern: the item under the finger now (-1 - none), it has a rounded block while held
    property int downItemIndex: -1

    // Modern: the tone of the open list. A list on a popup of the surfaceHigh tone (the RPE
    // popup) takes surface, one tone below it as a Material 3 menu in a dialog - with the
    // default it was one colour with the popup
    property color menuColor: window.ui.surfaceHigh

    TextMetrics {
        id: itemMetrics
        // the font of the items: the one of the list on a settings page of the modern look
        font: control.inTypeScalePage ? control.popup.font : control.font
        // fitWidestItem: measured again with the new font (the text size changed while the page is open)
        onFontChanged: if (control.fitWidestItem) control.measureItems()
    }

    // Modern: the height of an item of the list - Material's 48, or more with a bigger text: the
    // item is its text and the vertical padding of Material's MenuItem (12 each side). Measured
    // with the font of the list, not of the box (the gym mode device box sets a bigger one): with
    // a text size set, the items take it from the window like the list; at 100 % the 48 holds
    FontMetrics {
        id: itemFontMetrics
        font: control.popup.font
    }
    readonly property real itemHeight: Math.max(control.Material.menuItemHeight,
                                                Math.ceil(itemFontMetrics.height) + 2 * control.Material.menuItemVerticalPadding)

    // With a bigger text the label left of the box wraps, but the row still shared its width as
    // if the label were one line, and squeezed the box: the shown item was cut in the middle of
    // a word. The box keeps the width of its text (at most half the window); 0 is the default.
    // Modern look: always - the chosen value is the setting, it is not cut
    Layout.minimumWidth: modern || window.textScale !== 1 ? Math.min(implicitWidth, window.width / 2) : 0
    // On a settings page the box wants the width of its value (its field, below), at most half the
    // window as well, so a button next to it in a row "list (fillWidth) + button" keeps its room:
    // the button has no minimum width of its own. -1 - the implicit width, as before
    Layout.preferredWidth: inTypeScalePage ? Math.min(implicitWidth, window.width / 2) : -1
    // A stacked UiSettingsRow (the label above): the list across the free width
    Layout.fillWidth: !!parent && parent.stackedRow === true

    // Width of the widest item for the list width (#5236), measured when the list opens (and earlier
    // with fitWidestItem); DeviceComboBox calls it too: its items change while the list is open
    function measureItems() {
        var widest = 0
        var extra = 0
        var section = ""
        for (var i = 0; i < control.count; ++i) {
            itemMetrics.text = control.labelFor(control.textAt(i))
            widest = Math.max(widest, itemMetrics.advanceWidth)
            var note = roleAt(i, control.noteRole)
            if (note !== "") {
                itemMetrics.text = note
                widest = Math.max(widest, itemMetrics.advanceWidth)
                extra += control.noteHeight
            }
            var itemSection = roleAt(i, control.sectionRole)
            if (itemSection !== section) {
                section = itemSection
                if (section !== "") {
                    itemMetrics.text = section
                    widest = Math.max(widest, itemMetrics.advanceWidth)
                    extra += control.sectionHeight
                }
            }
        }
        control.widestItem = Math.ceil(widest)
        control.extraHeight = extra
    }

    Connections {
        target: control.popup
        function onAboutToShow() {
            control.measureItems()
            control.selectedItem = control.shownIndex()
            // A list bound to savedText shows its value through displayText (ValueComboBox: value),
            // and currentIndex stays where Qt put it - 0 at the start and after a new model
            // (qquickcombobox.cpp 5.15.2:882, 1889-1891): the first item had the colour of the chosen
            // one, and the list opened at the top - in a long list (the tile order, 100 items) the item
            // of the value was not even made, and VoiceOver started on the first item. Set here, before
            // the list is shown: Qt opens it at currentIndex (popupVisibleChanged, :347-350). The shown
            // text does not change: it is set apart from currentIndex. A value not in the list (-1) leaves
            // currentIndex as it is: Enter on a list with no current item would activate -1, an empty value
            if (control.savedText !== undefined && !control.editable && control.selectedItem >= 0)
                control.currentIndex = control.selectedItem
        }
    }

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    topInset: 6
    bottomInset: 6

    leftPadding: padding + (!control.mirrored || !indicator || !indicator.visible ? 0 : indicator.width + spacing)
    rightPadding: padding + (control.mirrored || !indicator || !indicator.visible ? 0 : indicator.width + spacing)

    Material.elevation: flat ? control.pressed || control.hovered ? 2 : 0
                             : control.pressed ? 8 : 2
    Material.background: modern ? window.ui.surfaceHighest : (flat ? "transparent" : undefined)
    Material.foreground: flat ? undefined : Material.primaryTextColor

    // Modern: the item has a rounded block - it is the chosen one, the one highlighted or the
    // one held by a finger
    function hasBlock(i) {
        return i === control.currentIndex || i === control.highlightedIndex
            || i === control.downItemIndex
    }

    delegate: MenuItem {
        id: menuItem
        width: ListView.view.width
        // noteRole: the second line under the text, "" - none
        readonly property string note: control.noteRole !== "" && !Array.isArray(control.model) && model[control.noteRole]
                                        ? model[control.noteRole] : ""
        readonly property real noteExtra: note !== "" ? control.noteHeight : 0
        // Modern: exactly the height the list is cut by (itemHeight, whole pixels of the text); a note adds its line
        height: control.modern ? control.itemHeight + noteExtra
                               : Math.max(implicitHeight - noteExtra, noteExtra > 0 ? Material.menuItemHeight : 0) + noteExtra
        leftPadding: padding + control.swatchRoom
        // the text where it is in an item without a note, the note under it
        bottomPadding: Material.menuItemVerticalPadding + noteExtra
        text: control.labelFor(control.textRole ? (Array.isArray(control.model) ? modelData[control.textRole] : model[control.textRole]) : modelData)
        // Screen reader: Qt 5.15 gives a MenuItem no accessible action (Qt 6.5 does), so on
        // Android its node is not clickable and a TalkBack touch on an item went to the whole
        // window. The name is set from the text too, as in the menus of the workout history
        Accessible.name: note !== "" ? text + ", " + note : text
        Accessible.onPressAction: clicked()
        // Screen reader: the item of the shown value is selected, VoiceOver starts on it in the
        // open list (see selectedItem). Qt 5.15 does not give VoiceOver the selected trait, so
        // VoiceOver does not say it
        Accessible.selected: index === control.selectedItem
        Material.foreground: control.modern ? (control.currentIndex === index ? window.ui.accent : window.ui.textMain)
                                            : control.currentIndex === index ? ListView.view.contentItem.Material.accent : ListView.view.contentItem.Material.foreground
        highlighted: control.highlightedIndex === index
        hoverEnabled: control.hoverEnabled
        onPressedChanged: {
            if (pressed && control.pressedItemIndex !== index) {
                control.previousPressedItemIndex = control.pressedItemIndex
                control.pressedItemIndex = index
            }
        }
        onDownChanged: {
            if (down)
                control.downItemIndex = index
            else if (control.downItemIndex === index)
                control.downItemIndex = -1
        }

        // swatchOf: the colour of the item left of its text
        Loader {
            active: !!control.swatchOf
            x: menuItem.padding + (control.modern ? 4 : 0)
            y: (menuItem.height - height) / 2
            sourceComponent: ColorSwatch {
                value: control.swatchOf(control.textAt(index))
            }
        }

        // noteRole: the note under the text, in the colour of the header (sectionRole): the accent is the chosen
        // item's, so a machine recognized but not chosen does not read as chosen. The screen reader reads it with
        // the text (Accessible.name)
        Label {
            visible: menuItem.note !== ""
            x: menuItem.leftPadding
            y: menuItem.topPadding + menuItem.availableHeight
            width: menuItem.availableWidth
            height: control.noteHeight
            text: menuItem.note
            font.pixelSize: window.fontHint
            color: control.modern ? window.ui.textMuted : Material.hintTextColor
            elide: Text.ElideRight
            Accessible.ignored: true
        }

        // Material's MenuItem background; modern (Material 3 menu): a rounded block inset from
        // the edges, not a square bar across the whole list - the chosen item a tint of the
        // accent (as a chosen list card), another item under the finger or the keyboard focus
        // the state layer of the text colour (8 %)
        background: Rectangle {
            x: control.modern ? 8 : 0
            implicitWidth: 200
            implicitHeight: menuItem.Material.menuItemHeight
            width: menuItem.width - 2 * x
            height: menuItem.height
            radius: control.modern ? 12 : 0
            color: !control.modern ? (menuItem.highlighted ? menuItem.Material.listHighlightColor : "transparent")
                 : control.currentIndex === index ? window.ui.alpha(window.ui.accent, 0.14)
                 : menuItem.highlighted ? window.ui.alpha(window.ui.textMain, 0.08)
                 : "transparent"

            // Modern: the mask of the rounded block for the ripple below
            Rectangle {
                id: rippleMask
                visible: false
                width: parent.width
                height: parent.height
                radius: parent.radius
            }

            // Qt 5.15 clips the ripple wave by its bounding rectangle - clipRadius rounds only the
            // pressed tint (qquickmaterialripple.cpp, clipNode->setRadius commented out,
            // QTBUG-51894; fixed in Qt 6.5): an item held by a finger showed the wave with square
            // corners. Modern: the wave is cut by the rounded block with a layer, only on the two
            // items pressed last (old exercise bike consoles: at most two small layers). A released
            // wave still grows and fades for 333 ms, so the layer stays after the press until the
            // list closes (popup onClosed comes after the exit transition): a pick, a press taken
            // over by a drag of the list, and that one while another item is pressed right after it
            Item {
                width: parent.width
                height: parent.height
                layer.enabled: control.modern
                               && (menuItem.down || control.pressedItemIndex === index
                                   || control.previousPressedItemIndex === index)
                layer.effect: OpacityMask {
                    maskSource: rippleMask
                }

                Ripple {
                    width: parent.width
                    height: parent.height
                    clip: visible
                    clipRadius: rippleMask.radius
                    pressed: menuItem.pressed
                    anchor: menuItem
                    // Modern: only while pressed - the block of the chosen or highlighted item is
                    // its colour already, the held ripple laid a grey veil over it the whole time
                    // the list was open (it opens with the chosen item highlighted, a touch does
                    // not move that)
                    active: menuItem.down || (!control.modern && menuItem.highlighted)
                    // Modern: the Material 3 state layer, the text colour at 10 % (as UiButton)
                    color: control.modern ? window.ui.alpha(window.ui.textMain, 0.10) : menuItem.Material.rippleColor
                }
            }

            // Modern: a thin line under the item, inset like the highlight, so the items of a long
            // list (heart rate belts with similar names) do not run together. None under the last
            // item and none around a rounded block (the chosen, the highlighted or the pressed item), it is not cut
            Rectangle {
                visible: control.modern && index < control.count - 1
                         && !control.hasBlock(index) && !control.hasBlock(index + 1)
                y: parent.height - height
                width: parent.width
                height: 1
                color: window.ui.outline
                opacity: 0.6
            }
        }
    }

    indicator: ColorImage {
        x: control.mirrored ? control.padding : control.width - width - control.padding
        y: control.topPadding + (control.availableHeight - height) / 2
        color: control.modern ? window.ui.textMuted
                              : (control.enabled ? control.Material.foreground : control.Material.hintTextColor)
        opacity: control.modern && !control.enabled ? 0.38 : 1
        source: "qrc:/qt-project.org/imports/QtQuick/Controls.2/Material/images/drop-indicator.png"
    }

    contentItem: T.TextField {
        padding: 6
        leftPadding: (control.editable ? 2 : control.mirrored ? 0 : (control.modern ? 16 : 12)) + control.boxInset
        rightPadding: control.editable ? 2 : control.mirrored ? (control.modern ? 16 : 12) : 0

        text: control.editable ? control.editText : control.displayText
        // On a settings page of the modern look the box is as wide as its value. A
        // TextField has no implicit width of its own (Qt 5.15.0 qquicktextfield.cpp:440
        // setImplicitResizeEnabled(false), 307-310), so the box kept 120 of its background and cut
        // a longer value; the width of the text as TextField.qml of Material does (47-48).
        // A list with fitWidestItem (both looks): the widest item, so the box does not change its
        // width with the choice. Elsewhere and in the classic 0, as before
        implicitWidth: control.inTypeScalePage ? contentWidth + leftPadding + rightPadding
                     : control.fitWidestItem ? control.widestItem + leftPadding + rightPadding : 0

        enabled: control.editable
        autoScroll: control.editable
        readOnly: control.down
        inputMethodHints: control.inputMethodHints
        validator: control.validator
        selectByMouse: control.selectTextByMouse

        font: control.font
        color: control.enabled ? control.Material.foreground : control.Material.hintTextColor
        selectionColor: control.Material.accentColor
        selectedTextColor: control.Material.primaryHighlightedTextColor
        verticalAlignment: Text.AlignVCenter

        cursorDelegate: CursorDelegate { }
    }

    background: Rectangle {
        implicitWidth: 120
        implicitHeight: control.Material.buttonHeight

        radius: control.modern ? 12 : control.flat ? 0 : 2
        color: !control.editable ? control.Material.dialogColor : "transparent"

        layer.enabled: !control.modern && control.enabled && !control.editable && control.Material.background.a > 0
        layer.effect: ElevationEffect {
            elevation: control.Material.elevation
        }

        Rectangle {
            visible: control.editable
            y: parent.y + control.baselineOffset
            width: parent.width
            height: control.activeFocus ? 2 : 1
            color: control.editable && control.activeFocus ? control.Material.accentColor : control.Material.hintTextColor
        }

        Ripple {
            clip: control.flat || control.modern
            clipRadius: control.modern ? 12 : control.flat ? 0 : 2
            x: control.editable && control.indicator ? control.indicator.x : 0
            width: control.editable && control.indicator ? control.indicator.width : parent.width
            height: parent.height
            // Modern: no wave, only the pressed tint - Qt 5.15 does not round the wave (see the
            // items of the list)
            pressed: control.modern ? false : control.pressed
            anchor: control.editable && control.indicator ? control.indicator : control
            active: control.pressed || control.visualFocus || control.hovered
            color: control.modern ? window.ui.alpha(window.ui.textMain, 0.10) : control.Material.rippleColor
        }
    }

    popup: T.Popup {
        // iOS: the open and close of the list in the debug log (see the press action above), with the item
        // that has the keyboard focus when it closes and the stack of the call that closes it
        onOpened: if (Qt.platform.os === "ios") console.log("QZ combo list opened:", control.Accessible.name)
        // iOS: VoiceOver sees only the open list, not the page under it (Qt 5.15 shows it the page
        // too, QTBUG-140200): the first item lies where the box is, and VoiceOver gave a touch there
        // to the box, which closed the list. Set before the list is shown (homeform ->
        // ios_accessibility_helper, the swap in ios_app_delegate.mm), dropped when it is closed
        onAboutToShow: if (Qt.platform.os === "ios" && typeof rootItem !== "undefined") rootItem.setAccessibilityModalPopup(control.popup, true)
        onAboutToHide: {
            if (Qt.platform.os !== "ios")
                return
            console.log("QZ combo list closing:", control.Accessible.name,
                        "box focus", control.activeFocus, "focus item", control.Window.activeFocusItem)
            console.trace()
        }
        onClosed: {
            if (Qt.platform.os === "ios" && typeof rootItem !== "undefined")
                rootItem.setAccessibilityModalPopup(control.popup, false)
            control.pressedItemIndex = -1
            control.previousPressedItemIndex = -1
            control.downItemIndex = -1
        }
        y: control.editable ? control.height - 5 : 0
        // As wide as the longest item (long labels were cut off), not narrower than the field
        // and kept inside the window; the height from the item count, the ListView builds its
        // items lazily (#5236)
        width: Math.min(Math.max(control.width, control.widestItem + 32 + control.swatchRoom + leftPadding + rightPadding),
                        control.Window.width - leftMargin - rightMargin)
        height: {
            var room = control.Window.height - topMargin - bottomMargin
            // extraHeight: the notes and headers (noteRole, sectionRole), at the top of the list
            if (!control.modern)
                return Math.min(control.count * control.Material.menuItemHeight + control.extraHeight + topPadding + bottomPadding, room)
            var full = control.count * control.itemHeight + control.extraHeight + topPadding + bottomPadding
            if (full <= room)
                return full
            // Modern, a list longer than the window: the bottom at the middle of an item, so the
            // cut item shows that the list goes on (a whole item at the edge looked like its end)
            var whole = Math.max(0, Math.floor((room - control.extraHeight - topPadding - bottomPadding) / control.itemHeight - 0.5))
            return Math.min((whole + 0.5) * control.itemHeight + control.extraHeight + topPadding + bottomPadding, room)
        }
        transformOrigin: Item.Top
        // Modal, as the menus of the workout history, so a screen reader's touch on an item cannot
        // reach the row under the list; no dim, so it looks as before
        modal: true
        dim: false
        // The window runs under the status and gesture bars (edge to edge) in both looks, a
        // long list pushed to the top hid its first item under the status bar (#5236)
        topMargin: 12 + window.getTopPadding()
        bottomMargin: 12 + window.getBottomPadding()
        leftMargin: 12
        rightMargin: 12

        Material.theme: control.Material.theme
        Material.accent: control.Material.accent
        Material.primary: control.Material.primary

        // A popup takes the window font, not the one of its field (Qt 5.15.0
        // QQuickPopupItemPrivate::resolveFont, qquickpopupitem.cpp:100-105). On a settings page
        // of the modern look the items are Label Large, the field Body Large; elsewhere
        // and in the classic the window font, as before
        font: control.inTypeScalePage ? window.ui.fontOf(control.font, window.ui.labelPx(control.font.pixelSize)) : window.font

        // Modern: the list keeps clear of the rounded corners, the highlight of the first and
        // the last item was a square block in them
        topPadding: control.modern ? 8 : 0
        bottomPadding: control.modern ? 8 : 0

        enter: Transition {
            // Fade in only, no grow from 0.9: Qt 5.15 places the list while it is still scaled
            // down, a long list was fitted to the window at 90% of its height, grew past the
            // bottom edge and jumped up a moment later (#5236). The end values are given (as in
            // Qt 6): Qt 5.15 restores opacity and scale after the exit to what they were when it
            // began, and a list closed during its own opening kept a part of them - opened
            // again, it stayed invisible and took the next tap on an item nobody could see
            PropertyAction { property: "scale"; value: 1.0 }
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; easing.type: Easing.OutCubic; duration: 150 }
        }

        exit: Transition {
            NumberAnimation { property: "opacity"; to: 0.0; easing.type: Easing.OutCubic; duration: 150 }
        }

        contentItem: ListView {
            id: listView
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0

            // sectionRole: the header above a group of items, in the size and colour of the hints of the
            // settings. Not an item of the list, so it cannot be picked
            section.property: control.sectionRole
            section.delegate: Label {
                width: listView.width
                height: section !== "" ? control.sectionHeight : 0
                visible: section !== ""
                // as the text of the items
                leftPadding: 16
                rightPadding: 16
                topPadding: 8
                text: section
                font.pixelSize: window.fontHint
                color: control.modern ? window.ui.textMuted : Material.hintTextColor
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight

                // A thin line above it; modern: the item above has one already
                Rectangle {
                    visible: !control.modern
                    width: parent.width
                    height: 1
                    color: control.Material.dividerColor
                }
            }

            T.ScrollIndicator.vertical: ScrollIndicator { visible: !control.modern }

            // Modern: a scroll bar while the list is open and does not fit - the indicator shows
            // only while the list moves. As the menus of the web pages (qz-modern-select.js): 4 wide,
            // 4 from the edges of the menu, the text colour at 38 %. A template bar, Material's one
            // animates the opacity of its handle; over the menu, not in the clipped list, with
            // another parent Qt does not place it (QQuickScrollBarAttachedPrivate::layoutVertical)
            T.ScrollBar.vertical: T.ScrollBar {
                parent: listView.parent
                z: 1
                x: mirrored ? 4 : parent.width - width - 4
                y: 4
                width: 4
                height: parent.height - 8
                visible: control.modern && size < 1.0
                interactive: false
                // Qt 5.15.0 (Android): a bar that is not interactive still takes touches (fixed in
                // 5.15.2, qtquickcontrols2 b6280dd207) - a touch at the edge of the menu went to the
                // bar instead of the item. A disabled item gets no touches; the bar still follows
                // the list
                enabled: false
                minimumSize: height > 0 ? Math.min(1.0, 24 / height) : 0
                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: window.ui.alpha(window.ui.textMain, 0.38)
                }
            }
        }

        // Classic: Material's popup background as before. Modern: the Material 3 menu container
        // (UiMenuBackground) - Material gave the list the page colour (dialogColor is the
        // window's Material.background), and on a card it looked like a hole in it
        background: Item {
            Rectangle {
                visible: !control.modern
                anchors.fill: parent
                radius: 2
                color: Material.dialogColor

                layer.enabled: visible && control.enabled
                layer.effect: ElevationEffect {
                    elevation: 8
                }
            }
            UiMenuBackground {
                visible: control.modern
                anchors.fill: parent
                color: control.menuColor
            }
        }
    }
}
