import QtQuick 2.7
// Pointer handlers (2.12) by name only: the rest of the page keeps the QtQuick 2.7 types
import QtQuick 2.12 as Handlers
import QtQml 2.15
import QtQuick.Layouts 1.3
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.0
import Qt.labs.settings 1.0
import QtQuick.Dialogs 1.0
import Qt.labs.platform 1.1
import AndroidStatusBar 1.0

//Page {
    ScrollView {
        objectName: "settingsPage"
        // Settings is a vertical page: never let a wide translated child enlarge the viewport.
        contentWidth: availableWidth
        // The page height from the column itself: ScrollView takes it from its only child on its
        // own, but on a phone it stopped following after a turn of the screen - the column grew
        // to 7254 while the page stayed 1310, a section opened after it could not be scrolled
        // Not below heldContentHeight while the page made again after a reset goes back to where
        // the old one was scrolled to (showChangedAfterReset)
        contentHeight: Math.max(column1.implicitHeight, heldContentHeight)
        property real heldContentHeight: 0
        focus: true
        anchors.fill: parent
        anchors.leftMargin: (Qt.platform.os === "android" && AndroidStatusBar.hasWaterfallDisplay) ?
                            AndroidStatusBar.waterfallLeftInset : 0
        anchors.rightMargin: (Qt.platform.os === "android" && AndroidStatusBar.hasWaterfallDisplay) ?
                             AndroidStatusBar.waterfallRightInset : 0
        // Padding, not margins: the text moves in, the scroll bar stays at the edge. Modern look:
        // the page margin of Material 3, 16
        leftPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
        rightPadding: window.ui.modern ? Math.max(16, window.contentSideMargin) : window.contentSideMargin
        // Modern look: the rows (labels, fields, lists) Body Large - the controls of the page
        // inherit it (QQuickControlPrivate::updateFontRecur, also through plain items); the
        // classic keeps the window font, as when nothing is set. A binding, not a Binding element:
        // once the look can be switched on this page, the classic must follow the window font after it
        font: window.ui.modern ? window.ui.rowFont : window.font
        // buttons and lists of this page take Label Large (window.ui.onTypeScalePage)
        readonly property bool typeScalePage: true
        //anchors.bottom: footerSettings.top
        //anchors.bottomMargin: footerSettings.height + 10
        id: settingsPane

        signal peloton_connect_clicked()
        signal intervalsicu_connect_clicked()
        signal intervalsicu_download_todays_workout_clicked()

        property var settingsCatalog: ({ "settings": [], "virtualSettings": [], "pages": [] })
        property var searchableSettings: []
        // The default of every setting by its key, for the switches a virtual setting is made of
        property var settingDefaults: ({})
        property var filteredSettings: []
        property bool settingsCatalogLoaded: false
        property bool settingsCatalogLoading: false
        property string settingsCatalogError: ""
        property bool settingsSearchVisible: false
        property bool settingsSearchActive: false
        property bool settingsSearchPending: false
        // The results list only the settings that differ from their default; the text, if any,
        // narrows that list
        property bool changedOnly: false
        property string initialProfileSettingsSnapshot: ""
        // Where every setting is on the settings pages (settings-index-worker.js), for a search
        // result to open the setting itself
        property var settingsIndex: null
        property bool settingsIndexLoading: false
        readonly property var settingsIndexPages: ["settings.qml", "settings-tiles.qml", "settings-tts.qml",
                                                   "settings-shortcuts.qml", "settings-treadmill-inclination-override.qml",
                                                   "gears.qml", "custominclinationresistance.qml"]
        // A result tapped before the index was built: opened once the index arrives
        property var pendingJump: null
        property var pendingReveal: null
        // The search a result was opened from: back returns to it
        property var searchReturn: null
        // Modern look: the search bar stays on top of the page; once it has scrolled off the top
        // the toolbar shows its search button, which brings the bar back (main.qml). The bottom of
        // the drawn box of the field, not of the row or of the field item: both end with an empty
        // bottom inset, and a short list of results stops scrolling with only that inset in view.
        // contentY is taken no further than the end of the content: a short page pulled up past
        // its end goes back by itself and must not flash the button
        readonly property bool searchBarScrolledAway: window.ui.modern && contentItem !== null &&
            Math.min(contentItem.contentY,
                     contentItem.originY + contentItem.contentHeight + contentItem.bottomMargin - contentItem.height) >
                settingsSearchBar.y + settingsSearchTextField.y +
                settingsSearchTextField.height - settingsSearchTextField.bottomInset
        // The glow of the last jump: gone at once when back returns to the results
        property var activeGlow: null
        // Set while back puts the old query into the field: its onDisplayTextChanged must not search
        property bool restoringSearch: false
        // Modern look, "Changed": the section whose Reset section is being confirmed
        property string resetSectionName: ""

        // The sources of the settings pages, read once and parsed off the GUI thread
        function loadSettingsIndex() {
            if (settingsIndex || settingsIndexLoading)
                return
            settingsIndexLoading = true
            var pages = []
            var left = settingsIndexPages.length
            settingsIndexPages.forEach(function (file) {
                var xhr = new XMLHttpRequest()
                xhr.open("GET", "qrc:/" + file)
                xhr.onreadystatechange = function () {
                    if (xhr.readyState !== XMLHttpRequest.DONE)
                        return
                    pages.push({ file: file, source: (xhr.status === 200 || xhr.status === 0) ? xhr.responseText : "" })
                    if (--left === 0)
                        settingsIndexWorker.sendMessage({ pages: pages })
                }
                xhr.send()
            })
        }

        WorkerScript {
            id: settingsIndexWorker
            source: "settings-index-worker.js"
            onMessage: {
                settingsPane.settingsIndex = messageObject.map
                settingsPane.settingsIndexLoading = false
                // "Changed" waits for the index to list the settings in the order of the pages
                if (settingsPane.changedOnly)
                    settingsPane.updateFilteredSettings()
                if (settingsPane.pendingJump) {
                    var entry = settingsPane.pendingJump
                    settingsPane.pendingJump = null
                    settingsPane.jumpToSetting(entry)
                }
            }
        }

        function pageTitleOf(file) {
            var pages = settingsCatalog.pages || []
            for (var i = 0; i < pages.length; i++)
                if (pages[i].target === file)
                    return computeTranslatedName(pages[i])
            return file
        }

        // The translation context of a page: its file without ".qml"
        function pageContextOf(file) {
            return file.slice(-4) === ".qml" ? file.slice(0, -4) : file
        }

        // Modern look, the path of a result: "Page ‚Ä∫ Section ‚Ä∫ Subsection" of the setting; the
        // catalog's nearest group until the index is ready or when the setting is not on these
        // pages. A section shown as a card (a tile on the Tiles page: its switch, colour, % and
        // presets) belongs to the section above it: one block of tiles in "Changed", not a block
        // of one card per tile; the card says which tile (modernTitle). A switch in the header of
        // a plain section (Enable Virtual Device) stays in that section, with the settings it
        // turns on
        function sectionOf(entry) {
            var where = settingsIndex ? settingsIndex[entry.key] : null
            // A setting made of others ("Specific Model": a picker over one switch per model) has
            // no control of its own on the pages: the section of the first of them, where
            // pagePositionOf puts it - not a block of its own next to its section
            if (!where && settingsIndex) {
                var persistent = settingsCatalog.settings || []
                for (var v = 0; v < persistent.length; v++) {
                    if (persistent[v].virtualParent !== entry.key)
                        continue
                    var part = settingsIndex[persistent[v].key]
                    if (part && part.pos && (!where || part.pos < where.pos))
                        where = part
                }
            }
            if (!where)
                return parentDisplayName(entry)
            var context = pageContextOf(where.file)
            var parts = []
            if (where.file !== "settings.qml")
                parts.push(pageTitleOf(where.file))
            var levels = where.card !== undefined ? Math.min(where.chain.length, where.card) : where.chain.length
            for (var i = 0; i < levels; i++)
                parts.push(qsTranslate(context, where.chain[i]))
            return parts.length > 0 ? parts.join(" ‚Ä∫ ") : parentDisplayName(entry)
        }

        // Modern look, the title of a result: inside a card section that sectionOf leaves out,
        // the card's title before it ("METS: order index"), except for the card's own switch,
        // whose title already is the card's
        function modernTitle(entry) {
            var title = searchTitle(entry)
            var where = settingsIndex ? settingsIndex[entry.key] : null
            if (!where || where.card === undefined || where.card >= where.chain.length ||
                    (where.own && where.card === where.chain.length - 1))
                return title
            return qsTranslate(pageContextOf(where.file), where.chain[where.card]) + ": " + title
        }

        // The look of the modern interface (see the declarations of the ui_ keys in the Settings
        // below): kept by main.qml, which applies it at once
        readonly property var uiOptionKeys: ["ui_modern", "ui_theme", "ui_accent", "ui_theme_mode"]
        function isUiOption(key) {
            return uiOptionKeys.indexOf(key) >= 0
        }
        // Into main.qml, which applies it at once, and into this page's copy as well: a change
        // of any setting makes this page's Settings write all its properties (Qt.labs.settings
        // 5.15), and a stale copy would bring the old look back after a restart. Into the store
        // at once too: both copies write a change only a moment later, and a page made again
        // in between (the language, a reset in "Changed": stackView.replace) would read the old
        // look there and write it back with its next change
        function setUiOption(key, value) {
            // "As on the phone" takes the night mode of the phone as it is now
            if (key === "ui_theme_mode")
                window.ui.refreshSystemTheme()
            window.ui.setOption(key, value)
            settings[key] = value
            settings.setValue(key, value)
        }

        // Modern look, "Changed": the changed settings listed in the block of one section, and
        // their reset. The listed ones only, as Reset all: with a text in the field the block
        // shows the ones matching it, and a setting not shown is not reset
        function changedIn(section) {
            var list = []
            for (var i = 0; i < filteredSettings.length; i++)
                if (sectionOf(filteredSettings[i]) === section)
                    list.push(filteredSettings[i])
            return list
        }

        function resetSection(section) {
            var list = changedIn(section)
            reopenFloatingIf(resetEntries(list))
            showResetDone(qsTr("Settings reset: %1").arg(list.length))
        }

        function findItem(item, predicate) {
            if (!item)
                return null
            var kids = item.children
            for (var i = 0; i < kids.length; i++) {
                if (predicate(kids[i]))
                    return kids[i]
                var found = findItem(kids[i], predicate)
                if (found)
                    return found
            }
            return null
        }

        function normalizedLabel(text) {
            return String(text).replace(/:\s*$/, "").trim().toLowerCase()
        }

        function settingLabels(entry, context) {
            var name = entry.name || entry.key
            return [name, qsTranslate(context, name), qsTranslate(context, name + ":"), entry._translatedName || ""]
                .map(normalizedLabel)
        }

        // A section title without its emoji ("Maps üó∫Ô∏è") for a message
        function plainTitle(text) {
            return window.ui.plainTitle(text)
        }

        // A text field keeps the focus (and the keyboard) until another control takes it
        function dropTextFocus() {
            var item = window.activeFocusItem
            if (item && item.cursorPosition !== undefined) {
                item.focus = false
                Qt.inputMethod.hide()
            }
        }

        // A drag of the page puts the on-screen keyboard away: it covers the lower search results. A
        // tap on the field brings it back. A drag starts even when the results are shorter than the
        // page (it overshoots), while a mouse wheel or a contentY set by the code starts none. Only
        // while the keyboard is up: a trackpad scroll on a Mac is a drag too, and there the field
        // keeps its focus.
        Connections {
            target: settingsPane.contentItem
            function onDragStarted() {
                if (Qt.inputMethod.visible)
                    settingsPane.dropTextFocus()
            }
        }

        // A tap on empty space of the page (between the sections, beside a description, below the
        // last search result) drops the focus too, as in other apps: nothing there ever takes it.
        // An item of the Flickable behind its content, as big as the page - not a handler declared
        // here: the Flickable gives such a handler to its content item (addPointerHandler,
        // qquickflickable.cpp), which is only as tall as the content, and a tap below a short list
        // of results would miss it. The content is above this item, so a tap on a switch, a field
        // or a section goes to that control as before; the grab of the handler is passive and the
        // Flickable filters the touches of its children, so a drag still scrolls the page.
        Item {
            parent: settingsPane.contentItem
            anchors.fill: parent
            z: -1
            Handlers.TapHandler {
                onTapped: settingsPane.dropTextFocus()
            }
        }

        function currentSearch(viaPush) {
            return { query: settingsSearchTextField.displayText, changedOnly: changedOnly,
                     results: filteredSettings, scroll: contentItem.contentY, viaPush: viaPush,
                     modern: window.ui.modern }
        }

        // A page among the results ("Wahoo Options"): back from it lands on the results
        function openPageResult(entry) {
            // A setting tapped before the index came must not open over this page later
            pendingJump = null
            // Kept for back only after the field lost the focus (see jumpToSetting)
            var kept = currentSearch(true)
            // Or the search field takes the focus back with the keyboard on the way back
            dropTextFocus()
            stackView.push(entry.target, { settings: settings })
            searchReturn = kept
        }

        // A search result opens the setting itself: its page, its sections, scrolled to it and
        // lit for a moment. Without a label to find, the innermost section is shown.
        function jumpToSetting(entry) {
            // The index is built in the background: without it the jump knows no section
            if (!settingsIndex) {
                pendingJump = entry
                loadSettingsIndex()
                return
            }
            var where = settingsIndex[entry.key] || null
            // A setting made of others ("Specific Model": a picker over one switch per model) is
            // not on the page by its own key: it stands where the settings it is made of are
            if (!where) {
                var persistent = settingsCatalog.settings || []
                for (var v = 0; v < persistent.length && !where; v++)
                    if (persistent[v].virtualParent === entry.key)
                        where = settingsIndex[persistent[v].key] || null
            }
            // A setting the index does not place on any page (a page or the whole index could not
            // be read): the results stay, the tap says why
            if (!where) {
                toast.show(qsTr("This setting was not found on the settings pages"))
                return
            }
            var page = settingsPane
            var context = "settings"
            // A word still being composed (underlined) is committed when the field is cleared or
            // loses the focus below, and the commit comes as textEdited, which forgets the search
            // kept for back. So the search is taken here and kept only after that
            var kept = currentSearch(false)
            if (where.file !== "settings.qml") {
                kept.viaPush = true
                stackView.push(where.file, { settings: settings })
                page = stackView.currentItem
                context = where.file.replace(/\.qml$/, "")
            }
            // The filter is kept in searchReturn: back brings it up with its results
            changedOnly = false
            // clear(): a word still being composed goes too (see the clear button)
            settingsSearchTextField.clear()
            // With the filter on and no text the line above changes nothing: the results are
            // closed here, or the page under them stays hidden and the setting is not found
            settingsSearchActive = false
            settingsSearchPending = false
            dropTextFocus()
            // Opened from outside (openSetting): back leaves the page, there is no search to bring up
            searchReturn = entry.fromOutside ? null : kept

            var container = page.contentItem
            var switchedOff = null
            var opened = []
            for (var i = 0; i < where.chain.length; i++) {
                var wanted = qsTranslate(context, where.chain[i])
                var english = where.chain[i]
                // Starts with: some titles carry a medal emoji after the translated text
                var section = findItem(container, function (item) {
                    return item.isOpen !== undefined && item.accordionContent !== undefined &&
                           typeof item.title === "string" &&
                           (item.title.indexOf(wanted) === 0 || item.title.indexOf(english) === 0)
                })
                if (!section)
                    break
                // A section that is a switched-off setting itself (Wahoo direct connect): opened
                // by force it showed its switch as on. It is lit instead, to be turned on first
                if (section.linkedBoolSetting && !section.isOpen) {
                    switchedOff = section
                    break
                }
                if (!section.isOpen)
                    opened.push(section)
                section.isOpen = true
                container = section
            }
            var names = settingLabels(entry, context)
            function named(item) {
                // The unit a label carries on the page ("Bike Weight (kg)") is not in the name
                return typeof item.text === "string" && item.text.length > 0 &&
                       (names.indexOf(normalizedLabel(item.text)) >= 0 ||
                        namedWithWideUnit(item.text) ||
                        names.indexOf(normalizedLabel(item.text.replace(/\s*\([^()]*\)\s*:?\s*$/, ""))) >= 0)
            }
            // Japanese and Chinese put the unit in a full-width bracket, "„Éê„Ç§„ÇØÈáçÈáèÔºàkgÔºâ". Only the
            // unit of this setting is dropped: "„Ç±„Ç§„Éá„É≥„Çπ„Çª„É≥„Çµ„ÉºÔºà„Éà„É¨„ÉÉ„Éâ„Éü„É´Ôºâ" is another setting
            function namedWithWideUnit(text) {
                var unit = searchUnit(entry)
                var bracket = text.lastIndexOf("Ôºà")
                if (unit.length === 0 || bracket <= 0 ||
                        normalizedLabel(text.substring(bracket)) !== normalizedLabel("Ôºà" + unit + "Ôºâ"))
                    return false
                return names.indexOf(normalizedLabel(text.substring(0, bracket))) >= 0
            }
            var target = switchedOff ? switchedOff : findItem(container, function (item) {
                return item.visible && named(item)
            })
            // A setting its page hides with the current values ("Use kg for weight" shows only
            // with miles on) - the whole section was lit instead. Back to the results, the
            // sections opened on the way closed again
            if (!target && findItem(container, named)) {
                for (var k = 0; k < opened.length; k++)
                    opened[k].isOpen = false
                if (kept.viaPush)
                    stackView.pop()
                else if (searchReturn)
                    restoreSearch()
                toast.show(qsTr("Hidden on its page with the current settings"))
                return
            }
            // The fields of a switched-off section are not on the page yet
            if (switchedOff)
                toast.show(qsTr("Turn on ‚Äú%1‚Äù to change this setting").arg(plainTitle(switchedOff.title)))
            pendingReveal = { flickable: page.contentItem, target: target || container }
            revealTimer.restart()
        }

        // Back (main.qml navigateBack) after a result was opened on this page: the results again
        function handleBack() {
            if (!searchReturn)
                return false
            restoreSearch()
            return true
        }

        function restoreSearch() {
            if (activeGlow)
                activeGlow.destroy()
            activeGlow = null
            var back = searchReturn
            searchReturn = null
            // Classic look: the search bar may have been closed with its button meanwhile
            settingsSearchVisible = true
            restoringSearch = true
            settingsSearchTextField.text = back.query
            restoringSearch = false
            changedOnly = back.changedOnly
            settingsSearchActive = back.query.trim().length > 0 || back.changedOnly
            settingsSearchPending = false
            filteredSettings = back.results
            // "Changed" may differ now (the setting just opened was edited): that list is rebuilt;
            // so are the results when the look was switched meanwhile (the classic look leaves
            // out the rows of the modern one)
            if (changedOnly || back.modern !== window.ui.modern)
                updateFilteredSettings()
            // After the list is laid out again
            contentItem.contentY = 0
            Qt.callLater(function () {
                contentItem.contentY = Math.max(0, Math.min(back.scroll, contentItem.contentHeight - contentItem.height))
            })
        }

        // A result on another page (Tiles...): back from it lands on the results. A result on
        // this page is forgotten once another page opens over it, or coming back from that
        // page would bring the old search up
        StackView.onActivated: {
            if (searchReturn && searchReturn.viaPush)
                restoreSearch()
        }
        // Another page coming on top: a result tapped before the index came must not open over
        // it. At the start of the transition - deactivated comes only at its end
        StackView.onDeactivating: pendingJump = null
        StackView.onDeactivated: {
            if (searchReturn && !searchReturn.viaPush)
                searchReturn = null
        }

        function revealPending() {
            var reveal = pendingReveal
            pendingReveal = null
            if (!reveal || !reveal.flickable || !reveal.target)
                return
            var flickable = reveal.flickable
            var target = reveal.target
            // The whole row when the label sits in one (label, field, OK). A row only: a switch
            // in a small column with its description was lit with all of it
            var row = (target.parent && String(target.parent).indexOf("Row") >= 0 &&
                       target.parent.height > target.height && target.parent.height < 200)
                      ? target.parent : target
            // Modern look: the title of a switch section (a tile named as its setting, "Heart")
            // was lit alone, a thin bar without its switch. A tile card is lit whole like the
            // tiles whose name differs from the title, a section inside a page - its switch row
            if (target.objectName === "accordionTitle") {
                row = target.parent
                for (var up = target.parent; up; up = up.parent) {
                    if (up.modernCard !== undefined) {
                        if (up.modernCard)
                            row = up
                        break
                    }
                }
            }
            var at = row.mapToItem(flickable.contentItem, 0, 0)
            flickable.contentY = Math.max(0, Math.min(at.y - 96, flickable.contentHeight - flickable.height))
            // Nothing to light when not even a section was found: the whole page would glow
            if (target === flickable)
                return
            // On the flickable, not in its content: a ScrollView takes the content height from
            // the only child of the content, a second child would zero it and throw the page to
            // the top. So the highlight follows the scroll itself.
            // The glow of a result opened just before is let go: it lies over another row now
            if (activeGlow)
                activeGlow.letGo()
            activeGlow = settingHighlight.createObject(flickable, { flickable: flickable, row: row,
                                                                    lit: reveal.lit !== false })
        }

        Timer {
            id: revealTimer
            // The sections just opened have to be laid out before the position is read
            interval: 250
            onTriggered: settingsPane.revealPending()
        }

        Component {
            id: settingHighlight
            Rectangle {
                id: glow
                property Item flickable
                property Item row
                property int ticks: 0
                // false: only the scroll to the row, without the glow (back on the language row
                // after the language changed - nothing was searched)
                property bool lit: true
                radius: 12
                // The sections above are still opening (their height animates) when the row is
                // first measured: the row moves after it, so the glow and the scroll follow it
                function follow() {
                    if (!flickable || !row)
                        return
                    ticks++
                    // The finger wins: once the page is moved the glow stops scrolling it and goes.
                    // Only a drag, a flick or the wheel moves it: contentY set here does not
                    // (QQuickFlickable::setContentY, movementStarting)
                    if (flickable.dragging || flickable.moving)
                        letGo()
                    if (ticks <= 20) {
                        var at = row.mapToItem(flickable.contentItem, 0, 0).y
                        flickable.contentY = Math.max(0, Math.min(at - 96, flickable.contentHeight - flickable.height))
                    }
                    // Modern look: the whole frame of the setting - its label, control and
                    // description - or the whole card of a tile, with their corners: M3 lights a
                    // list item whole, and a bar over the label alone cut the frame across
                    var shape = window.ui.modern ? (row.modernCard === true ? row : settingFrameOf(row)) : null
                    if (shape) {
                        var p = shape.mapToItem(flickable, 0, 0)
                        x = p.x
                        y = p.y
                        width = shape.width
                        height = shape.height
                        radius = shape === row ? row.cardRadius : shape.radius
                        return
                    }
                    radius = 12
                    // Around the row itself, a little wider than its text, which starts at its
                    // very edge; a lone label is as wide as its text: up to the same indent on the
                    // right
                    var pos = row.mapToItem(flickable, 0, 0)
                    var w = row.width < flickable.width * 0.6 ? flickable.width - 2 * pos.x
                                                              : Math.min(row.width, flickable.width - 2 * pos.x)
                    if (w < row.width / 2)
                        w = row.width
                    // A title label: without the space it keeps above itself, and with the
                    // control it names right under it ("FTMS Bike:" over its list and OK)
                    var top = pos.y
                    var bottom = pos.y + row.height
                    if (String(row).indexOf("Label") >= 0) {
                        if (row.topPadding > 0)
                            top += row.topPadding
                        var next = nextShown(row)
                        if (next && next.text === undefined) {
                            var nextPos = next.mapToItem(flickable, 0, 0)
                            if (nextPos.y >= top && nextPos.y - bottom < 24)
                                bottom = Math.max(bottom, nextPos.y + next.height)
                        }
                    }
                    x = Math.max(0, pos.x - 6)
                    width = Math.min(pos.x + w + 6, flickable.width) - x
                    y = top - 2
                    height = bottom - top + 4
                }
                // The frame UiSettingFrames draws around the setting the item is part of, null when
                // there is none. The frames lie next to the content of a section, made by a Loader
                // of their own: looked for among the siblings of every item up from the row
                function settingFrameOf(item) {
                    for (var up = item ? item.parent : null; up && up !== flickable; up = up.parent) {
                        var kids = up.children
                        for (var i = 0; i < kids.length; i++) {
                            var k = kids[i]
                            var frames = k.frameOf !== undefined ? k
                                       : (k.item && k.item.frameOf !== undefined ? k.item : null)
                            if (!frames)
                                continue
                            var frame = frames.frameOf(item)
                            if (frame)
                                return frame
                        }
                    }
                    return null
                }
                function nextShown(item) {
                    var siblings = item.parent ? item.parent.children : []
                    for (var i = 0; i < siblings.length; i++) {
                        if (siblings[i] !== item)
                            continue
                        for (var j = i + 1; j < siblings.length; j++)
                            if (siblings[j].visible && siblings[j].height > 0)
                                return siblings[j]
                    }
                    return null
                }
                Component.onCompleted: follow()
                Timer { interval: 40; repeat: true; running: true; onTriggered: glow.follow() }
                color: lit ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.22) : "transparent"
                // A beat of the motion, not a wait for anything: lit at once, the glow came together with
                // the jump and the keyboard going down, while the eye was still on the move. So it comes in
                // a moment after the jump (Android Settings lights a found preference the same way,
                // after a delay and with a fade), is held for the eye to find the row, and let go
                opacity: 0
                SequentialAnimation {
                    id: life
                    running: true
                    PauseAnimation { duration: 300 }
                    NumberAnimation { target: glow; property: "opacity"; to: 1; duration: 200; easing.type: Easing.OutCubic }
                    PauseAnimation { duration: 2000 }
                    ScriptAction { script: glow.letGo() }
                }
                SequentialAnimation {
                    id: fadeOut
                    NumberAnimation { target: glow; property: "opacity"; to: 0; duration: 400; easing.type: Easing.InQuad }
                    ScriptAction { script: glow.destroy() }
                }
                // Out, and the page no longer brought back to the row: a field touched while the page
                // is still being scrolled to the row scrolls the page its own way
                function letGo() {
                    ticks = 1000
                    if (fadeOut.running)
                        return
                    life.stop()
                    fadeOut.start()
                }
                // A touch anywhere on the page lets the glow go as well: the setting is found, the
                // glow would only lie over what the finger does next. It only lurks: a PointHandler
                // takes a passive grab and leaves the touch unaccepted, so it still reaches the
                // switch or field under it (qquickpointhandler.cpp, handleEventPoint)
                Item {
                    x: -glow.x
                    y: -glow.y
                    width: glow.flickable ? glow.flickable.width : 0
                    height: glow.flickable ? glow.flickable.height : 0
                    Handlers.PointHandler {
                        onActiveChanged: {
                            if (active)
                                glow.letGo()
                        }
                    }
                }
            }
        }

        function showSettingsSearch() {
            settingsSearchVisible = true
            loadSettingsCatalog()
            // The search bar is the top row of the page: bring it into view from any scroll
            // position (after a result was opened the page is deep in a section)
            if (settingsPane.contentItem)
                settingsPane.contentItem.contentY = 0
            // A search again: the glow of the setting found last time has done its part (the button of
            // the bar is no touch on the page, it would stay to the end of its time)
            if (activeGlow)
                activeGlow.letGo()
            Qt.callLater(function() {
                settingsSearchTextField.forceActiveFocus()
            })
        }

        function hideSettingsSearch() {
            // Classic look: the search closed is done with, back no longer brings its results up, a result
            // tapped before the index came no longer opens
            searchReturn = null
            pendingJump = null
            settingsSearchDebounceTimer.stop()
            changedOnly = false
            // clear(): a word still being composed goes too (see the clear button)
            settingsSearchTextField.clear()
            settingsSearchVisible = false
            settingsSearchActive = false
            settingsSearchPending = false
            filteredSettings = []
        }

        function openGarminSection() {
            garminOptionsAccordion.isOpen = true
            scrollTimer.start()
        }

        // Opened from outside (the hint that an iConsole console is a bike or an elliptical): one setting by its
        // key, as a search result opens it. The catalog comes in the background: the key waits for it
        property string pendingSettingKey: ""
        function openSetting(key) {
            if (!settingsCatalogLoaded) {
                pendingSettingKey = key
                loadSettingsCatalog()
                return
            }
            var list = settingsCatalog.settings || []
            for (var i = 0; i < list.length; i++) {
                if (list[i].key === key) {
                    // A copy that says where it came from: the mark goes with the jump, also when the jump waits
                    // for the index (pendingJump) and is dropped there
                    jumpToSetting(Object.assign({}, list[i], { fromOutside: true }))
                    return
                }
            }
            toast.show(qsTr("This setting was not found on the settings pages"))
        }

        // A section that opens by itself: the open state of a section with a switch
        // (AccordionCheckElement) is the value of its setting, which the new page reads anew
        function isPlainSection(item) {
            return item.isOpen !== undefined && item.accordionContent !== undefined &&
                   item.linkedBoolSetting === undefined
        }

        // The sections of a page in page order, open or not: a new page opens the same ones
        function sectionStates(item, states) {
            var kids = item ? item.children : []
            for (var i = 0; i < kids.length; i++) {
                if (isPlainSection(kids[i]))
                    states.push(kids[i].isOpen)
                sectionStates(kids[i], states)
            }
            return states
        }

        function openSections(item, states, at) {
            var kids = item ? item.children : []
            for (var i = 0; i < kids.length; i++) {
                if (isPlainSection(kids[i])) {
                    if (at < states.length && kids[i].isOpen !== states[at])
                        kids[i].isOpen = states[at]
                    at++
                }
                at = openSections(kids[i], states, at)
            }
            return at
        }

        // The language changes at once. The page is made again: the texts it built once (search
        // names, lists of choices) come in the new language. It opens on the same sections, at
        // the language row.
        function applyAppLanguage(language) {
            var states = sectionStates(contentItem, [])
            var snapshot = initialProfileSettingsSnapshot
            var restartToApply = window.settings_restart_to_apply
            // Settings writes a change only after a delay: the new page would read the old language
            settings.setValue("app_language", language)
            rootItem.setAppLanguage(language)
            // The context of this page goes with the replace: its names (window, toast) no longer
            // resolve after it, so the new page does the rest
            var page = stackView.replace("settings.qml", {}, StackView.Immediate)
            page.showAppLanguage(states, snapshot, restartToApply)
        }

        function showAppLanguage(states, snapshot, restartToApply) {
            // Set by this page when it was made: what was changed before still counts
            initialProfileSettingsSnapshot = snapshot
            window.settings_restart_to_apply = restartToApply
            toast.show(qsTr("Setting saved!"))
            openSections(contentItem, states, 0)
            var label = qsTr("App Language:")
            // Scrolled to, not lit: the glow is for a setting opened from the search
            pendingReveal = { flickable: contentItem, lit: false,
                              target: findItem(contentItem, function (item) { return item.text === label }) }
            revealTimer.restart()
        }

        function profileSettingsSnapshot() {
            var values = []
            for (var key in settings) {
                // The look applies at once: a change of it alone does not bring up the reminder
                // to save the profile
                if (isUiOption(key))
                    continue
                var value = settings[key]
                if (typeof value === "boolean" || typeof value === "number" || typeof value === "string")
                    values.push(key + "=" + String(value))
            }
            values.sort()
            return values.join("\n")
        }

        function profileSaveReminderNeeded() {
            return settings.profile_name.length > 0 &&
                   settings.profile_name !== "default" &&
                   initialProfileSettingsSnapshot.length > 0 &&
                   initialProfileSettingsSnapshot !== profileSettingsSnapshot()
        }

        // main.qml, back from the settings: a setting switched and switched back still raised the
        // restart question, though the settings are as they were. Without a snapshot - changed
        function settingsChangedSinceOpen() {
            return initialProfileSettingsSnapshot.length === 0 ||
                   initialProfileSettingsSnapshot !== profileSettingsSnapshot()
        }

        Component.onCompleted: {
            initialProfileSettingsSnapshot = profileSettingsSnapshot()
            window.settings_restart_to_apply = false
        }

        // Strip the RSSI proximity suffix (e.g. " (75%)") before saving device names
        function stripRssi(deviceName) {
            return deviceName.replace(/ \(\d+%\)$/, "")
        }

        function loadSettingsCatalog() {
            // The modern look shows its search bar on the page without showSettingsSearch (the toolbar
            // button calls it only once the bar has scrolled away): the index comes with the catalog,
            // on the first search or "Changed"
            loadSettingsIndex()
            if (settingsCatalogLoaded || settingsCatalogLoading)
                return

            settingsCatalogLoading = true
            settingsCatalogError = ""

            var xhr = new XMLHttpRequest()
            xhr.open("GET", "qrc:/settings-catalog.json")
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE)
                    return

                settingsCatalogLoading = false
                var catalog = null
                if (xhr.status === 200 || xhr.status === 0) {
                    try {
                        catalog = JSON.parse(xhr.responseText)
                        // "null" parses too: no catalog all the same
                        if (!catalog)
                            throw "empty catalog"
                    } catch (e) {
                        settingsCatalogError = "Unable to parse settings catalog"
                        console.log(settingsCatalogError + ": " + e)
                    }
                } else {
                    settingsCatalogError = "Unable to load settings catalog"
                    console.log(settingsCatalogError + ": " + xhr.status)
                }
                if (catalog) {
                    settingsCatalog = catalog
                    settingsCatalogLoaded = true
                    settingsCatalogError = ""
                    // Apart from the parsing: a failure here is not a broken catalog
                    try {
                        buildSearchableSettings()
                    } catch (e) {
                        settingsCatalogError = "Unable to build the settings list"
                        console.log(settingsCatalogError + ": " + e)
                    }
                    if (pendingSettingKey.length > 0) {
                        var key = pendingSettingKey
                        pendingSettingKey = ""
                        openSetting(key)
                    }
                } else if (pendingSettingKey.length > 0) {
                    // No catalog, no place of the setting: said, not a page opened at its top in silence
                    pendingSettingKey = ""
                    toast.show(qsTr("This setting was not found on the settings pages"))
                }
            }
            xhr.send()
        }

        function buildSearchableSettings() {
            var items = []
            var virtualSettings = settingsCatalog.virtualSettings || []
            var persistentSettings = settingsCatalog.settings || []
            var pages = settingsCatalog.pages || []

            for (var i = 0; i < virtualSettings.length; i++) {
                virtualSettings[i].catalogKind = "virtual"
                items.push(virtualSettings[i])
            }

            var defaults = {}
            for (var d = 0; d < persistentSettings.length; d++)
                defaults[persistentSettings[d].key] = persistentSettings[d].defaultValue
            settingDefaults = defaults

            for (var j = 0; j < persistentSettings.length; j++) {
                if (persistentSettings[j].control === "virtualOption")
                    continue
                if (!persistentSettings[j].visible)
                    continue
                if (settingsPane.isTileOrderSetting(persistentSettings[j]))
                    continue
                persistentSettings[j].catalogKind = "setting"
                items.push(persistentSettings[j])
            }

            for (var k = 0; k < pages.length; k++) {
                if (!pages[k].visible)
                    continue
                pages[k].catalogKind = "page"
                items.push(pages[k])
            }

            for (var t = 0; t < items.length; t++) {
                items[t]._translatedName = computeTranslatedName(items[t])
                items[t]._translatedDescription = computeTranslatedDescription(items[t])
            }

            searchableSettings = items
            if (settingsSearchActive && settingsSearchPending && settingsSearchDebounceTimer.running)
                return

            updateFilteredSettings()
        }

        function isTileOrderSetting(entry) {
            return entry && entry.key && entry.key.indexOf("tile_") === 0 && entry.key.lastIndexOf("_order") === entry.key.length - 6
        }

        // QML contexts where the labels of the settings pages are translated
        readonly property var translationContexts: [
            "settings", "settings-tiles", "settings-tts",
            "settings-shortcuts", "settings-treadmill-inclination-override",
            "custominclinationresistance", "homeform", "gears"
        ]

        // Catalog texts that no settings page shows: listed here only so that lupdate takes them
        // into the settings context and the search can show them translated
        readonly property var catalogOnlyTexts: [
            QT_TR_NOOP("Configure how virtual-app inclination maps to bike resistance."),
            QT_TR_NOOP("Use a custom mapping when QZ converts virtual-app inclination into resistance."),
            QT_TR_NOOP("One inclination|resistance pair per line. QZ interpolates between points and clamps outside the configured range."),
            QT_TR_NOOP("Life Fitness account username used for the service sign-in. Stored locally and never written to debug logs."),
            QT_TR_NOOP("Life Fitness account password used for the service sign-in. Stored locally and never written to debug logs."),
            QT_TR_NOOP("Camera Action"),
            QT_TR_NOOP("Emote Action"),
            QT_TR_NOOP("Wattbike Emulator"),
            QT_TR_NOOP("Power Chart Position"),
            QT_TR_NOOP("Heart Rate Chart Position"),
            QT_TR_NOOP("Resistance vs Target Resistance Chart Position"),
            QT_TR_NOOP("Peloton Resistance Chart Position"),
            QT_TR_NOOP("Cadence Chart Position"),
            QT_TR_NOOP("Power Distribution Chart Position"),
            QT_TR_NOOP("Speed and Inclination Chart Position"),
            QT_TR_NOOP("Heart Rate Distribution Chart Position"),
            QT_TR_NOOP("Power Curve Chart Position"),
            QT_TR_NOOP("Pace Chart Position"),
            QT_TR_NOOP("Numeric position of this chart in Workout History. Reorder using the up and down buttons in General UI Options.")
        ]

        // Try to find a translation for a catalog entry name by probing common QML contexts.
        // Returns the translated string if found, or the original name as fallback.
        function computeTranslatedName(entry) {
            var name = entry.name || entry.key
            if (!name) return name
            var contexts = translationContexts
            for (var i = 0; i < contexts.length; i++) {
                // Try with trailing colon (common label pattern "Foo:")
                var withColon = qsTranslate(contexts[i], name + ":")
                if (withColon !== name + ":") return withColon.replace(/:$/, "").trim()
                // Try without colon
                var plain = qsTranslate(contexts[i], name)
                if (plain !== name) return plain
                // A label with its unit filled in on the page: "Bike Weight (%1)", cut before the
                // bracket of the unit, a full-width one in Japanese and Chinese. The unit is added
                // back by searchTitle()
                var withUnit = qsTranslate(contexts[i], name + " (%1)")
                if (withUnit !== name + " (%1)") {
                    var unitAt = withUnit.indexOf("%1")
                    var bracket = Math.max(withUnit.lastIndexOf("(", unitAt), withUnit.lastIndexOf("Ôºà", unitAt))
                    return (bracket >= 0 ? withUnit.substring(0, bracket) : withUnit.replace("%1", "")).trim()
                }
            }
            return name
        }

        // The same for the description: the catalog keeps the English text of the hint under
        // the setting on its page, so its translation is found in the same contexts.
        // Empty when there is none.
        function computeTranslatedDescription(entry) {
            var text = entry.description
            if (!text) return ""
            var contexts = translationContexts
            for (var i = 0; i < contexts.length; i++) {
                var translated = qsTranslate(contexts[i], text)
                if (translated !== text) return translated
            }
            return ""
        }

        function searchableText(entry) {
            var parts = [
                entry.key,
                entry.name,
                entry._translatedName,
                entry.description,
                entry._translatedDescription,
                entry.parent,
                parentDisplayName(entry),
                entry.type,
                entry.control,
                entry.target
            ]

            if (entry.options) {
                if (entry.options.values) {
                    for (var i = 0; i < entry.options.values.length; i++)
                        parts.push(entry.options.values[i])
                } else if (entry.options.length !== undefined) {
                    for (var j = 0; j < entry.options.length; j++) {
                        parts.push(entry.options[j].label)
                        parts.push(entry.options[j].sets)
                    }
                }
            }

            return parts.join(" ").toLowerCase()
        }

        function catalogEntryNameByKey(key) {
            var persistentSettings = settingsCatalog.settings || []
            for (var i = 0; i < persistentSettings.length; i++) {
                if (persistentSettings[i].key === key)
                    return persistentSettings[i].name || key
            }

            var virtualSettings = settingsCatalog.virtualSettings || []
            for (var j = 0; j < virtualSettings.length; j++) {
                if (virtualSettings[j].key === key)
                    return virtualSettings[j].name || key
            }

            return key
        }

        function parentDisplayName(entry) {
            if (!entry.parent)
                return qsTr("General")
            var name = catalogEntryNameByKey(entry.parent)
            return computeTranslatedName({name: name, key: entry.parent}) || name
        }

        // Where a setting stands on the pages (pos of settings-index-worker.js), "" when unknown.
        // A setting made of others ("Specific Model": a picker over one switch per model) stands
        // where the first of them on the pages does (jumpToSetting opens the first of them in the
        // catalog: the same section)
        function pagePositionOf(entry) {
            if (!settingsIndex)
                return ""
            var where = settingsIndex[entry.key]
            if (where && where.pos)
                return where.pos
            var first = ""
            var persistent = settingsCatalog.settings || []
            for (var v = 0; v < persistent.length; v++) {
                if (persistent[v].virtualParent !== entry.key)
                    continue
                var part = settingsIndex[persistent[v].key]
                if (part && part.pos && (first === "" || part.pos < first))
                    first = part.pos
            }
            return first
        }

        function updateFilteredSettings() {
            if (!settingsCatalogLoaded) {
                filteredSettings = []
                settingsSearchPending = settingsSearchActive
                return
            }

            // "Changed" is listed in the order of the pages, so it waits for their index (the
            // onMessage of settingsIndexWorker lists it then): not in the catalog order first and
            // sorted again a moment later
            if (changedOnly && !settingsIndex) {
                filteredSettings = []
                settingsSearchPending = true
                loadSettingsIndex()
                return
            }

            var query = settingsSearchTextField ? settingsSearchTextField.displayText.trim().toLowerCase() : ""
            if (query.length === 0 && !changedOnly) {
                filteredSettings = []
                settingsSearchPending = false
                return
            }

            var tokens = query.length > 0 ? query.split(/\s+/) : []
            var results = []
            for (var i = 0; i < searchableSettings.length; i++) {
                // Appearance, Theme and Accent color are rows of the modern look only: the classic
                // page has no row to show for them
                if (!window.ui.modern && searchableSettings[i].key !== "ui_modern" &&
                        isUiOption(searchableSettings[i].key))
                    continue
                if (changedOnly && !isChanged(searchableSettings[i]))
                    continue
                if (!changedOnly && searchHiddenSettings[searchableSettings[i].key])
                    continue
                var haystack = searchableText(searchableSettings[i])
                var matched = true
                for (var tokenIndex = 0; tokenIndex < tokens.length; tokenIndex++) {
                    if (haystack.indexOf(tokens[tokenIndex]) < 0) {
                        matched = false
                        break
                    }
                }

                if (matched)
                    results.push(searchableSettings[i])

                // The changed settings are listed in full: a cut list would hide some of them
                if (results.length >= 80 && !changedOnly)
                    break
            }
            // "Changed" in the order of the pages, as the settings stand on them. Modern look: also
            // grouped by section, for the section headers and their reset - a section where its
            // first changed setting stands, the settings of a section as they stand in it. Without
            // a place (a setting on no page, a page that could not be read): after the rest, in the
            // catalog order - the sort of the engine need not keep it
            if (changedOnly) {
                var grouped = window.ui.modern
                var sections = {}
                var positions = {}
                var sectionPositions = {}
                var order = {}
                for (var r = 0; r < results.length; r++) {
                    var resultKey = results[r].key
                    var position = pagePositionOf(results[r]) || "~"
                    positions[resultKey] = position
                    order[resultKey] = r
                    if (!grouped)
                        continue
                    var resultSection = sectionOf(results[r])
                    sections[resultKey] = resultSection
                    if (sectionPositions[resultSection] === undefined || position < sectionPositions[resultSection])
                        sectionPositions[resultSection] = position
                }
                results.sort(function (a, b) {
                    var sa = sections[a.key], sb = sections[b.key]
                    if (grouped && sa !== sb) {
                        var fa = sectionPositions[sa], fb = sectionPositions[sb]
                        if (fa !== fb)
                            return fa < fb ? -1 : 1
                        return sa < sb ? -1 : 1
                    }
                    var pa = positions[a.key], pb = positions[b.key]
                    if (pa !== pb)
                        return pa < pb ? -1 : 1
                    return order[a.key] - order[b.key]
                })
            }
            filteredSettings = results
            settingsSearchPending = false
        }

        function setChangedOnly(on) {
            changedOnly = on
            // A new list of one's own: back no longer returns to the previous one, a result of
            // the previous one tapped before the index came no longer opens
            searchReturn = null
            pendingJump = null
            settingsSearchDebounceTimer.stop()
            settingsSearchActive = on || settingsSearchTextField.displayText.trim().length > 0
            settingsSearchPending = settingsSearchActive
            filteredSettings = []
            loadSettingsCatalog()
            updateFilteredSettings()
        }

        // Settings the catalog lists but no page shows: the results only show a value, so they
        // could not be changed from there either: the camera and emote of MyWhoosh Link (QZ
        // cycles them with a controller button itself). Left out of the search by text only;
        // QZ writes them, isPrivateSetting keeps them out of "Changed". Garmin ANT+ and Peloton
        // Bike OCR are no longer offered (their switches are commented out on the pages): they
        // are visible: false in the catalog, so neither the search nor "Changed" lists them.
        // The custom inclination to resistance table is the whole table in one text, and the
        // search already lists its page under the same name: one result is enough
        readonly property var searchHiddenSettings: ({ "mywhoosh_link_camera_value": true,
                                                       "mywhoosh_link_emote_value": true,
                                                       "custom_inclination_resistance_table": true })

        // Not listed among the changed settings:
        // - the accounts and passwords: the same keys QZSettings::isSensitiveSettingKey keeps
        //   out of the logs;
        // - the keys QZ writes by itself, without anyone touching them: the MyWhoosh link cycles
        //   its actions with a controller button, the last gear is kept on every shift with
        //   gears_restore_value, the detection of the equipment marks what it found
        readonly property var privateKeyParts: ["password", "user_email", "username", "token", "cryptokey",
                                                "garmin_device_serial", "garmin_email"]
        readonly property var appWrittenKeys: ["mywhoosh_link_camera_value", "mywhoosh_link_emote_value",
                                               "gears_current_value_f", "domyosbike_notfmts",
                                               "toorxtreadmill_discovery_completed"]
        function isPrivateSetting(entry) {
            var key = entry.key.toLowerCase()
            for (var i = 0; i < privateKeyParts.length; i++) {
                if (key.indexOf(privateKeyParts[i]) >= 0)
                    return true
            }
            return appWrittenKeys.indexOf(entry.key) >= 0
        }

        // From the store: what "Changed" compares with the default, and the value of a key that
        // is not a property of this page's Settings (settingValue reads the property first). The
        // store may give a boolean back as the string "true"
        function storedValue(key, type, fallback) {
            var value = isUiOption(key) ? window.ui.option(key) : settings.value(key, fallback)
            if (type === "boolean")
                return value === true || value === "true"
            return value
        }

        function differsFromDefault(key, type, fallback) {
            // No plain default in the catalog (an expression it could not work out)
            if (fallback === null || fallback === undefined)
                return false
            var value = storedValue(key, type, fallback)
            if (type === "boolean")
                return value !== !!fallback
            if (type === "integer" || type === "number") {
                // A real written as a float by the C++ side reads back as 0.33000001...
                var difference = Math.abs(Number(value) - Number(fallback))
                return difference > 0.000001 * Math.max(1, Math.abs(Number(fallback)))
            }
            return String(value) !== String(fallback)
        }

        function isChanged(entry) {
            // A picker over one switch per model: changed when one of its switches is. Not by the
            // picked index - a switch on by default (nordictrack_10_treadmill) picks a model there
            if (entry.catalogKind === "virtual") {
                for (var o = 0; entry.options && o < entry.options.length; o++) {
                    var key = entry.options[o].sets
                    if (key && differsFromDefault(key, "boolean", settingDefaults[key]))
                        return true
                }
                return false
            }
            return entry.catalogKind === "setting" && !isPrivateSetting(entry) &&
                   differsFromDefault(entry.key, entry.type, entry.defaultValue)
        }

        // A reset writes the default and does what the control of the setting does besides
        // storing the value. It returns true for a key the open floating window reads only when
        // it opens: the caller reopens the window once, after all the keys of the reset
        function writeDefault(key, type, value) {
            if (type === "boolean")
                value = !!value
            else if (type === "integer")
                value = parseInt(value)
            else if (type === "number")
                value = parseFloat(value)
            // The look of the modern interface is kept by main.qml; setUiOption writes the store
            // at once as well, which the page made again after the reset reads
            if (isUiOption(key)) {
                setUiOption(key, value)
                return
            }
            // The account of one server is no good on the other
            if (key === "garmin_domain" && value !== settings.garmin_domain)
                rootItem.garmin_connect_logout()
            // Into the store at once: "Changed" and the page made again read it, and this page's
            // Settings writes a property only a moment later, or not at all when its copy already
            // holds the default
            settings.setValue(key, value)
            if (settings[key] !== undefined)
                settings[key] = value
            if (key === "ui_text_scale" || key === "ui_text_scale_system")
                window.setTextScaleOption(key, value)
            else if (key === "android_notification_v2")
                rootItem.android_notification_apply(value)
            else if (key === "app_language")
                rootItem.setAppLanguage(value)
            else if (key === "heart_rate_belt_name")
                rootItem.reconnectHeartRateBelt(value)
            else if (key === "floatingwindow_type" || key === "floating_width_v2" ||
                     key === "floating_height_v2" || key === "floating_transparency")
                return true
            // The Wahoo Options page stores the circumference of the wheel picked: the default
            // wheel goes back with the default circumference, or the gears keep the old one
            else if (key === "gear_wheel_size")
                writeDefault("gear_circumference", "number", settingDefaults["gear_circumference"])
            else if (key === "watt_offset" || key === "watt_gain" || key === "power_sensor_name") {
                settings.treadmillDataPoints = ""
                settings.ergDataPoints = ""
                settings.setValue("treadmillDataPoints", "")
                settings.setValue("ergDataPoints", "")
            }
        }

        // The restart is asked for as the catalog says (restartRequired), not for every setting.
        // It returns true when the open floating window has to be reopened (writeDefault)
        function resetEntry(entry) {
            var reopen = false
            if (entry.catalogKind === "virtual") {
                // A model picker goes back by its switches: it has no value of its own
                for (var o = 0; entry.options && o < entry.options.length; o++) {
                    var key = entry.options[o].sets
                    if (key && settingDefaults[key] !== undefined && settingDefaults[key] !== null)
                        writeDefault(key, "boolean", settingDefaults[key])
                }
            } else {
                reopen = writeDefault(entry.key, entry.type, entry.defaultValue) === true
            }
            if (entry.restartRequired)
                window.settings_restart_to_apply = true
            return reopen
        }

        // The look goes last: a new theme of the floating window reopens it at once (main.qml,
        // onFloatingThemeChanged), and so after the keys of the window are in the store; when the
        // theme of the window changes, that reopen is the only one
        function resetEntries(list) {
            var theme = window.ui.floatingTheme
            var reopen = false
            for (var pass = 0; pass < 2; pass++) {
                for (var i = 0; i < list.length; i++) {
                    if (isUiOption(list[i].key) !== (pass === 1))
                        continue
                    if (resetEntry(list[i]))
                        reopen = true
                }
            }
            return reopen && window.ui.floatingTheme === theme
        }

        // The store already has the defaults (setValue in writeDefault), so the open window is
        // reopened as on the OK of the field; once for a reset of several of its keys
        function reopenFloatingIf(reopen) {
            if (reopen)
                window.floatingRestyle()
        }

        // A setting of the floating window saved by its OK or Enter: floatingOpen() reads it only
        // when it opens the window, so the open window is reopened. Into the store first, as in
        // writeDefault: the property set just before reaches it only a moment later. A value the
        // store already has changes nothing (Enter without a change)
        function floatingSettingChanged(key, value) {
            if (settings.value(key) == value)
                return
            settings.setValue(key, value)
            window.floatingRestyle()
        }

        function resetSetting(entry) {
            reopenFloatingIf(resetEntry(entry))
            showResetDone(qsTr("Setting reset"))
        }

        // The settings listed now: with a text in the search field, only the ones it matches
        function resetListedSettings() {
            var list = filteredSettings
            reopenFloatingIf(resetEntries(list))
            showResetDone(qsTr("Settings reset: %1").arg(list.length))
        }

        // The page is made again, as for a new language: some controls read their setting once,
        // when they are made (the switch of a section, the list of models, the order of the
        // charts), and would show the old value or write it back. It opens on the same sections
        // and on the changed settings, scrolled to where this one was
        function showResetDone(message) {
            var states = sectionStates(contentItem, [])
            var snapshot = initialProfileSettingsSnapshot
            var restartToApply = window.settings_restart_to_apply
            var query = settingsSearchTextField.displayText
            var scroll = { y: contentItem.contentY, height: contentHeight }
            // The catalog and the index of the pages read here: the new page lists "Changed" at
            // once with them, and can put the list where it was. Reading them again would list it
            // only later (both are read asynchronously). The names in the list are made again: a
            // reset of App Language changes them
            var catalog = settingsCatalogLoaded && settingsIndex ?
                    { catalog: settingsCatalog, index: settingsIndex } : null
            // The context of this page goes with the replace, the new page does the rest
            var page = stackView.replace("settings.qml", {}, StackView.Immediate)
            page.showChangedAfterReset(states, snapshot, restartToApply, query, message, catalog, scroll)
        }

        function showChangedAfterReset(states, snapshot, restartToApply, query, message, catalog, scroll) {
            // Set by this page when it was made: what was changed before still counts
            initialProfileSettingsSnapshot = snapshot
            window.settings_restart_to_apply = restartToApply
            if (catalog) {
                settingsCatalog = catalog.catalog
                settingsCatalogLoaded = true
                settingsIndex = catalog.index
                buildSearchableSettings()
            }
            openSections(contentItem, states, 0)
            settingsSearchVisible = true
            restoringSearch = true
            settingsSearchTextField.text = query
            restoringSearch = false
            // The list is made before setChangedOnly returns (the Repeater makes its items at once,
            // outside an incubation), and a Flickable puts a contentY beyond its height back at
            // once (QQuickFlickable::setContentHeight, fixupY): the page is kept as high as the old
            // one while the list is made and scrolled, and only gets shorter by what was reset
            heldContentHeight = scroll.height
            setChangedOnly(true)
            contentItem.contentY = scroll.y
            heldContentHeight = 0
            toast.show(message)
        }

        // From this page's Settings: the pages opened over it (voice, tiles...) write into the same
        // object, and the card is bound to its property. Not from the store: Settings writes a
        // change there only a moment later, a card read again at once got the old value and kept
        // it. The store only for a key that is not a property here
        function settingValue(entry) {
            if (isUiOption(entry.key))
                return window.ui.option(entry.key)
            var copy = settings[entry.key]
            var value = copy === undefined ? storedValue(entry.key, entry.type, entry.defaultValue) : copy
            if ((entry.type === "integer" || entry.type === "number") && value !== null && value !== "")
                return Number(value)
            return value === undefined ? entry.defaultValue : value
        }

        // The value of a result as text, read only. It is changed on its own page, where its
        // rules are (the range, the settings it depends on, the restart question); an editor
        // here would have to repeat them all. Empty when the value cannot be told for sure - a
        // stored value that is not one of the list, a secret, a text of several lines, a type
        // not known here: then the result shows no value rather than a wrong one. A Bluetooth
        // device shows its saved name, as its page does (the list of devices found is not read)
        function searchValueText(entry) {
            try {
                if (entry.catalogKind === "virtual") {
                    var picked = entry.options ? entry.options[virtualSelectedIndex(entry)] : null
                    return picked && picked.label ? translatedText(picked.label) : ""
                }
                if (entry.catalogKind !== "setting")
                    return ""
                if (isPrivateSetting(entry))
                    return ""
                var value = settingValue(entry)
                if (value === undefined || value === null)
                    return ""
                // The name is saved without the signal of the list ("Name", not "Name (80%)");
                // "Disabled" translated, as the labels of its field
                if (isBluetoothDeviceSetting(entry)) {
                    var name = String(value)
                    return name === "Disabled" ? qsTr("Disabled") : name
                }
                if (entry.type === "boolean")
                    return value ? qsTr("On") : qsTr("Off")
                // As its page: a saved language with no translation is loaded as Auto
                if (entry.key === "app_language") {
                    for (var k = 0; k < appLanguageOptions.length; k++) {
                        if (appLanguageOptions[k].value === String(value))
                            return appLanguageOptions[k].label
                    }
                    return appLanguageOptions[0].label
                }
                // A list of the catalog, as its page shows it: the translated label of the value
                // by its place ("Horizontal" for 1), or the value itself translated ("Male"). A
                // list made at run time (rootItem.metrics) is not read: it has no change signal,
                // a card bound to it warned in the log
                var values = entry.options && entry.options.values ? entry.options.values : []
                if (values.length > 0) {
                    var labels = entry.options.labels || []
                    for (var i = 0; i < values.length; i++) {
                        if (String(values[i]) !== String(value))
                            continue
                        var shown = labels[i] !== undefined ? labels[i] : values[i]
                        return typeof shown === "string" ? translatedText(shown) : String(shown)
                    }
                    return ""
                }
                // A list of metrics: the translated name, as its page shows it (the saved name is English)
                if (entry.options && entry.options.expression === "rootItem.metrics") {
                    var metric = String(value)
                    return metricLabels.hasOwnProperty(metric) ? metricLabels[metric] : metric
                }
                if (entry.type === "integer" || entry.type === "number") {
                    // A real written as a float by the C++ side reads back as 0.33000001
                    if (!isFinite(value))
                        return ""
                    var inUnits = searchUnitValueText(entry, value)
                    if (inUnits.length > 0)
                        return inUnits
                    return String(value % 1 === 0 ? value : parseFloat(value.toPrecision(7)))
                }
                if (entry.type === "string") {
                    // A text of several lines (a table of rows): its first line alone would
                    // read as the whole value
                    var text = String(value)
                    return text.indexOf("\n") >= 0 ? "" : text
                }
            } catch (e) {
                console.log("settings search: no value for " + entry.key + ": " + e)
            }
            return ""
        }

        // Numbers whose page shows them in other units than they are kept in. A result shows them
        // as the page does, with its formula:
        // - the pace of a distance, kept in seconds per km: the time of the whole distance,
        //   "00:25:00" for 5 km at 300
        // - the warmup, cooldown and rest paces, in seconds per km: as hh:mm:ss, "00:07:00" at 420
        // - with "Use Miles unit in UI": the weights in pounds (unless "Weight in kg"), the height
        //   in feet'inches, the speeds in mph, the autolap distance in miles
        readonly property var searchPaceDistances: ({ "pacef_1mile": 1.60934, "pacef_5km": 5, "pacef_10km": 10,
                                                      "pacef_halfmarathon": 21, "pacef_marathon": 42 })
        readonly property var searchPaceKeys: ["trainprogram_warmup_speed", "trainprogram_cooldown_speed",
                                               "trainprogram_rest_speed"]
        readonly property var searchSpeedKeys: ["treadmill_speed_max", "treadmill_speed_min", "treadmill_step_speed",
                                                "peloton_treadmill_walking_min_speed",
                                                "peloton_treadmill_running_min_speed", "autolap_distance"]

        function searchInPounds() {
            return settings.miles_unit && !settings.weight_kg_unit
        }

        // The speed values of the tiles page (tile_preset_speed_1_value ... _5_value)
        function isTileSpeedPreset(key) {
            return key.indexOf("tile_preset_speed_") === 0 && key.endsWith("_value")
        }

        // The unit of a value shown converted, "" for any other setting. A pace needs none: its
        // name says it
        function searchUnit(entry) {
            if (entry.catalogKind !== "setting")
                return ""
            if (entry.key === "weight" || entry.key === "bike_weight")
                return searchInPounds() ? qsTr("lbs") : qsTr("kg")
            if (entry.key === "height")
                return settings.miles_unit ? qsTr("ft/in") : qsTr("cm")
            if (entry.key === "autolap_distance")
                return settings.miles_unit ? qsTr("Mi") : qsTr("KM")
            if (searchSpeedKeys.indexOf(entry.key) >= 0 || isTileSpeedPreset(entry.key))
                return settings.miles_unit ? qsTr("mph") : qsTr("km/h")
            return ""
        }

        // The font of the labels of the search results: the font of this page (the root above -
        // the window font in the classic look, Body Large in the modern one), bold or not. A label
        // that sets only a weight keeps, in Qt 5, the size it inherited when created; one font
        // binding follows the text size and the look (once it can be switched on this page). A size Binding would
        // write back, turned off, the size it found, and that one depends on the look
        function searchFont(bold) {
            var f = settingsPane.font
            var spec = { family: f.family, bold: bold }
            if (f.pixelSize > 0)
                spec.pixelSize = f.pixelSize
            else
                spec.pointSize = f.pointSize
            return Qt.font(spec)
        }

        // The name of a result with the unit of its value, as the page writes it next to the
        // field: "Bike Weight (lbs)". A page label made of a translated template ("Bike Weight
        // (%1)") is taken as it is: Japanese and Chinese put the unit in full-width brackets
        function searchTitle(entry) {
            var name = entry._translatedName || entry.name || entry.key
            var unit = searchUnit(entry)
            if (unit.length === 0)
                return name
            var template = (entry.name || entry.key) + " (%1)"
            var translated = translatedText(template)
            return translated !== template ? translated.arg(unit) : name + " (" + unit + ")"
        }

        // A number as its page shows it, "" when the page shows it as it is kept
        function searchUnitValueText(entry, value) {
            if (searchPaceDistances[entry.key] !== undefined)
                return paceSecondsToTime(value * searchPaceDistances[entry.key])
            if (searchPaceKeys.indexOf(entry.key) >= 0)
                return paceSecondsToTime(value)
            if (entry.key === "weight" || entry.key === "bike_weight")
                return String(Number((searchInPounds() ? value * 2.20462 : value).toFixed(2)))
            if (entry.key === "height")
                return settings.miles_unit ? Math.floor(value / 30.48) + "'" + Math.round((value % 30.48) / 2.54) + '"' : ""
            if (searchSpeedKeys.indexOf(entry.key) >= 0)
                return (settings.miles_unit ? value * 0.621371 : value).toFixed(1)
            // The tiles page drops a trailing ".0"
            if (isTileSpeedPreset(entry.key))
                return String(Number((settings.miles_unit ? value * 0.621371 : value).toFixed(1)))
            return ""
        }

        // A text of a settings page translated in the context it is shown in, the text itself
        // when there is no translation
        function translatedText(text) {
            var contexts = translationContexts
            for (var i = 0; i < contexts.length; i++) {
                var translated = qsTranslate(contexts[i], text)
                if (translated !== text)
                    return translated
            }
            return text
        }

        function isBluetoothDeviceSetting(entry) {
            return entry && entry.options && entry.options.expression &&
                   entry.options.expression.indexOf("bluetoothDevices") >= 0
        }

        function virtualSelectedIndex(entry) {
            if (!entry.options)
                return 0

            for (var i = 0; i < entry.options.length; i++) {
                if (entry.options[i].sets && settings[entry.options[i].sets])
                    return i
            }
            return 0
        }

        // always add a property at the end of the file to avoid corruption of the settings when loading old versions
        Settings {
            id: settings
            Component.onCompleted: window.retakeSettingsSnapshot(settings)
            property real ui_zoom: 100.0
            property bool bike_heartrate_service: false
            property int bike_resistance_offset: 4
            property real bike_resistance_gain_f: 1.0
            property bool zwift_erg: false
            property real zwift_erg_filter: 10.0
            property real zwift_erg_filter_down: 10.0
            property bool zwift_negative_inclination_x2: false
            property real zwift_inclination_offset: 0
            property real zwift_inclination_gain: 1.0
            property real echelon_resistance_offset: 0
            property real echelon_resistance_gain: 1.0

            property bool speed_power_based: false
            property int bike_resistance_start: 1
            property int age: 35.0
            property real weight: 75.0
            property real ftp: 200.0
            property string user_email: ""
            property string user_nickname: ""
            property bool miles_unit: false
            property bool pause_on_start: false
            property bool treadmill_force_speed: false
            property bool pause_on_start_treadmill: false
            property bool continuous_moving: false
            property bool bike_cadence_sensor: false
            property bool run_cadence_sensor: false
            property bool bike_power_sensor: false
            property string heart_rate_belt_name: "Disabled"
            property bool heart_ignore_builtin: false
            property bool kcal_ignore_builtin: false

            property bool ant_cadence: false
            property bool ant_heart: false
            property bool ant_garmin: false

            property bool top_bar_enabled: true

            property string peloton_username: "username"
            property string peloton_password: "password"
            property string peloton_difficulty: "lower"
            property string peloton_cadence_metric: "Cadence"
            property string peloton_heartrate_metric: "Heart Rate"
            property string peloton_date: "Before Title"
            property bool peloton_description_link: true

            property string pzp_username: "username"
            property string pzp_password: "username"

            property bool tile_speed_enabled: true
            property int  tile_speed_order: 0
            property bool tile_inclination_enabled: true
            property int  tile_inclination_order: 1
            property bool tile_cadence_enabled: true
            property int  tile_cadence_order: 2
            property bool tile_elevation_enabled: true
            property int  tile_elevation_order: 3
            property bool tile_calories_enabled: true
            property int  tile_calories_order: 4
            property bool tile_odometer_enabled: true
            property int  tile_odometer_order: 5
            property bool tile_pace_enabled: true
            property int  tile_pace_order: 6
            property bool tile_resistance_enabled: true
            property int  tile_resistance_order: 7
            property bool tile_watt_enabled: true
            property int  tile_watt_order: 8
            property bool tile_weight_loss_enabled: false
            property int  tile_weight_loss_order: 24
            property bool tile_avgwatt_enabled: true
            property int  tile_avgwatt_order: 9
            property bool tile_ftp_enabled: true
            property int  tile_ftp_order: 10
            property bool tile_heart_enabled: true
            property int  tile_heart_order: 11
            property bool tile_fan_enabled: true
            property int  tile_fan_order: 12
            property bool tile_jouls_enabled: true
            property int  tile_jouls_order: 13
            property bool tile_elapsed_enabled: true
            property int  tile_elapsed_order: 14
            property bool tile_lapelapsed_enabled: false
            property int  tile_lapelapsed_order: 17
            property bool tile_moving_time_enabled: false
            property int  tile_moving_time_order: 21
            property bool tile_peloton_offset_enabled: false
            property int  tile_peloton_offset_order: 22
            property bool tile_peloton_difficulty_enabled: false
            property int  tile_peloton_difficulty_order: 32
            property bool tile_peloton_resistance_enabled: true
            property int  tile_peloton_resistance_order: 15
            property bool tile_datetime_enabled: true
            property int  tile_datetime_order: 16
            property bool tile_target_resistance_enabled: true
            property int  tile_target_resistance_order: 15
            property bool tile_target_peloton_resistance_enabled: false
            property int  tile_target_peloton_resistance_order: 21
            property bool tile_target_cadence_enabled: false
            property int  tile_target_cadence_order: 19
            property bool tile_target_power_enabled: false
            property int  tile_target_power_order: 20
            property bool tile_target_zone_enabled: false
            property int  tile_target_zone_order: 24
            property bool tile_target_speed_enabled: false
            property int  tile_target_speed_order: 27
            property bool tile_target_incline_enabled: false
            property int  tile_target_incline_order: 28
            property bool tile_strokes_count_enabled: false
            property int  tile_strokes_count_order: 22
            property bool tile_strokes_length_enabled: false
            property int  tile_strokes_length_order: 23
            property bool tile_watt_kg_enabled: false
            property int  tile_watt_kg_order: 25
            property bool tile_gears_enabled: false
            property int  tile_gears_order: 26
            property bool tile_remainingtimetrainprogramrow_enabled: false
            property int  tile_remainingtimetrainprogramrow_order: 27
            property bool tile_nextrowstrainprogram_enabled: false
            property int  tile_nextrowstrainprogram_order: 31
            property bool tile_mets_enabled: false
            property int  tile_mets_order: 28
            property bool tile_targetmets_enabled: false
            property int  tile_targetmets_order: 29
            property bool tile_steering_angle_enabled: false
            property int  tile_steering_angle_order: 30
            property bool tile_pid_hr_enabled: false
            property int  tile_pid_hr_order: 31

            property real heart_rate_zone1: 70.0
            property real heart_rate_zone2: 80.0
            property real heart_rate_zone3: 90.0
            property real heart_rate_zone4: 100.0
            property bool heart_max_override_enable: false
            property real heart_max_override_value: 195.0
            property int heart_rate_resting: 60

            property real peloton_gain: 1.0
            property real peloton_offset: 0

            property string treadmill_pid_heart_zone: "Disabled"
            property real pacef_1mile: 250
            property real pacef_5km: 300
            property real pacef_10km: 320
            property real pacef_halfmarathon: 340
            property real pacef_marathon: 360
            property string pace_default: "Half Marathon"

            property bool domyos_treadmill_buttons: false
            property bool domyos_treadmill_distance_display: true
            property bool domyos_treadmill_display_invert: false

            property real domyos_bike_cadence_filter: 0.0
            property bool domyos_bike_display_calories: true

            property real domyos_elliptical_speed_ratio: 1.0

            property bool eslinker_cadenza: true

            property string echelon_watttable: "Echelon"

            property real proform_wheel_ratio: 0.33
            property bool proform_tour_de_france_clc: false
            property bool proform_tdf_jonseed_watt: false
            property bool proform_studio: false
            property bool proform_tdf_10: false

            property double horizon_gr7_cadence_multiplier: 1.0

            property int  fitshow_user_id: 0x13AA

            property bool inspire_peloton_formula: false
            property bool inspire_peloton_formula2: false

            property bool hammer_racer_s: false

            property bool pafers_treadmill: false

            property bool yesoul_peloton_formula: false

            property bool nordictrack_10_treadmill: true
            property bool nordictrack_t65s_treadmill: false
            //property bool proform_treadmill_995i: false

            property bool toorx_3_0: false
            property bool toorx_65s_evo: false
            property bool jtx_fitness_sprint_treadmill: false
            property bool dkn_endurun_treadmill: false
            property bool trx_route_key: false
            property bool bh_spada_2: false
            property bool toorx_bike: false
            property bool toorx_ftms: false
            property bool jll_IC400_bike: false
            property bool fytter_ri08_bike: false
            property bool asviva_bike: false
            property bool hertz_xr_770: false

            property int  m3i_bike_id: 256
            property int  m3i_bike_speed_buffsize: 90
            property bool m3i_bike_qt_search: false
            property bool m3i_bike_kcal: true

            property bool snode_bike: false
            property bool fitplus_bike: false
            property bool virtufit_etappe: false

            property int flywheel_filter: 2
            property bool flywheel_life_fitness_ic8: false

            property bool sole_treadmill_inclination: false
            property bool sole_treadmill_miles: true
            property bool sole_treadmill_f65: false
            property bool sole_treadmill_f63: false
            property bool sole_treadmill_tt8: false

            property bool schwinn_bike_resistance: false
            property bool schwinn_bike_resistance_v2: value

            property bool technogym_myrun_treadmill_experimental: false

            property bool trainprogram_random: false
            property int trainprogram_total: 60
            property real trainprogram_period_seconds: 60
            property real trainprogram_speed_min: 8
            property real trainprogram_speed_max: 16
            property real trainprogram_incline_min: 0
            property real trainprogram_incline_max: 15
            property real trainprogram_resistance_min: 1
            property real trainprogram_resistance_max: 32

            property real watt_offset: 0
            property real watt_gain: 1
            property bool power_avg_5s: false
            property bool instant_power_on_pause: false

            property real speed_offset: 0
            property real speed_gain: 1

            property string filter_device: "Disabled"
            property string strava_suffix: "#QZ"

            property string cadence_sensor_name: "Disabled"
            property bool cadence_sensor_as_bike: false
            property real cadence_sensor_speed_ratio: 0.33
            property real power_hr_pwr1: 200
            property real power_hr_hr1: 150
            property real power_hr_pwr2: 230
            property real power_hr_hr2: 170

            property string power_sensor_name: "Disabled"
            property bool power_sensor_as_bike: false
            property bool power_sensor_as_treadmill: false
            property bool powr_sensor_running_cadence_double: false

            property string elite_rizer_name: "Disabled"
            property string elite_sterzo_smart_name: "Disabled"

            property string ftms_accessory_name: "Disabled"
            property real ss2k_shift_step: 900

            property bool fitmetria_fanfit_enable: false
            property string fitmetria_fanfit_mode: "Heart"
            property real fitmetria_fanfit_min: 0
            property real fitmetria_fanfit_max: 100

            property bool virtualbike_forceresistance: true
            property bool bluetooth_relaxed: false
            property bool bluetooth_30m_hangs: false
            property bool battery_service: false
            property bool service_changed: false
            property bool virtual_device_enabled: true
            property bool virtual_device_bluetooth: true
            property bool ios_peloton_workaround: true
            property bool android_wakelock: true
            property bool log_debug: false
            property bool virtual_device_onlyheart: false
            property bool virtual_device_echelon: false
            property bool virtual_device_ifit: false
            property bool virtual_device_rower: false
            property bool virtual_device_force_bike: false
            property bool volume_change_gears: false
            property bool applewatch_fakedevice: false

            // from version 2.10.15
            property real zwift_erg_resistance_down: 0.0
            property real zwift_erg_resistance_up: 999.0

            // from version 2.10.16
            property bool horizon_paragon_x: false

            // from version 2.10.18
            property real treadmill_step_speed: 0.5
            property real treadmill_step_incline: 0.5

            // from version 2.10.19
            property bool  fitshow_anyrun: false

            // from version 2.10.21
            property bool nordictrack_s30_treadmill: false

            // from version 2.10.23
            // not used anymore because it's an elliptical not a treadmill. Don't remove this
            // it will cause corruption in the settings
            property bool nordictrack_fs5i_treadmill: false

            // from version 2.10.26
            property bool renpho_peloton_conversion_v2: false

            // from version 2.10.27
            property real ss2k_resistance_sample_1: 20
            property real ss2k_shift_step_sample_1: 0
            property real ss2k_resistance_sample_2: 30
            property real ss2k_shift_step_sample_2: 0
            property real ss2k_resistance_sample_3: 40
            property real ss2k_shift_step_sample_3: 0
            property real ss2k_resistance_sample_4: 50
            property real ss2k_shift_step_sample_4: 0

            property bool  fitshow_truetimer: false

            // from version 2.10.28
            property real elite_rizer_gain: 1.0
            property bool tile_ext_incline_enabled: false
            property int  tile_ext_incline_order: 32

            // from version 2.10.41
            property bool reebok_fr30_treadmill: false

            // from version 2.10.44
            property bool horizon_treadmill_7_8: false

            // from version 2.10.45
            property string profile_name: "default"

            // from version 2.10.46
            property bool tile_cadence_color_enabled: false
            property bool tile_peloton_remaining_enabled: false
            property int  tile_peloton_remaining_order: 22
            property bool tile_peloton_resistance_color_enabled: false

            // from version 2.10.49
            property bool dircon_yes: true
            property int dircon_server_base_port: 36866

            // from version 2.10.56
            property bool ios_cache_heart_device: true

            // from version 2.10.57
            property int app_opening: 0

            // from version 2.10.62
            property string proformtdf4ip: ""

            // from version 2.10.72
            property bool fitfiu_mc_v460: false
            property real bike_weight: 0

            // from version 2.10.77
            property bool kingsmith_encrypt_v2: false

            // from version 2.10.81
            property bool proform_treadmill_9_0: false

            // from version 2.10.85
            property bool proform_treadmill_1800i: false

            // from version 2.10.91
            property real cadence_offset: 0
            property real cadence_gain: 1
            property bool sp_ht_9600ie: false

            // from version 2.10.92
            property bool tts_enabled: false
            property int tts_summary_sec: 120
            property bool tts_act_speed: false
            property bool tts_avg_speed: true
            property bool tts_max_speed: false
            property bool tts_act_inclination: false
            property bool tts_act_cadence: false
            property bool tts_avg_cadence: true
            property bool tts_max_cadence: false
            property bool tts_act_elevation: true
            property bool tts_act_calories: true
            property bool tts_act_odometer: true
            property bool tts_act_pace: false
            property bool tts_avg_pace: true
            property bool tts_max_pace: false
            property bool tts_act_resistance: true
            property bool tts_avg_resistance: true
            property bool tts_max_resistance: false
            property bool tts_act_watt: false
            property bool tts_avg_watt: true
            property bool tts_max_watt: true
            property bool tts_act_ftp: false
            property bool tts_avg_ftp: true
            property bool tts_max_ftp: false
            property bool tts_act_heart: true
            property bool tts_avg_heart: true
            property bool tts_max_heart: false
            property bool tts_act_jouls: true
            property bool tts_act_elapsed: true
            property bool tts_act_peloton_resistance: false
            property bool tts_avg_peloton_resistance: false
            property bool tts_max_peloton_resistance: false
            property bool tts_act_target_peloton_resistance: true
            property bool tts_act_target_cadence: true
            property bool tts_act_target_power: true
            property bool tts_act_target_zone: true
            property bool tts_act_target_speed: true
            property bool tts_act_target_incline: true
            property bool tts_act_watt_kg: false
            property bool tts_avg_watt_kg: false
            property bool tts_max_watt_kg: false

            // from version 2.10.96
            property bool fakedevice_elliptical: false

            // from version 2.10.99
            property string nordictrack_2950_ip: ""

            // from version 2.10.102
            property bool tile_instantaneous_stride_length_enabled: false
            property int  tile_instantaneous_stride_length_order: 32
            property bool tile_ground_contact_enabled: false
            property int  tile_ground_contact_order: 33
            property bool tile_vertical_oscillation_enabled: false
            property int  tile_vertical_oscillation_order: 34
            property string sex: "Male"

            // from version 2.10.111
            property string maps_type: "3D"

            // from version 2.10.112
            property real ss2k_max_resistance: 100
            property real ss2k_min_resistance: 0

            // from version 2.11.10
            property bool proform_treadmill_se: false

            // from version 2.11.14
            property string proformtreadmillip: ""

            // from version 2.11.22
            property bool kingsmith_encrypt_v3: false

            // from version 2.11.38
            property string tdf_10_ip: ""

            // from version 2.11.41
            property bool fakedevice_treadmill: false

            // from version 2.11.43
            property int video_playback_window_s: 12 // not used

            // from version 2.11.62
            property string horizon_treadmill_profile_user1: "user1"
            property string horizon_treadmill_profile_user2: "user2"
            property string horizon_treadmill_profile_user3: "user3"
            property string horizon_treadmill_profile_user4: "user4"
            property string horizon_treadmill_profile_user5: "user5"

            // from version 2.11.63
            property bool nordictrack_gx_2_7: false

            // from version 2.11.65
            property real rolling_resistance: 0.005

            // from version 2.11.67
            property bool eslinker_ypoo: false

            // from version 2.11.69
            property bool wahoo_rgt_dircon: false            

            // from version 2.11.73
            property bool tts_description_enabled: true

            // from version 2.11.80
            property bool tile_preset_resistance_1_enabled: false
            property int tile_preset_resistance_1_order: 33
            property real tile_preset_resistance_1_value: 1.0
            property string tile_preset_resistance_1_label: "Res. 1"
            property bool tile_preset_resistance_2_enabled: false
            property int tile_preset_resistance_2_order: 34
            property real tile_preset_resistance_2_value: 10.0
            property string tile_preset_resistance_2_label: "Res. 10"
            property bool tile_preset_resistance_3_enabled: false
            property int tile_preset_resistance_3_order: 35
            property real tile_preset_resistance_3_value: 20.0
            property string tile_preset_resistance_3_label: "Res. 20"
            property bool tile_preset_resistance_4_enabled: false
            property int tile_preset_resistance_4_order: 36
            property real tile_preset_resistance_4_value: 25.0
            property string tile_preset_resistance_4_label: "Res. 25"
            property bool tile_preset_resistance_5_enabled: false
            property int tile_preset_resistance_5_order: 37
            property real tile_preset_resistance_5_value: 30.0
            property string tile_preset_resistance_5_label: "Res. 30"
            property bool tile_preset_speed_1_enabled: false
            property int tile_preset_speed_1_order: 38
            property real tile_preset_speed_1_value: 5.0
            property string tile_preset_speed_1_label: "5 km/h"
            property bool tile_preset_speed_2_enabled: false
            property int tile_preset_speed_2_order: 39
            property real tile_preset_speed_2_value: 7.0
            property string tile_preset_speed_2_label: "7 km/h"
            property bool tile_preset_speed_3_enabled: false
            property int tile_preset_speed_3_order: 40
            property real tile_preset_speed_3_value: 10.0
            property string tile_preset_speed_3_label: "10 km/h"
            property bool tile_preset_speed_4_enabled: false
            property int tile_preset_speed_4_order: 41
            property real tile_preset_speed_4_value: 11.0
            property string tile_preset_speed_4_label: "11 km/h"
            property bool tile_preset_speed_5_enabled: false
            property int tile_preset_speed_5_order: 42
            property real tile_preset_speed_5_value: 12.0
            property string tile_preset_speed_5_label: "12 km/h"
            property bool tile_preset_inclination_1_enabled: false
            property int tile_preset_inclination_1_order: 43
            property real tile_preset_inclination_1_value: 0.0
            property string tile_preset_inclination_1_label: "0%"
            property bool tile_preset_inclination_2_enabled: false
            property int tile_preset_inclination_2_order: 44
            property real tile_preset_inclination_2_value: 1.0
            property string tile_preset_inclination_2_label: "1%"
            property bool tile_preset_inclination_3_enabled: false
            property int tile_preset_inclination_3_order: 45
            property real tile_preset_inclination_3_value: 2.0
            property string tile_preset_inclination_3_label: "2%"
            property bool tile_preset_inclination_4_enabled: false
            property int tile_preset_inclination_4_order: 46
            property real tile_preset_inclination_4_value: 3.0
            property string tile_preset_inclination_4_label: "3%"
            property bool tile_preset_inclination_5_enabled: false
            property int tile_preset_inclination_5_order: 47
            property real tile_preset_inclination_5_value: 4.0
            property string tile_preset_inclination_5_label: "4%"

            // from version 2.11.85
				property string tile_preset_resistance_1_color: "grey"
				property string tile_preset_resistance_2_color: "grey"
				property string tile_preset_resistance_3_color: "grey"
				property string tile_preset_resistance_4_color: "grey"
				property string tile_preset_resistance_5_color: "grey"
				property string tile_preset_speed_1_color: "grey"
				property string tile_preset_speed_2_color: "grey"
				property string tile_preset_speed_3_color: "grey"
				property string tile_preset_speed_4_color: "grey"
				property string tile_preset_speed_5_color: "grey"
				property string tile_preset_inclination_1_color: "grey"
				property string tile_preset_inclination_2_color: "grey"
				property string tile_preset_inclination_3_color: "grey"
				property string tile_preset_inclination_4_color: "grey"
				property string tile_preset_inclination_5_color: "grey"

            property bool tile_avg_watt_lap_enabled: false
				property int tile_avg_watt_lap_order: 48

            // from version 2.11.87
            property bool nordictrack_t70_treadmill: false

            // from version 2.11.94
            property real crrGain: 0
            property real cwGain: 0

            // from version 2.12.1
            property bool proform_treadmill_cadence_lt: false

            // from version 2.12.3
            property bool trainprogram_stop_at_end: false

            // from version 2.12.5
            property bool domyos_elliptical_inclination: true
            property bool gpx_loop: false

            // from version 2.12.6
            property bool android_notification: false

            // from version 2.12.8
            property bool kingsmith_encrypt_v4: false

            // from versiomn 2.12.11
            property bool horizon_treadmill_disable_pause: false

            // from version 2.12.13
            property bool domyos_bike_500_profile_v1: false

            // from version 2.12.14
            property bool ss2k_peloton: false

            // from version 2.12.16
            property string computrainer_serialport: ""

            // from version 2.12.18
            property bool strava_virtual_activity: true

            // from version 2.12.29
            property bool powr_sensor_running_cadence_half_on_strava: false
            property bool nordictrack_ifit_adb_remote: false
            property int floating_height: 210
            property int floating_width: 370

            // from version 2.12.32
            property int floating_transparency: 80

            // from version 2.12.34
            property bool floating_startup: false

            // from version 2.12.35
            property bool norditrack_s25i_treadmill: false

            // from version 2.12.36
            property bool toorx_ftms_treadmill: false

            // from version 2.12.38
            property bool nordictrack_t65s_83_treadmill: false
            property bool horizon_treadmill_suspend_stats_pause: false

            // from version 2.12.39
            property bool sportstech_sx600: false

            // from version 2.12.41
            property bool sole_elliptical_inclination: false

            // from version 2.12.43
            property bool proform_hybrid_trainer_xt: false
            property bool gears_restore_value: false
            property int gears_current_value: 0 // unused

            // from version 2.12.44
            property bool tile_pace_last500m_enabled: true
            property int  tile_pace_last500m_order: 49

            // from version 2.12.51
            property bool treadmill_difficulty_gain_or_offset: false
            property bool pafers_treadmill_bh_iboxster_plus: false

            // from version 2.12.52
            property bool proform_cycle_trainer_400: false

            // from version 2.12.58
            property bool fitshow_treadmill_miles: false
            property bool proform_hybrid_trainer_PFEL03815: false
            property int schwinn_resistance_smooth: 0

            // from version 2.12.59
            property bool peloton_workout_ocr: false
            property bool peloton_bike_ocr: false

            // from version 2.12.60
            property double treadmill_inclination_override_0: 0.0
            property double treadmill_inclination_override_05: 0.5
            property double treadmill_inclination_override_10: 1.0
            property double treadmill_inclination_override_15: 1.5
            property double treadmill_inclination_override_20: 2.0
            property double treadmill_inclination_override_25: 2.5
            property double treadmill_inclination_override_30: 3.0
            property double treadmill_inclination_override_35: 3.5
            property double treadmill_inclination_override_40: 4.0
            property double treadmill_inclination_override_45: 4.5
            property double treadmill_inclination_override_50: 5.0
            property double treadmill_inclination_override_55: 5.5
            property double treadmill_inclination_override_60: 6.0
            property double treadmill_inclination_override_65: 6.5
            property double treadmill_inclination_override_70: 7.0
            property double treadmill_inclination_override_75: 7.5
            property double treadmill_inclination_override_80: 8.0
            property double treadmill_inclination_override_85: 8.5
            property double treadmill_inclination_override_90: 9.0
            property double treadmill_inclination_override_95: 9.5
            property double treadmill_inclination_override_100: 10.0
            property double treadmill_inclination_override_105: 10.5
            property double treadmill_inclination_override_110: 11.0
            property double treadmill_inclination_override_115: 11.5
            property double treadmill_inclination_override_120: 12.0
            property double treadmill_inclination_override_125: 12.5
            property double treadmill_inclination_override_130: 13.0
            property double treadmill_inclination_override_135: 13.5
            property double treadmill_inclination_override_140: 14.0
            property double treadmill_inclination_override_145: 14.5
            property double treadmill_inclination_override_150: 15.0

            // from version 2.12.61
            property bool sole_elliptical_e55: false
            property bool horizon_treadmill_force_ftms: false

            // from version 2.12.64
            property int treadmill_pid_heart_min: 0
            property int treadmill_pid_heart_max: 0

            // from version 2.12.65
            property bool nordictrack_elliptical_c7_5: false

            // from version 2.12.66
            property bool renpho_bike_double_resistance: false

            // from version 2.12.69
            property bool nordictrack_incline_trainer_x7i: false

            // from version 2.12.71
            property bool strava_auth_external_webbrowser: false

            // from version 2.12.72
            property bool gears_from_bike: false

            // from version 2.13.4
            property bool peloton_spinups_autoresistance: true

            // from version 2.13.10
            property bool eslinker_costaway: false

            // from version 2.13.14
            property double treadmill_inclination_ovveride_gain: 1.0
            property double treadmill_inclination_ovveride_offset: 0.0

            // from version 2.13.15
            property bool bh_spada_2_watt: false
            property bool tacx_neo2_peloton: false

            // from version 2.13.16
            property bool sole_treadmill_inclination_fast: false

            // from version 2.13.17
            property bool zwift_ocr: false

            // from version 2.13.18
            property bool gem_module_inclination: false

            // from version 2.13.19
            property bool treadmill_simulate_inclination_with_speed: false

            // from version 2.13.26
            property bool garmin_companion: false

            // from version 2.13.27
            property bool peloton_companion_workout_ocr: false

            // from version 2.13.31
            property bool iconcept_elliptical: false

            // from version 2.13.37
            property bool theme_tile_icon_enabled: true
            property string theme_tile_background_color: "#303030"
            property string theme_status_bar_background_color: "#800080"

            // from version 2.13.43
            property string theme_background_color: "#303030"
            property bool theme_tile_shadow_enabled: true
            property string theme_tile_shadow_color: "#9C27B0"

            // from version 2.13.44
            property double gears_gain: 1.0
            property double gears_current_value_f: 0

            // from version 2.13.45
            property bool proform_treadmill_8_0: false

            // from version 2.13.50
            property bool zero_zt2500_treadmill: false            

            // from version 2.13.52
            property bool kingsmith_encrypt_v5: false

            // from version 2.13.58
            property int peloton_rower_level: 1

            // from version 2.13.61
            property bool tile_target_pace_enabled: false
            property int  tile_target_pace_order: 50
            property bool tts_act_target_pace: false

            // from version 2.13.62
            property string csafe_rower: ""

            // from version 2.13.63
            property string ftms_rower: "Disabled"

            // from version 2.13.71
            property int theme_tile_secondline_textsize: 12

            // from version 2.13.80
            property bool fakedevice_rower: false

            // from version 2.13.81
            property bool proform_bike_sb: false            

            // from version 2.13.86
            property bool zwift_workout_ocr: false

            // from version 2.13.96
            property bool zwift_ocr_climb_portal: false
            property int poll_device_time: 200

            // from version 2.13.99
            property bool proform_bike_PFEVEX71316_1: false
            property bool schwinn_bike_resistance_v3: false

            // from version 2.15.2
            property bool watt_ignore_builtin: true

            // from version 2.16.4
            property bool proform_treadmill_z1300i: false

            // from version 2.16.5
            property string ftms_bike: "Disabled"
            property string ftms_treadmill: "Disabled"

            // from version 2.16.6
            property real ant_speed_offset: 0
            property real ant_speed_gain: 1

            // from version 2.16.12
            property bool proform_rower_sport_rl: false

            // from version 2.16.13
            property bool strava_date_prefix: false

            // from version 2.16.17
            property bool race_mode: false

            // from version 2.16.22
            property bool proform_pro_1000_treadmill: false
            property bool saris_trainer: false

            // from version 2.16.23
            property bool proform_studio_NTEX71021: false
            property bool nordictrack_x22i: false

            // from version 2.16.25
            property bool iconsole_elliptical: false            
            property real autolap_distance: 0
            property bool nordictrack_s20_treadmill: false

            // from version 2.16.28
            property bool freemotion_coachbike_b22_7: false

            // from version 2.16.29
            property bool proform_cycle_trainer_300_ci: false
            property bool kingsmith_encrypt_g1_walking_pad: false
            property bool proform_bike_225_csx: false

            // from version 2.16.30
            property bool proform_treadmill_l6_0s: false
            property string proformtdf1ip: ""
            property string zwift_username: ""
            property string zwift_password: ""

            // from version 2.16.31
            property bool garmin_bluetooth_compatibility: false
            property bool norditrack_s25_treadmill: false
            property bool proform_8_5_treadmill: false
            property real treadmill_incline_min: -100
            property real treadmill_incline_max: 100

            // from version 2.16.32
            property bool proform_2000_treadmill: false
            property bool android_documents_folder: false
            property bool zwift_api_autoinclination: true

            // from version 2.16.34
            property real domyos_treadmill_button_5kmh: 5.0
            property real domyos_treadmill_button_10kmh: 10.0
            property real domyos_treadmill_button_16kmh: 16.0
            property real domyos_treadmill_button_22kmh: 22.0

            // from version 2.16.35
            property bool proform_treadmill_sport_8_5: false

            // from version 2.16.37
            property bool domyos_treadmill_t900a: false

            // from version 2.16.38
            property bool enerfit_SPX_9500: false

            // from version 2.16.39
            property bool proform_treadmill_505_cst: false

            // from version 2.16.40
            property bool nordictrack_treadmill_t8_5s: false

            // from version 2.16.41
            property bool proform_treadmill_705_cst: false
            property bool zwift_click: false

            // from version 2.16.42
            property bool hop_sport_hs_090h_bike: false
            property bool zwift_play: false
            property bool nordictrack_treadmill_x14i: false
            property int zwift_api_poll: 5

            // from version 2.16.43
            property bool tile_step_count_enabled: false
            property int  tile_step_count_order: 51            

            // from version 2.16.44
            property bool tile_erg_mode_enabled: false
            property int  tile_erg_mode_order: 52

            // from version 2.16.45
            property bool toorx_srx_3500: false  
            property real inclination_delay_seconds: 0.0

            // from version 2.16.47
            property string ergDataPoints: ""
            property bool proform_tdf_10_0: false
            property bool proform_carbon_tl: false
            property bool proform_proshox2: false            

            // from version 2.16.51
            property bool nordictrack_GX4_5_bike: false            

            // from version 2.16.52
            property real ftp_run: 200.0
            property bool tile_rss_enabled: false
            property int  tile_rss_order: 53
            property string treadmillDataPoints: ""

            // from version 2.16.54
            property bool nordictrack_s20i_treadmill: false
            property bool stryd_speed_instead_treadmill: false
            property bool proform_595i_proshox2: false

            // from version 2.16.55
            property bool proform_treadmill_8_7: false            

            // from version 2.16.56
            property bool proform_bike_325_csx: false            

            // from version 2.16.58
            property string strava_upload_mode: "Always"

            // from version 2.16.59
            property bool proform_treadmill_705_cst_V78_239: false

            // from version 2.16.62
            property bool stryd_add_inclination_gain: false
            property bool toorx_bike_srx_500: false

            // from version 2.16.66
            property bool atletica_lightspeed_treadmill: false

            // from version 2.16.68
            property int peloton_treadmill_level: 1
            property bool nordictrackadbbike_resistance: false
            property bool proform_treadmill_carbon_t7: false
            property bool nordictrack_treadmill_exp_5i: false
            property int dircon_id: 0
            property string proform_elliptical_ip: ""

            // from version 2.16.69
            property bool antbike: false
            property bool domyosbike_notfmts: false

            // from version 2.16.70
            property bool gears_volume_debouncing: false
            property bool tile_biggears_enabled: false
            property int  tile_biggears_order: 54
            property bool domyostreadmill_notfmts: false
            property bool zwiftplay_swap: false
            property bool gears_zwift_ratio: false
            property bool domyos_bike_500_profile_v2: false
            property double gears_offset: 0.0

            property bool proform_carbon_tl_PFTL59720: false

            // from version 2.16.71
            property bool proform_treadmill_sport_70: false
            property string peloton_date_format: "MM/dd/yy"
            property bool force_resistance_instead_inclination: false
            property bool proform_treadmill_575i: false

            // from version 2.18.1
            property bool zwift_play_emulator: false

            // from version 2.18.2
            property string gear_configuration: "1|38|44|true\n2|38|38|true\n3|38|32|true\n4|38|28|true\n5|38|24|true\n6|38|21|true\n7|38|19|true\n8|38|17|true\n9|38|15|true\n10|38|13|true\n11|38|11|true\n12|38|10|true"
            property int gear_crankset_size: 42
            property int gear_cog_size: 14
            property string gear_wheel_size: "700 x 18C"
            property real gear_circumference: 2070

            property bool watt_bike_emulator: false

            property bool restore_specific_gear: false
            property bool skipLocationServicesDialog: false
            property bool trainprogram_pid_pushy: true
            property real min_inclination: -999

            // from version 2.18.3
            property bool proform_performance_400i: false

            // from version 2.18.5
            property bool proform_treadmill_c700: false
            property bool sram_axs_controller: false
            property bool proform_treadmill_c960i: false

            // from version 2.18.6
            property string mqtt_host: ""
            property int mqtt_port: 1883
            property string mqtt_username: ""
            property string mqtt_password: ""
            property string mqtt_deviceid: "default"
            property bool peloton_auto_start_with_intro: false
            property bool peloton_auto_start_without_intro: false

            // from version 2.18.7
            property bool nordictrack_tseries5_treadmill: false
            property bool proform_carbon_tl_PFTL59722c: false

            // from version 2.18.9
            property bool nordictrack_gx_44_pro: false

            // from version 2.18.10
            property string csafe_elliptical_port: ""
            property string osc_ip: ""
            property int osc_port: 9000

            // from version 2.18.11
            property bool strava_treadmill: true
            property bool iconsole_rower: false

            // from version 2.18.14
            property bool proform_treadmill_1500_pro: false

            // from version 2.18.15
            property bool proform_505_cst_80_44: false

            // from version 2.18.16
            property bool proform_trainer_8_0: false

            // from version 2.18.18
            property bool tile_biggears_swap: false
            property bool treadmill_follow_wattage: false
            property bool fit_file_garmin_device_training_effect: false
            property bool proform_treadmill_705_cst_V80_44: false

            // from version 2.18.19
            property string  peloton_accesstoken: ""
            property string  peloton_refreshtoken: ""
            property string  peloton_lastrefresh: ""
            property string  peloton_expires: ""
            property string  peloton_code: ""

            property bool nordictrack_treadmill_1750_adb: false

            property bool tile_preset_powerzone_1_enabled: false
            property int tile_preset_powerzone_1_order: 55
            property real tile_preset_powerzone_1_value: 1.0
            property string tile_preset_powerzone_1_label: "Zone 1"
            property string tile_preset_powerzone_1_color: "white"

            property bool tile_preset_powerzone_2_enabled: false
            property int tile_preset_powerzone_2_order: 56
            property real tile_preset_powerzone_2_value: 2.0
            property string tile_preset_powerzone_2_label: "Zone 2"
            property string tile_preset_powerzone_2_color: "limegreen"

            property bool tile_preset_powerzone_3_enabled: false
            property int tile_preset_powerzone_3_order: 57
            property real tile_preset_powerzone_3_value: 3.0
            property string tile_preset_powerzone_3_label: "Zone 3"
            property string tile_preset_powerzone_3_color: "gold"

            property bool tile_preset_powerzone_4_enabled: false
            property int tile_preset_powerzone_4_order: 58
            property real tile_preset_powerzone_4_value: 4.0
            property string tile_preset_powerzone_4_label: "Zone 4"
            property string tile_preset_powerzone_4_color: "orange"

            property bool tile_preset_powerzone_5_enabled: false
            property int tile_preset_powerzone_5_order: 59
            property real tile_preset_powerzone_5_value: 5.0
            property string tile_preset_powerzone_5_label: "Zone 5"
            property string tile_preset_powerzone_5_color: "darkorange"

            property bool tile_preset_powerzone_6_enabled: false
            property int tile_preset_powerzone_6_order: 60
            property real tile_preset_powerzone_6_value: 6.0
            property string tile_preset_powerzone_6_label: "Zone 6"
            property string tile_preset_powerzone_6_color: "orangered"

            property bool tile_preset_powerzone_7_enabled: false
            property int tile_preset_powerzone_7_order: 61
            property real tile_preset_powerzone_7_value: 7.0
            property string tile_preset_powerzone_7_label: "Zone 7"
            property string tile_preset_powerzone_7_color: "red"  

            property bool proform_bike_PFEVEX71316_0: false
            property bool real_inclination_to_virtual_treamill_bridge: false
            property bool stryd_inclination_instead_treadmill: false

            // 2.18.20
            property bool domyos_elliptical_fmts: false
            property bool proform_xbike: false            
            property bool proform_225_csx_PFEX32925_INT_0: false
            property string peloton_current_user_id: ""

            // 2.18.22
            property bool trainprogram_pid_ignore_inclination: false
            property bool tile_hr_time_in_zone_1_enabled: false
            property int  tile_hr_time_in_zone_1_order: 62
            property bool tile_hr_time_in_zone_2_enabled: false
            property int  tile_hr_time_in_zone_2_order: 63
            property bool tile_hr_time_in_zone_3_enabled: false
            property int  tile_hr_time_in_zone_3_order: 64
            property bool tile_hr_time_in_zone_4_enabled: false
            property int  tile_hr_time_in_zone_4_order: 65
            property bool tile_hr_time_in_zone_5_enabled: false
            property int  tile_hr_time_in_zone_5_order: 66

            // 2.18.25
            property bool zwift_gear_ui_aligned: false
            property bool tacxneo2_disable_negative_inclination: false

            // 2.18.26
            property bool proform_performance_300i: false
            property bool android_antbike: false

            property bool tile_coretemperature_enabled: false
            property int  tile_coretemperature_order: 67

            property bool nordictrack_t65s_treadmill_81_miles: false
            property bool nordictrack_elite_800: false
            property bool ios_btdevice_native: false            
            property string inclinationResistancePoints: ""
            property int floatingwindow_type: 0
            property bool horizon_treadmill_7_0_at_24: false  // not used

            property bool nordictrack_treadmill_ultra_le: false            

            property bool tile_heat_time_in_zone_1_enabled: false
            property int  tile_heat_time_in_zone_1_order: 68
            property bool tile_heat_time_in_zone_2_enabled: false
            property int  tile_heat_time_in_zone_2_order: 69
            property bool tile_heat_time_in_zone_3_enabled: false
            property int  tile_heat_time_in_zone_3_order: 70
            property bool tile_heat_time_in_zone_4_enabled: false
            property int  tile_heat_time_in_zone_4_order: 71

            property bool proform_treadmill_carbon_tls: false

            // 2.19.1            
            property bool proform_treadmill_995i: false
            property bool rogue_echo_bike: false
            property int fit_file_garmin_device_training_effect_device: 3122            

            // 2.19.2
            property bool tile_hr_time_in_zone_individual_mode: false
            property bool wahoo_without_wheel_diameter: false

            // 2.20.3
            property bool technogym_group_cycle: false
            property int ant_bike_device_number: 0
            property int ant_heart_device_number: 0
            property int peloton_treadmill_walk_level: 1
            property int pid_heart_zone_erg_mode_watt_step: 5            

            // Automatic Virtual Shifting settings
            property bool automatic_virtual_shifting_enabled: false
            property int automatic_virtual_shifting_gear_up_cadence: 95
            property real automatic_virtual_shifting_gear_up_time: 2.0
            property int automatic_virtual_shifting_gear_down_cadence: 65
            property real automatic_virtual_shifting_gear_down_time: 2.0
            property int automatic_virtual_shifting_profile: 0
            property int automatic_virtual_shifting_climb_gear_up_cadence: 95
            property real automatic_virtual_shifting_climb_gear_up_time: 2.0
            property int automatic_virtual_shifting_climb_gear_down_cadence: 65
            property real automatic_virtual_shifting_climb_gear_down_time: 2.0
            property int automatic_virtual_shifting_sprint_gear_up_cadence: 95
            property real automatic_virtual_shifting_sprint_gear_up_time: 2.0
            property int automatic_virtual_shifting_sprint_gear_down_cadence: 65
            property real automatic_virtual_shifting_sprint_gear_down_time: 2.0
            property bool tile_auto_virtual_shifting_cruise_enabled: false
            property int tile_auto_virtual_shifting_cruise_order: 55
            property bool tile_auto_virtual_shifting_climb_enabled: false
            property int tile_auto_virtual_shifting_climb_order: 56
            property bool tile_auto_virtual_shifting_sprint_enabled: false
            property int tile_auto_virtual_shifting_sprint_order: 57
            property string proform_rower_ip: ""
            property string ftms_elliptical: "Disabled"
            
            property bool calories_active_only: false
            property real height: 175.0
            property bool calories_from_hr: false
            property int bike_power_offset: 0
            property int chart_display_mode: 0
            property bool zwift_play_vibration: true
            property bool toorxtreadmill_discovery_completed: false
            property bool taurua_ic90: false
            property bool proform_csx210: false
            property bool confirm_stop_workout: false                       
            property bool proform_rower_750r: false             
            property bool virtual_device_force_treadmill: false
            property bool proform_trainer_9_0: false
            property bool iconcept_ftms_treadmill_inclination_table: false
            property bool skandika_wiri_x2000_protocol: true
            property bool nordictrack_series_7: false
            property string kettler_usb_serialport: ""			
            property int kettler_usb_baudrate: 9600
            property bool nordictrack_se7i: false
            property real treadmill_speed_max: 100

            // Intervals.icu settings
            property string intervalsicu_accesstoken: ""
            property string intervalsicu_refreshtoken: ""
            property string intervalsicu_athlete_id: ""
            property bool intervalsicu_upload_enabled: true
            property string intervalsicu_suffix: "#QZ"
            property bool intervalsicu_date_prefix: false            

            property bool proform_treadmill_sport_3_0: false
            property bool rouvy_compatibility: false
            property bool tile_negative_inclination_enabled: false
            property int tile_negative_inclination_order: 75
            property bool tile_avg_pace_enabled: false
            property int  tile_avg_pace_order: 76

            // Garmin connect
            property string garmin_email: ""
            property string garmin_password: ""
            property bool garmin_upload_enabled: false
            property string garmin_access_token: ""
            property string garmin_refresh_token: ""
            property string garmin_token_type: ""
            property var garmin_expires_at: 0
            property var garmin_refresh_token_expires_at: 0
            property string garmin_domain: "garmin.com"
            property string garmin_last_refresh: ""

            property bool power_sensor_cadence_instead_treadmill: false

            property string garmin_oauth1_token: ""
            property string garmin_oauth1_token_secret: ""

			property bool domyos_treadmill_sync_start: false
			property string garmin_device_serial: "3313379353"
			property real treadmill_speed_min: 0
			property real peloton_treadmill_walking_min_speed: 0.0
			property real peloton_treadmill_running_min_speed: 0.0
			property bool trainprogram_auto_lap_on_segment: false

			property bool power_avg_3s: false
			property bool tile_power_avg_enabled: false
			property int tile_power_avg_order: 77
			property bool life_fitness_ic5: false
			property bool technogym_bike: false

			property bool kingsmith_r2_enable_hw_buttons: false
			property bool treadmill_direct_distance: false

			property bool domyos_treadmill_ts100: false
			property bool thinkrider_controller: false			
			property bool weight_kg_unit: false 
			property bool virtual_device_rower_pm5: false
			property bool tile_heart_show_as_percent: false
			property bool tile_hrv_enabled: false
			property int tile_hrv_order: 78                 

            property bool nordictrack_gx_4_5_pro: false            
            property double step_gain: 1.0
            property bool sportstech_esx500: false
            property bool proform_bike_325_csx_PFEX439210INT_0: false
            property bool proform_carbon_tlx_treadmill: false

            property bool nordictrack_vr21: false
            property bool gymstick_gx6_0_elliptical: false
            property bool cadence_sensor_as_treadmill: false
            property bool proform_trainer_8_0_pftl59721_int_0: false
            property bool proform_carbon_tl_PFTL59723_6: false
            property bool toputure_teb1: false
            property string ios_live_activity_compact_leading_metric: "Heart Rate"
            property string ios_live_activity_compact_trailing_metric: "Watt"
            property bool nordictrack_treadmill_commercial_le: false

            property bool umay_s100_treadmill: false            
            property bool gym_mode: false
            property bool tile_grade_adjusted_pace_enabled: false
            property int tile_grade_adjusted_pace_order: 79
            property bool cycplus_bc2_controller: false
      		property bool lifespan_bike: false

            property double power_sensor_speed_inclination_coeff_a: 0.0
            property double power_sensor_speed_inclination_coeff_b: 0.0

            property bool proform_carbon_tlx_v84_314_treadmill: false            
            property bool cscbike_custom_resistance_power_table: false
            property real cscbike_custom_resistance_level_1: 1
            property real cscbike_custom_watt_1: 100
            property real cscbike_custom_resistance_level_2: 15
            property real cscbike_custom_watt_2: 300
            property bool applewatch_as_treadmill_speed: false
            property bool gears_custom_table_enabled: false
            property string gears_custom_table: "1|1\n2|2\n3|3\n4|4\n5|5\n6|6\n7|7\n8|8\n9|9\n10|10\n11|11\n12|12\n13|13\n14|14\n15|15\n16|16\n17|17\n18|18\n19|19\n20|20\n21|21\n22|22\n23|23\n24|24"                        
            property bool proform_treadmill_cst_505_pftl59420_0: false

            property bool domyos_run100e: false

            property bool shortcuts_enabled: false
            property string shortcut_speed_plus: ""
            property string shortcut_speed_minus: ""
            property string shortcut_inclination_plus: ""
            property string shortcut_inclination_minus: ""
            property string shortcut_resistance_plus: ""
            property string shortcut_resistance_minus: ""
            property string shortcut_peloton_resistance_plus: ""
            property string shortcut_peloton_resistance_minus: ""
            property string shortcut_target_resistance_plus: ""
            property string shortcut_target_resistance_minus: ""
            property string shortcut_target_power_plus: ""
            property string shortcut_target_power_minus: ""
            property string shortcut_target_zone_plus: ""
            property string shortcut_target_zone_minus: ""
            property string shortcut_target_speed_plus: ""
            property string shortcut_target_speed_minus: ""
            property string shortcut_target_incline_plus: ""
            property string shortcut_target_incline_minus: ""
            property string shortcut_fan_plus: ""
            property string shortcut_fan_minus: ""
            property string shortcut_peloton_offset_plus: ""
            property string shortcut_peloton_offset_minus: ""
            property string shortcut_peloton_remaining_plus: ""
            property string shortcut_peloton_remaining_minus: ""
            property string shortcut_remaining_time_plus: ""
            property string shortcut_remaining_time_minus: ""
            property string shortcut_gears_plus: ""
            property string shortcut_gears_minus: ""
            property string shortcut_pid_hr_plus: ""
            property string shortcut_pid_hr_minus: ""
            property string shortcut_ext_incline_plus: ""
            property string shortcut_ext_incline_minus: ""
            property string shortcut_biggears_plus: ""
            property string shortcut_biggears_minus: ""
            property string shortcut_avs_cruise: ""
            property string shortcut_avs_climb: ""
            property string shortcut_avs_sprint: ""
            property string shortcut_power_avg: ""
            property string shortcut_erg_mode: ""
            property string shortcut_auto_resistance: ""
            property string shortcut_preset_resistance_1: ""
            property string shortcut_preset_resistance_2: ""
            property string shortcut_preset_resistance_3: ""
            property string shortcut_preset_resistance_4: ""
            property string shortcut_preset_resistance_5: ""
            property string shortcut_preset_speed_1: ""
            property string shortcut_preset_speed_2: ""
            property string shortcut_preset_speed_3: ""
            property string shortcut_preset_speed_4: ""
            property string shortcut_preset_speed_5: ""
            property string shortcut_preset_inclination_1: ""
            property string shortcut_preset_inclination_2: ""
            property string shortcut_preset_inclination_3: ""
            property string shortcut_preset_inclination_4: ""
            property string shortcut_preset_inclination_5: ""
            property string shortcut_preset_powerzone_1: ""
            property string shortcut_preset_powerzone_2: ""
            property string shortcut_preset_powerzone_3: ""
            property string shortcut_preset_powerzone_4: ""
            property string shortcut_preset_powerzone_5: ""
            property string shortcut_preset_powerzone_6: ""
            property string shortcut_preset_powerzone_7: ""
            property string shortcut_lap: ""
            property string shortcut_start_stop: ""
            property string garmin_last_seen_cycling_ftp_create_time: ""
            property string garmin_last_seen_running_ftp_create_time: ""
            property bool horizon_treadmill_omega_z: false

            property string app_language: "auto"

            property bool garmin_download_workouts_on_start: true
            property bool trainprogram_clipboard_workout_enabled: false
            property string shortcut_stop: ""
            property real trainprogram_warmup_speed: 420
            property real trainprogram_cooldown_speed: 420
            property real trainprogram_rest_speed: 420
            property bool trainprogram_sound_on_segment: false
            property bool tile_watt_color_enabled: true
            property bool tile_pace_color_enabled: true
            property bool treadmill_force_running_activity: false
            property bool proform_treadmill_105_cst: false            
            property real trainprogram_pid_hr_pushy_zone_limit: 0.8
            property real trainprogram_pid_hr_recovery_zone_limit: 60.0            
            property bool rpe_feel_popup_enabled: false
            property int zwiftplay_gear_ls1: 2
            property int zwiftplay_gear_ls2: 2
            property int zwiftplay_gear_rs1: 1
            property int zwiftplay_gear_rs2: 1
            property int zwiftplay_gear_paddle_left: 2
            property int zwiftplay_gear_paddle_right: 1
            property int zwiftplay_gear_lb: 0
            property int zwiftplay_gear_rb: 0
            // OpenBikeControl settings
            property bool mywhoosh_link_enabled: false
            property bool mywhoosh_link_override_gears: false
            property int mywhoosh_link_left_up: 1
            property int mywhoosh_link_left_down: 2
            property int mywhoosh_link_left_left: 0
            property int mywhoosh_link_left_right: 0
            property int mywhoosh_link_left_shoulder: 5
            property int mywhoosh_link_left_power: 0
            property int mywhoosh_link_right_y: 6
            property int mywhoosh_link_right_a: 0
            property int mywhoosh_link_right_b: 7
            property int mywhoosh_link_right_z: 0
            property int mywhoosh_link_right_shoulder: 0
            property int mywhoosh_link_right_power: 0
            property int mywhoosh_link_camera_value: 1
            property int mywhoosh_link_emote_value: 1
            property bool waterrower_usb: false
            property string freebeat_serialport: ""
            property bool nordictrack_elliptical_s700: false
            property bool virtual_device_tacx: false
            property bool renpho_bike_knob_gears: false
            property bool nordictrack_incline_trainer_x7i_ntl15010_0: false
            property bool custom_inclination_resistance_table_enabled: false
            property string custom_inclination_resistance_table: "0|4\n1|6\n2|8\n3|10\n4|11\n5|11.5\n6|12\n8|13\n10|14\n12|15\n15|16"
            property real power_sensor_speed_correction_threshold: 20.0
            property bool flow_fitness_runner_dtm2000i: false
            property bool nordictrack_incline_trainer_x7i_netl18716_0: false
            property bool android_landscape_cutout_margin: true
            property real watt_max: 9999
            property bool proform_trainer_8_0_pftl59721_0: false
            property bool android_landscape_cutout_prompt_shown: false
            property bool pafers_rower: false
            property bool android_notification_prompt_disabled: false
            property bool android_notification_v2: true
            property bool nordictrack_gx_le: false
            property bool proform_treadmill_305_cst: false
            property bool freemotion_t10_9b_hci: false
            property bool treadmill_runn_closed_loop: false
            property string treadmill_pid_heart_control: "Speed"

            property string life_fitness_first_name: ""
            property string life_fitness_last_name: ""
            property string life_fitness_token: ""
            property string life_fitness_preset_summary: ""
            property string life_fitness_username: ""
            property string life_fitness_password: ""
            property string life_fitness_api_key: ""
            property bool life_fitness_guest_login: false
            property int ui_text_scale: 100
            property bool ui_text_scale_system: true
            property bool ios_background_keepalive: false
            property bool treadmill_direct_distance_increment: false
            property int history_chart_power_order: 0
            property int history_chart_heart_order: 1
            property int history_chart_resistance_order: 2
            property int history_chart_peloton_resistance_order: 3
            property int history_chart_cadence_order: 4
            property int history_chart_power_distribution_order: 5
            property int history_chart_speed_inclination_order: 6
            property bool moovio_lynx_konect_2_0: false
            property real virtual_device_rower_cadence_gain: 1.0
            property real virtual_device_rower_cadence_offset: 0.0
            property bool proform_treadmill_sport_55: false
            property string daum_serialport: ""
            property real trainprogram_inclination_filter: 0.0
            property bool heart_rate_belt_suggest: false

            property bool proform_treadmill_sport_6_0: false
            // The look of the modern interface: main.qml keeps the same keys and applies them at
            // once. Declared here for the settings catalog; the page and the search read them
            // through window.ui and write both copies (setUiOption)
            property bool ui_modern: false
            property string ui_theme: "graphite"
            property string ui_accent: "violet"
            property string ui_theme_mode: "auto"
            property bool proform_treadmill_cst_505_pftl59420_2026: false
            property bool proform_use_console_gears: false
            property bool resistance_compatibility: false
            // Keep newly added properties at the end to preserve settings order on iOS.
            property bool strava_synthetic_gps_track: false
            property int rouvy_virtual_gearing_profile: 0

            property bool trixter_xdream_bike_enabled: false
            property bool trixter_xdream_bike_heartrate_enabled: true
            property bool trixter_xdream_bike_steering_enabled: true
            property int trixter_xdream_bike_steering_l : -45
            property int trixter_xdream_bike_steering_cl : -2
            property int trixter_xdream_bike_steering_cr : 2
            property int trixter_xdream_bike_steering_r : 45
            property int trixter_xdream_bike_steering_max : 45
            property int trixter_xdream_bike_connection_timeout_ms : 500
            property bool treadmill_calories_model: false
            property bool ui_modern_new_install_checked: false
            property bool ui_modern_offer_pending: false
            property int chart_smooth_lines: 0
            property int history_chart_heart_distribution_order: 7
            property int history_chart_power_curve_order: 8
            property int history_chart_pace_order: 9
            property bool wear_hr_auto_sleep: true

            property bool shimano_di2_controller: false
            property bool shimano_di2_swap: false
            property bool zwift_right_controller_only: false
            property bool fitshow_rower: false
            property string android_live_update_chip_metric: "Heart Rate"
            property bool proform_treadmill_generic: false
            property bool fitshow_bike_question: true
            property bool fitshow_rower_question: true
            property int floating_width_v2: 370
            property int floating_height_v2: 210
            property string android_live_update_chip_metric_treadmill: "Odometer"
            property string volava_usb_serialport: ""
            property int volava_usb_adc_high_resistance: 580
            property int volava_usb_adc_low_resistance: 1820
            property string console_type_hint_dismissed: ""
            property bool proform_rower_sport_rl_pfrw48120: false
            // Additional treadmill speed presets (append-only to preserve persisted settings order)
            property bool tile_preset_speed_6_enabled: false
            property int tile_preset_speed_6_order: 80
            property real tile_preset_speed_6_value: 13.0
            property string tile_preset_speed_6_label: "13 km/h"
            property string tile_preset_speed_6_color: "grey"
            property bool tile_preset_speed_7_enabled: false
            property int tile_preset_speed_7_order: 81
            property real tile_preset_speed_7_value: 14.0
            property string tile_preset_speed_7_label: "14 km/h"
            property string tile_preset_speed_7_color: "grey"
            property bool tile_preset_speed_8_enabled: false
            property int tile_preset_speed_8_order: 82
            property real tile_preset_speed_8_value: 15.0
            property string tile_preset_speed_8_label: "15 km/h"
            property string tile_preset_speed_8_color: "grey"
            property bool tile_preset_speed_9_enabled: false
            property int tile_preset_speed_9_order: 83
            property real tile_preset_speed_9_value: 16.0
            property string tile_preset_speed_9_label: "16 km/h"
            property string tile_preset_speed_9_color: "grey"
            property bool tile_preset_speed_10_enabled: false
            property int tile_preset_speed_10_order: 84
            property real tile_preset_speed_10_value: 17.0
            property string tile_preset_speed_10_label: "17 km/h"
            property string tile_preset_speed_10_color: "grey"
            property string shortcut_preset_speed_6: ""
            property string shortcut_preset_speed_7: ""
            property string shortcut_preset_speed_8: ""
            property string shortcut_preset_speed_9: ""
            property string shortcut_preset_speed_10: ""
            property bool nordictrack_vx450: false
            property bool nordictrack_tseries8_treadmill: false
            property bool bike_calories_model: false
            property bool external_erg_bias_compensation: false
            property bool ios_native_workout_session: false
            property bool tile_black_screen_enabled: false
            property int tile_black_screen_order: 85
            property string speed_sensor_name: "Disabled"
            property bool speed_sensor_as_bike: false

            property bool dkn_h2o_ar_tc174: false
            property double gears_max: 999.0
            property double gears_min: -999.0
            property bool pafers_treadmill_bh_zx20_dualkit: false

        }

        // The home page has its own Settings copy, read once when it is created: hand it every new
        // value of that copy right away, so the tile look shows without a restart (#466)
        Connections {
            target: settings
            function onUi_zoomChanged() { window.tileSettingChanged("ui_zoom", settings.ui_zoom) }
            function onTheme_tile_icon_enabledChanged() { window.tileSettingChanged("theme_tile_icon_enabled", settings.theme_tile_icon_enabled) }
            function onTheme_tile_background_colorChanged() { window.tileSettingChanged("theme_tile_background_color", settings.theme_tile_background_color) }
            function onTheme_background_colorChanged() { window.tileSettingChanged("theme_background_color", settings.theme_background_color) }
            function onTheme_tile_shadow_enabledChanged() { window.tileSettingChanged("theme_tile_shadow_enabled", settings.theme_tile_shadow_enabled) }
            function onTheme_tile_shadow_colorChanged() { window.tileSettingChanged("theme_tile_shadow_color", settings.theme_tile_shadow_color) }
            function onTheme_tile_secondline_textsizeChanged() { window.tileSettingChanged("theme_tile_secondline_textsize", settings.theme_tile_secondline_textsize) }
            function onTrainprogram_sound_on_segmentChanged() { window.tileSettingChanged("trainprogram_sound_on_segment", settings.trainprogram_sound_on_segment) }
        }

        // The heart rate sensor bar (HeartRateSuggestion.qml) saves its answer from C++, and this copy does not
        // read QSettings again: take the new value, so Heart Rate Options shows it while this page is open
        Connections {
            target: rootItem
            function onHeartRateSensorChosenFromOffer(name) { settings.heart_rate_belt_name = name }
            function onHeartRateSensorOfferTurnedOff() { settings.heart_rate_belt_suggest = false }
            // the console type bar (ConsoleTypeHint.qml) is drawn over this page too: keep its Don't ask again
            function onConsoleTypeHintDismissedSaved(dismissed) { settings.console_type_hint_dismissed = dismissed }
        }

        // The same for the Wahoo wheel circumference question (main.qml): No turns on the option from C++
        Connections {
            target: rootItem
            function onWahooWheelAnswered(withoutWheelDiameter) { settings.wahoo_without_wheel_diameter = withoutWheelDiameter }
        }

        // The same for the size of the Android floating window, resized by its corner handle
        Connections {
            target: rootItem
            function onFloatingSizeSaved(widthDp, heightDp) {
                settings.floating_width_v2 = widthDp
                settings.floating_height_v2 = heightDp
            }
        }


        function paddingZeros(text, limit) {
          if (text.length < limit) {
            return paddingZeros("0" + text, limit);
          } else {
            return text;
          }
        }

        function formatLimitDecimals(value, decimals) {
          const stringValue = value.toString();
          if(stringValue.includes('e')) {
              // TODO: remove exponential notation
              throw 'invald number';
          } else {
            const [integerPart, decimalPart] = stringValue.split('.');
            if(decimalPart) {
              return +[integerPart, decimalPart.slice(0, decimals)].join('.')
            } else {
              return integerPart;
            }
          }
        }

        function paceSecondsToTime(secondsPerKm) {
            return paddingZeros(formatLimitDecimals(secondsPerKm / 3600, 0).toString(), 2) + ":" +
                   paddingZeros(formatLimitDecimals((secondsPerKm / 60) % 60, 0).toString(), 2) + ":" +
                   paddingZeros(formatLimitDecimals(secondsPerKm % 60, 0).toString(), 2)
        }

        function timeToPaceSeconds(text) {
            var pieces = text.split(":")
            return (parseInt(pieces[0]) * 3600) + (parseInt(pieces[1]) * 60) + parseInt(pieces[2])
        }

        property var appLanguageNames: [
            { label: qsTr("Auto (System)"), value: "auto" },
            { label: qsTr("English"), value: "en" },
            { label: qsTr("Italian"), value: "it" },
            { label: qsTr("German"), value: "de" },
            { label: qsTr("French"), value: "fr" },
            { label: qsTr("Spanish"), value: "es" },
            { label: qsTr("Portuguese"), value: "pt" },
            { label: qsTr("Portuguese (Brazil)"), value: "pt_BR" },
            { label: qsTr("Russian"), value: "ru" },
            { label: qsTr("Chinese (Simplified)"), value: "zh_CN" },
            { label: qsTr("Chinese (Traditional)"), value: "zh_TW" },
            { label: qsTr("Japanese"), value: "ja" },
            { label: qsTr("Korean"), value: "ko" },
            { label: qsTr("Arabic"), value: "ar" },
            { label: "Hindi", value: "hi" },
            { label: qsTr("Turkish"), value: "tr" },
            { label: qsTr("Vietnamese"), value: "vi" },
            { label: qsTr("Polish"), value: "pl" },
            { label: qsTr("Ukrainian"), value: "uk" },
            { label: qsTr("Dutch"), value: "nl" },
            { label: qsTr("Thai"), value: "th" },
            { label: qsTr("Indonesian"), value: "id" },
            { label: qsTr("Romanian"), value: "ro" },
            { label: qsTr("Czech"), value: "cs" },
            { label: qsTr("Greek"), value: "el" },
            { label: qsTr("Swedish"), value: "sv" },
            { label: qsTr("Hungarian"), value: "hu" },
            { label: qsTr("Finnish"), value: "fi" },
            { label: qsTr("Norwegian"), value: "no" },
            { label: qsTr("Danish"), value: "da" },
            { label: qsTr("Hebrew"), value: "he" },
            { label: qsTr("Catalan"), value: "ca" }
        ]
        // A language without enough of a translation in this build is not offered
        property var appLanguageOptions: {
            var translated = rootItem.translatedLanguages
            return appLanguageNames.filter(function(option) {
                return option.value === "auto" || option.value === "en" || translated.indexOf(option.value) >= 0
            })
        }
        // The names of rootItem.metrics (bluetoothdevice::metrics()) as the lists of metrics show
        // them. Display only: the setting keeps the English name, bluetoothdevice::metricValueForSetting()
        // compares it and the iOS Live Activity picks the icon of the metric by it
        property var metricLabels: ({
            "Speed": qsTr("Speed"),
            "Inclination": qsTr("Inclination"),
            "Cadence": qsTr("Cadence"),
            "Elevation": qsTr("Elevation"),
            "Calories": qsTr("Calories"),
            "Odometer": qsTr("Odometer"),
            "Pace": qsTr("Pace"),
            "Resistance": qsTr("Resistance"),
            "Watt": qsTr("Watt"),
            "Weight Loss": qsTr("Weight Loss"),
            "AVG Watt": qsTr("AVG Watt"),
            "FTP": qsTr("FTP"),
            "Heart Rate": qsTr("Heart Rate"),
            "Fan": qsTr("Fan"),
            "Jouls": qsTr("Jouls"),
            "Lap Elapsed": qsTr("Lap Elapsed"),
            "Elapsed": qsTr("Elapsed"),
            "Moving Time": qsTr("Moving Time"),
            "Peloton Offset": qsTr("Peloton Offset"),
            "Peloton Resistance": qsTr("Peloton Resistance"),
            "Date Time": qsTr("Date Time"),
            "Target Resistance": qsTr("Target Resistance"),
            "Target Peloton Resistance": qsTr("Target Peloton Resistance"),
            "Target Cadence": qsTr("Target Cadence"),
            "Target Power": qsTr("Target Power"),
            "Gear": qsTr("Gear"),
            "Watt/Kg": qsTr("Watt/Kg")
        })
        Timer {
            id: settingsSearchDebounceTimer
            interval: 1500
            repeat: false
            onTriggered: settingsPane.updateFilteredSettings()
        }

        ColumnLayout {
            id: column1
            spacing: 0
            // Not tied to the bottom: the height of the column is the content height of the page, so
            // fill made an anchor loop; on a turn of the screen Qt gave up on it and the height stayed
            // as it was - a section opened after it could not be scrolled to its end
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right

            // Modern look: always on top of the page (the toolbar shows a search button only once it
            // has scrolled away), with a clear button inside the field and the "Changed" filter
            // next to it
            RowLayout {
                id: settingsSearchBar
                visible: settingsSearchVisible || window.ui.modern
                spacing: 8
                Layout.fillWidth: true
                Layout.topMargin: window.ui.modern ? 8 : 0
                Layout.bottomMargin: window.ui.modern ? 8 : 0

                UiTextField {
                    id: settingsSearchTextField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search settings")
                    // A text field has no accessible name, only its placeholder as the
                    // description. Android reads the first of name, description and value that is
                    // not empty (accessibleDescription() of main.cpp, as Qt 5.15 does), so
                    // TalkBack read "Search settings" and never the text typed: with a text the
                    // name carries both, as in the fields of the tiles. Empty name otherwise, the
                    // same as no name: the empty field reads its placeholder as before, and iOS,
                    // macOS and Windows read the text as the value of the field themselves
                    Accessible.name: Qt.platform.os === "android" && displayText.length > 0
                                     ? placeholderText + ": " + displayText : ""
                    selectByMouse: true
                    inputMethodHints: Qt.ImhNoPredictiveText
                    leftPadding: window.ui.modern ? 44 : undefined
                    rightPadding: window.ui.modern ? 44 : undefined
                    // A new search of one's own: back no longer returns to the previous one, and
                    // the result tapped before the index came is not wanted any more
                    onTextEdited: {
                        settingsPane.searchReturn = null
                        settingsPane.pendingJump = null
                        // nor the setting opened from outside before the catalog came
                        settingsPane.pendingSettingKey = ""
                    }
                    // textEdited does not come for a word still being composed
                    onPreeditTextChanged: {
                        if (preeditText.length > 0) {
                            settingsPane.searchReturn = null
                            settingsPane.pendingJump = null
                            settingsPane.pendingSettingKey = ""
                        }
                    }
                    // The text the search below was last started for
                    property string searchedText: ""
                    // displayText, not text: also the word still being composed (underlined). Its
                    // signal comes for every input method event, also with the text unchanged (a
                    // word committed): the same text keeps its results
                    onDisplayTextChanged: {
                        if (displayText === searchedText)
                            return
                        searchedText = displayText
                        if (settingsPane.restoringSearch)
                            return
                        settingsPane.settingsSearchActive = displayText.trim().length > 0 || settingsPane.changedOnly
                        settingsSearchDebounceTimer.stop()
                        if (displayText.trim().length === 0 && settingsPane.changedOnly) {
                            // The text cleared: the whole list of changed settings at once
                            settingsPane.updateFilteredSettings()
                        } else if (settingsPane.settingsSearchActive) {
                            settingsPane.filteredSettings = []
                            settingsPane.settingsSearchPending = true
                            settingsPane.loadSettingsCatalog()
                            settingsSearchDebounceTimer.restart()
                        } else {
                            settingsPane.filteredSettings = []
                            settingsPane.settingsSearchPending = false
                        }
                    }

                    UiIcon {
                        visible: window.ui.modern
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 22
                        name: "search"
                        color: window.ui.textMuted
                    }

                    MouseArea {
                        visible: window.ui.modern && settingsSearchTextField.displayText.length > 0
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        // The touch target of Material 3, 48 wide; the text stops 44 from the edge
                        width: 48
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Clear")
                        // As the classic "Clear": back no longer brings the cleared results up, a result
                        // tapped before the index came no longer opens (onTextEdited is not called for
                        // a text set here)
                        function clear() {
                            settingsPane.searchReturn = null
                            settingsPane.pendingJump = null
                            settingsPane.pendingSettingKey = ""
                            // clear(), not text = "": with only a word being composed text is already
                            // "", setting it does nothing and the word stays. clear() resets the input
                            // method first (on Android that commits the word into text) and then
                            // empties text (TextInput::clear; since Qt 6.2 clear() drops the word
                            // itself, QTBUG-95461)
                            settingsSearchTextField.clear()
                        }
                        // Qt 5.15: a double tap of the screen reader does not reach onClicked
                        Accessible.onPressAction: clear()
                        onClicked: clear()
                        UiIcon {
                            anchors.centerIn: parent
                            width: 20
                            height: 20
                            name: "close"
                            color: window.ui.textMuted
                        }
                    }
                }

                // Classic look: a toggle as in master; modern look: the filled pill when on
                UiButton {
                    text: qsTr("Changed")
                    checkable: true
                    checked: settingsPane.changedOnly
                    highlighted: window.ui.modern && settingsPane.changedOnly
                    onClicked: settingsPane.setChangedOnly(checked)
                }

                // Modern look: the bar stays, the field clears with its own button
                UiButton {
                    visible: !window.ui.modern
                    text: qsTr("Clear")
                    onClicked: settingsPane.hideSettingsSearch()
                }
            }

            Label {
                visible: settingsCatalogError.length > 0
                text: settingsCatalogError
                color: window.ui.modern ? window.ui.danger : Material.color(Material.Red)
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            ColumnLayout {
                id: settingsSearchResults
                visible: settingsSearchActive
                spacing: window.ui.modern ? 8 : 4
                Layout.fillWidth: true
                Layout.preferredWidth: Math.max(1, column1.width)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        // Modern look: Title Small 14 Medium, the size with the weight in one font
                        font: window.ui.modern ? Qt.font({ family: settingsPane.font.family,
                                                           pixelSize: window.ui.fontLabelLarge,
                                                           weight: Font.Medium })
                                               : settingsPane.searchFont(true)
                        // The catalog error above says it all: no "Searching..." or "No settings found"
                        visible: settingsCatalogError.length === 0
                        text: settingsCatalogLoading ? qsTr("Loading settings...") :
                              settingsSearchPending ? qsTr("Searching...") :
                              changedOnly && filteredSettings.length > 0 ?
                                  qsTr("Changed settings") + " (" + filteredSettings.length + ")" :
                              // With a text the changed settings may be there, just not matching it
                              changedOnly && settingsSearchTextField.displayText.trim().length === 0 ?
                                  qsTr("No changed settings") :
                              filteredSettings.length === 0 ? qsTr("No settings found") :
                              qsTr("Search results") + " (" + filteredSettings.length + ")"
                        // A status line, not an error: plain muted text in the modern look
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Red)
                        Layout.fillWidth: true
                        wrapMode: window.labelWrap
                    }

                    // Back to the defaults: the changed settings listed, after a confirmation
                    UiButton {
                        visible: changedOnly && filteredSettings.length > 0 &&
                                 !settingsCatalogLoading && !settingsSearchPending
                        text: qsTr("Reset all")
                        onClicked: resetChangedDialog.open()
                    }
                }

                // The classic look: the native dialog, as before; the modern one: a card. The reset
                // makes this page again, the dialog with it: only once the dialog has closed, not
                // from the answer itself
                UiMessageDialog {
                    id: resetChangedDialog
                    text: qsTr("Reset changed settings?")
                    informativeText: qsTr("Settings that go back to their default values: %1").arg(settingsPane.filteredSettings.length)
                    buttons: (MessageDialog.Yes | MessageDialog.No)
                    yesText: qsTr("Reset")
                    noText: qsTr("Cancel")
                    destructive: true
                    property bool confirmed: false
                    onYesClicked: confirmed = true
                    onClosed: {
                        if (!confirmed)
                            return
                        confirmed = false
                        settingsPane.resetListedSettings()
                    }
                }

                // Modern look, "Changed": Reset section of a block
                UiMessageDialog {
                    id: resetSectionDialog
                    text: qsTr("Reset section?")
                    informativeText: qsTr("Settings in ‚Äú%2‚Äù that go back to their default values: %1")
                                     .arg(settingsPane.resetSectionName ? settingsPane.changedIn(settingsPane.resetSectionName).length : 0)
                                     .arg(settingsPane.plainTitle(settingsPane.resetSectionName))
                    buttons: (MessageDialog.Yes | MessageDialog.No)
                    yesText: qsTr("Reset")
                    noText: qsTr("Cancel")
                    destructive: true
                    property bool confirmed: false
                    onYesClicked: confirmed = true
                    onClosed: {
                        if (!confirmed)
                            return
                        confirmed = false
                        settingsPane.resetSection(settingsPane.resetSectionName)
                    }
                }

                Repeater {
                    model: filteredSettings

                    delegate: Item {
                        id: searchResultFrame
                        property var entry: modelData
                        // Modern look, "Changed": every section is a block as on its page - the
                        // accent outline round its header and its cards, the cards 8 in from it, a
                        // header with the section and its reset above the first setting of the
                        // section. Every result draws its own piece of the outline, clipped to itself
                        readonly property bool inBlock: settingsPane.changedOnly && window.ui.modern
                        readonly property string section: inBlock ? settingsPane.sectionOf(entry) : ""
                        // The length checked in both: a new, shorter list may reach these bindings
                        // before the Repeater drops the result
                        readonly property bool firstInSection: inBlock &&
                            (index === 0 || index - 1 >= filteredSettings.length ||
                             settingsPane.sectionOf(filteredSettings[index - 1]) !== section)
                        readonly property bool lastInSection: inBlock &&
                            (index >= filteredSettings.length - 1 || settingsPane.sectionOf(filteredSettings[index + 1]) !== section)
                        // 16 between blocks: 8 of the spacing of the column and 8 here
                        readonly property real blockGap: firstInSection && index > 0 ? 8 : 0
                        readonly property real blockInset: inBlock ? 8 : 0
                        readonly property real blockBottom: lastInSection ? 8 : 0
                        // The header row of the block: 48 high, the title and Reset section in its
                        // middle; higher when a long path or a big text scale takes more
                        readonly property real headerHeight: firstInSection ? blockGap + sectionHeader.height : 0
                        width: Math.max(1, settingsSearchResults.width)
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: width
                        // Classic look: from the layout's own implicitHeight, as before
                        Layout.preferredHeight: window.ui.modern ? implicitHeight : searchResultContent.implicitHeight + 8
                        implicitWidth: width
                        // Modern look: the Reset button of "Changed" makes the title row 48 px high,
                        // the title sits in its middle, and 12 on top of that looked like a gap: 6
                        // there. At the bottom only when that row is also the last one (no
                        // description below). Classic look: 4 and 4, as before
                        readonly property bool controlOnTop: window.ui.modern && settingsPane.changedOnly
                        readonly property bool hasDescription: entry.description !== null && entry.description !== undefined &&
                                                               entry.description.length > 0
                        readonly property bool controlAtBottom: controlOnTop && !hasDescription
                        readonly property real topPad: window.ui.modern ? (controlOnTop ? 6 : 12) : 4
                        readonly property real bottomPad: window.ui.modern ? (controlAtBottom ? 6 : 12) : 4
                        // Modern look, the heights of a Material 3 list item: two lines (the title and
                        // the path) at least 72, the content in the middle; with a description at
                        // least 88, the content on top. The card only, without the header and the
                        // bottom of a block of "Changed"
                        readonly property real minHeight: window.ui.modern ? (hasDescription ? 88 : 72) : 0
                        implicitHeight: headerHeight +
                                        Math.max(minHeight,
                                                 (window.ui.modern ? modernResultContent.height : searchResultContent.implicitHeight) +
                                                 topPad + bottomPad) +
                                        blockBottom
                        // With the card's title in front inside a card section ("METS: order index")
                        readonly property string titleText: window.ui.modern ? settingsPane.modernTitle(entry)
                                                                             : settingsPane.searchTitle(entry)

                        // This result's piece of the outline of its block: down to the next result
                        // (over the spacing of the column) unless it is the last of the section;
                        // the rounded ends only at the first and the last
                        Item {
                            visible: searchResultFrame.inBlock
                            clip: true
                            z: -1
                            y: searchResultFrame.blockGap
                            width: parent.width
                            height: parent.height - y + (searchResultFrame.lastInSection ? 0 : settingsSearchResults.spacing)
                            UiFrame {
                                readonly property real over: 2 * radius
                                y: searchResultFrame.firstInSection ? 0 : -over
                                width: parent.width
                                height: parent.height - y + (searchResultFrame.lastInSection ? 0 : over)
                                radius: 24
                                stroke: window.ui.accent
                                strokeWidth: 1
                            }
                        }

                        // The header of the block: the last level of the path as its title, the levels
                        // above it on one line over it, and Reset section as an icon at the right.
                        // Not a RowLayout, as in the card below (QTBUG-86371): at a big text scale
                        // the title ran under the cards
                        Item {
                            id: sectionHeader
                            visible: searchResultFrame.firstInSection
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            // The title 16 in from the outline (the text of the cards is 24 in: the
                            // cards 8 in, their text 16 in them); the right edge is the one of the
                            // cards, 8 in from the outline
                            anchors.leftMargin: 16
                            anchors.rightMargin: searchResultFrame.blockInset
                            anchors.topMargin: searchResultFrame.blockGap
                            // 48 for one line; 12 above and below a longer title
                            height: Math.max(48, sectionTitles.height)
                            readonly property string fullPath: settingsPane.plainTitle(searchResultFrame.section)
                            readonly property int lastCut: fullPath.lastIndexOf(" ‚Ä∫ ")
                            Column {
                                id: sectionTitles
                                anchors.left: parent.left
                                anchors.right: resetSectionButton.left
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                topPadding: 12
                                bottomPadding: 12
                                Label {
                                    // The levels above: Body Small 12, one line, cut at the end
                                    visible: sectionHeader.lastCut >= 0
                                    width: parent.width
                                    text: visible ? sectionHeader.fullPath.slice(0, sectionHeader.lastCut) : ""
                                    font.pixelSize: window.ui.fontBodySmall
                                    color: window.ui.textMuted
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                    textFormat: Text.PlainText
                                }
                                Label {
                                    // Title Small 14 Medium
                                    width: parent.width
                                    text: sectionHeader.lastCut >= 0 ? sectionHeader.fullPath.slice(sectionHeader.lastCut + 3)
                                                                     : sectionHeader.fullPath
                                    font.pixelSize: window.ui.fontLabelLarge
                                    font.weight: Font.Medium
                                    color: window.ui.accent
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                }
                            }
                            // 48 wide, the icon 16 in from the right edge of the cards: the same
                            // column as the reset icons of the cards. A flat UiButton, as theirs
                            UiButton {
                                id: resetSectionButton
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                flat: true
                                implicitWidth: 48
                                leftPadding: 0
                                rightPadding: 0
                                Accessible.name: qsTr("Reset section") + ": " + sectionHeader.fullPath
                                UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: "restart_alt"; color: window.ui.textMuted }
                                onClicked: {
                                    settingsPane.resetSectionName = searchResultFrame.section
                                    resetSectionDialog.open()
                                }
                            }
                        }

                        // Modern look: a filled card like the other groups instead of a grey frame
                        Rectangle {
                            anchors.fill: parent
                            anchors.topMargin: searchResultFrame.headerHeight
                            anchors.leftMargin: searchResultFrame.blockInset
                            anchors.rightMargin: searchResultFrame.blockInset
                            anchors.bottomMargin: searchResultFrame.blockBottom
                            color: window.ui.modern ? (resultArea.pressed ? window.ui.surfaceHighest : window.ui.surfaceHigh)
                                                    : (resultArea.pressed ? Qt.rgba(0.5, 0.5, 0.5, 0.2) : "transparent")
                            border.color: Material.color(Material.Grey)
                            border.width: window.ui.modern ? 0 : 1
                            radius: window.ui.modern ? 16 : 2
                        }

                        // The value as text: a binding on the setting, so it follows a change
                        // made on its page
                        readonly property string valueText: settingsPane.searchValueText(entry)
                        readonly property bool valueOn: entry.type === "boolean" && valueText.length > 0 &&
                                                        !!settingsPane.settingValue(entry)

                        function open() {
                            if (entry.catalogKind === "page")
                                settingsPane.openPageResult(entry)
                            else
                                settingsPane.jumpToSetting(entry)
                        }

                        // A tap on the card opens the setting itself, the one way to change it.
                        // For the screen reader a button; the value goes into the name: Qt 5.15
                        // on Android reads the description only without a name
                        MouseArea {
                            id: resultArea
                            anchors.fill: parent
                            anchors.topMargin: searchResultFrame.headerHeight
                            anchors.leftMargin: searchResultFrame.blockInset
                            anchors.rightMargin: searchResultFrame.blockInset
                            anchors.bottomMargin: searchResultFrame.blockBottom
                            onClicked: searchResultFrame.open()
                            Accessible.role: Accessible.Button
                            Accessible.name: settingsPane.plainTitle(searchResultFrame.titleText) +
                                             (searchResultFrame.valueText.length > 0 ? ": " + searchResultFrame.valueText : "")
                            Accessible.onPressAction: searchResultFrame.open()
                        }

                        // Modern look: the title, the path and the description wrap. With a text that
                        // wraps, Qt 5.15.0 (Android) gives up a RowLayout half way ("Detected recursive
                        // rearrange", QTBUG-86371, fixed in 5.15.7): its invalidate() sets the implicit
                        // size at once. So anything that wraps in this card - widths by anchors, the
                        // height from the text, no Qt Quick Layout around it. Classic look: the layout
                        // below, as it was
                        Column {
                            id: modernResultContent
                            visible: window.ui.modern
                            spacing: 2
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            // 16 in from the edge of the card, as Material 3; without a description
                            // in the middle of the card (its height without the header and the
                            // bottom of a block)
                            anchors.leftMargin: 16 + searchResultFrame.blockInset
                            anchors.rightMargin: 16 + searchResultFrame.blockInset
                            anchors.topMargin: searchResultFrame.headerHeight +
                                (searchResultFrame.hasDescription ? searchResultFrame.topPad
                                 : Math.max(searchResultFrame.topPad,
                                            (searchResultFrame.implicitHeight - searchResultFrame.headerHeight -
                                             searchResultFrame.blockBottom - height) / 2))

                            Item {
                                id: modernResultRow
                                width: parent.width
                                height: Math.max(modernResultTitles.height, modernResultTrailing.height)

                                Column {
                                    id: modernResultTitles
                                    anchors.left: parent.left
                                    anchors.right: modernResultTrailing.left
                                    anchors.rightMargin: modernResultTrailing.width > 0 ? 8 : 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2

                                    Label {
                                        // Body Large, Medium; a capital first letter - the fields of
                                        // a tile preset are "value:" and "label:" on their page
                                        width: parent.width
                                        readonly property string plain: settingsPane.plainTitle(searchResultFrame.titleText)
                                        text: plain.charAt(0).toUpperCase() + plain.slice(1)
                                        font.pixelSize: window.ui.fontBody
                                        font.weight: Font.Medium
                                        wrapMode: Text.WordWrap
                                        // The card's MouseArea carries the name: a tap of the
                                        // screen reader on the text reaches the card
                                        Accessible.ignored: true
                                    }

                                    // The full path, in the accent colour as the way to the setting;
                                    // not repeated under the header of a block of "Changed"
                                    Label {
                                        visible: !searchResultFrame.inBlock
                                        width: parent.width
                                        text: settingsPane.plainTitle(settingsPane.sectionOf(entry))
                                        color: window.ui.accent
                                        font.pixelSize: window.fontHint
                                        bottomPadding: window.hintGap
                                        wrapMode: Text.WordWrap
                                        Accessible.ignored: true
                                    }
                                }

                                Row {
                                    id: modernResultTrailing
                                    anchors.right: parent.right
                                    // "Changed": the reset button 48 wide, its icon 16 in from the
                                    // edge of the card, as the title on the left
                                    anchors.rightMargin: settingsPane.changedOnly ? -12 : 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    // value -> reset icon: the 12 inside the button is the gap
                                    spacing: settingsPane.changedOnly ? 0 : 8

                                    // The value as text, as wide as 42 % of the card at most, cut at
                                    // the end; nothing when the value is not known. "On" in the accent
                                    // in the search; "Changed" lists only values, all of them muted
                                    Label {
                                        visible: searchResultFrame.valueText.length > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Math.min(implicitWidth, Math.max(0, searchResultFrame.width * 0.42))
                                        text: searchResultFrame.valueText
                                        color: searchResultFrame.valueOn && !settingsPane.changedOnly ? window.ui.accent
                                                                                                       : window.ui.textMuted
                                        // Body Medium 14
                                        font.pixelSize: window.ui.fontLabelLarge
                                        horizontalAlignment: Text.AlignRight
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                        textFormat: Text.PlainText
                                        Accessible.ignored: true
                                    }

                                    UiIcon {
                                        visible: !settingsPane.changedOnly
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 22
                                        height: 22
                                        name: "chevron_right"
                                        color: window.ui.textMuted
                                    }

                                    // Over the card's MouseArea: a tap here resets, the rest of the
                                    // card still opens the setting
                                    // A flat UiButton: the state layer of the modern look, no ripple
                                    UiButton {
                                        visible: settingsPane.changedOnly
                                        anchors.verticalCenter: parent.verticalCenter
                                        flat: true
                                        implicitWidth: 48
                                        leftPadding: 0
                                        rightPadding: 0
                                        Accessible.name: qsTr("Reset") + ": " + settingsPane.plainTitle(searchResultFrame.titleText)
                                        UiIcon { anchors.centerIn: parent; width: 24; height: 24; name: "restart_alt"; color: window.ui.textMuted }
                                        onClicked: settingsPane.resetSetting(entry)
                                    }
                                }
                            }

                            Label {
                                visible: searchResultFrame.hasDescription
                                width: parent.width
                                text: entry._translatedDescription || entry.description || ""
                                color: window.ui.textMuted
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                Accessible.ignored: true
                            }
                        }

                        ColumnLayout {
                            id: searchResultContent
                            visible: !window.ui.modern
                            spacing: 2
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 4

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 2

                                    Label {
                                        font: settingsPane.searchFont(true)
                                        text: settingsPane.searchTitle(entry)
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                    }

                                    Label {
                                        text: settingsPane.parentDisplayName(entry)
                                        color: Material.color(Material.Grey)
                                        font.pixelSize: window.fontHint
                                        bottomPadding: window.hintGap
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                    }
                                }

                                // "On" in the accent; as wide as 42 % of the card at most, cut at
                                // the end; nothing when the value is not known
                                Label {
                                    font: settingsPane.searchFont(false)
                                    visible: searchResultFrame.valueText.length > 0
                                    text: searchResultFrame.valueText
                                    color: searchResultFrame.valueOn ? Material.accent : Material.color(Material.Grey)
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                    textFormat: Text.PlainText
                                    Accessible.ignored: true
                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.maximumWidth: Math.max(0, searchResultFrame.width * 0.42)
                                }

                                Label {
                                    font: settingsPane.searchFont(true)
                                    text: "‚Ä∫"
                                    color: Material.color(Material.Grey)
                                    Accessible.ignored: true
                                    Layout.alignment: Qt.AlignVCenter
                                }

                                // Over the card's MouseArea: a tap here resets, the rest of the
                                // card still opens the setting. No insets: the card keeps nearly
                                // its height
                                UiButton {
                                    visible: settingsPane.changedOnly
                                    text: qsTr("Reset")
                                    topInset: 0
                                    bottomInset: 0
                                    Accessible.name: qsTr("Reset") + ": " + settingsPane.plainTitle(settingsPane.searchTitle(entry))
                                    onClicked: settingsPane.resetSetting(entry)
                                    Layout.alignment: Qt.AlignVCenter
                                }
                            }

                            Label {
                                visible: entry.description !== null && entry.description !== undefined && entry.description.length > 0
                                Layout.preferredHeight: visible ? implicitHeight : 0
                                Layout.maximumHeight: visible ? implicitHeight : 0
                                text: entry._translatedDescription || entry.description || ""
                                color: Material.color(Material.Lime)
                                font.bold: true
                                font.italic: true
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                id: settingsContent
                visible: !settingsSearchActive
                spacing: 0
                Layout.fillWidth: true

            AccordionElement {
                id: generalOptionsAccordion
                title: qsTr("General Options")
                iconName: "tune"
                indicatRectColor: Material.color(Material.Grey)
                textColor: Material.color(Material.Grey)
                color: Material.backgroundColor
                //width: 640
                //anchors.top: acc1.bottom
                //anchors.topMargin: 10
                accordionContent: ColumnLayout {
                    spacing: 0
                    UiSettingsRow {
                        spacing: 10
                        Label {
                            Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                            id: labelAppLanguage
                            text: qsTr("App Language:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        UiComboBox {
                            id: appLanguageCombo
                            model: appLanguageOptions
                            textRole: "label"
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onActivated: displayText = currentText
                            Component.onCompleted: {
                                var selected = settings.app_language
                                var i
                                for (i = 0; i < appLanguageOptions.length; i++) {
                                    if (appLanguageOptions[i].value === selected) {
                                        currentIndex = i
                                        return
                                    }
                                }
                                currentIndex = 0
                            }
                        }
                        UiButton {
                            applyOnSelect: false
                            id: okAppLanguageButton
                            text: qsTr("OK")
                            // Grey while the saved language is chosen, as the OK of the fields
                            saveGated: true
                            enabled: appLanguageCombo.currentIndex >= 0
                                     && appLanguageOptions[appLanguageCombo.currentIndex].value !== settings.app_language
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: {
                                settings.app_language = appLanguageOptions[appLanguageCombo.currentIndex].value
                                // Last: the page is made again, the new one shows the toast
                                settingsPane.applyAppLanguage(settings.app_language)
                            }
                        }
                    }
                    Label {
                        text: qsTr("Choose Auto to follow your device language, or pick a specific language for QZ.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelWeight
                            text: qsTr("Player Weight") + " (" + ((settings.miles_unit && !settings.weight_kg_unit)?qsTr("lbs"):qsTr("kg")) + ")"
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: weightTextField
                            minimum: 1
                            // 2 decimals as the field takes: 78 kg is 171.96035999999998 lbs unrounded
                            savedText: Number(((settings.miles_unit && !settings.weight_kg_unit)?settings.weight * 2.20462:settings.weight).toFixed(2))
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: if (valid) settings.weight = ((settings.miles_unit && !settings.weight_kg_unit)?value / 2.20462:value)
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okWeightButton
                            text: qsTr("OK")
                            enabled: weightTextField.valid && weightTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.weight = ((settings.miles_unit && !settings.weight_kg_unit)?weightTextField.value / 2.20462:weightTextField.value); toast.show(qsTr("Setting saved!")); }
                        }
                    }
                    Label {
                        text: qsTr("Enter your weight in kilograms so QZ can more accurately calculate calories burned. NOTE: If you choose to use miles as the unit for distance traveled, you will be asked to enter your weight in pounds (lbs) unless you enable 'Use kg for weight'.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelHeight
                            text: qsTr("Player Height") + " (" + (settings.miles_unit?qsTr("ft/in"):qsTr("cm")) + ")"
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsFormatField {
                            id: heightTextField
                            format: settings.miles_unit ? "heightFtIn" : "heightCm"
                            numberField: !settings.miles_unit
                            savedText: settings.miles_unit ? Math.floor(settings.height / 30.48) + "'" + Math.round((settings.height % 30.48) / 2.54) + '"' : settings.height
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: {
                                if (settings.miles_unit) {
                                    var parts = text.match(/(\d+)[\s''\u2018\u2019]*(\d+)/);
                                    if (parts) {
                                        settings.height = parseInt(parts[1]) * 30.48 + parseInt(parts[2]) * 2.54;
                                    }
                                } else {
                                    settings.height = parseFloat(text);
                                }
                            }
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okHeightButton
                            text: qsTr("OK")
                            enabled: heightTextField.valid && heightTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: {
                                if (settings.miles_unit) {
                                    var parts = heightTextField.text.match(/(\d+)[\s''\u2018\u2019]*(\d+)/);
                                    if (parts) {
                                        settings.height = parseInt(parts[1]) * 30.48 + parseInt(parts[2]) * 2.54;
                                    } else {
                                        toast.show(qsTr("Invalid format! Use feet'inches (e.g., 6'2\")"));
                                        return;
                                    }
                                } else {
                                    settings.height = parseFloat(heightTextField.text);
                                }
                                toast.show(qsTr("Setting saved!"));
                            }
                        }
                    }
                    Label {
                        text: qsTr("Enter your height for more accurate BMR and active calories calculation. Use centimeters for metric or feet'inches\" format (e.g., 5'10\") for imperial units.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelAge
                            text: qsTr("Player Age:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: ageTextField
                            decimals: 0
                            minimum: 1
                            maximum: 120
                            savedText: settings.age
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: if (valid) settings.age = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okAgeButton
                            text: qsTr("OK")
                            enabled: ageTextField.valid && ageTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.age = ageTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Enter your age so that calories burned can be more accurately calculated.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelSex
                            text: qsTr("Gender:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        ValueComboBox {
                            id: sexTextField
                            model: [ "Male", "Female" ]
                            labels: ({ "Male": qsTr("Male"), "Female": qsTr("Female") })
                            savedText: settings.sex
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onActivated: {
                                console.log("combomodel activated" + sexTextField.currentIndex)
                             }

                        }
                        UiButton {
                            id: okSex
                            text: qsTr("OK")
                            enabled: sexTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.sex = sexTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Select your gender so that calories burned can be more accurately calculated.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }


                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelFTP
                            text: qsTr("FTP value:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: ftpTextField
                            minimum: 1
                            maximum: 2000
                            savedText: settings.ftp
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            onAccepted: if (valid) settings.ftp = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okFTPButton
                            text: qsTr("OK")
                            enabled: ftpTextField.valid && ftpTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.ftp = ftpTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("If you train to specific output (or watts) levels, for example in Peloton Power Zone classes,and have taken an FTP test (Functional Threshold Power), enter your FTP here. This number is used to calculate your Power Zones (Zones 1 to 7 for Peloton and 1 to 6 for Zwift).")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            text: qsTr("Critical Power Run value:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: ftpRunTextField
                            minimum: 1
                            maximum: 2000
                            savedText: settings.ftp_run
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            onAccepted: if (valid) settings.ftp_run = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            enabled: ftpRunTextField.valid && ftpRunTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.ftp_run = ftpRunTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("If you train to specific output (or watts) levels, for example with Stryd,and have taken an CP test (Critical Power Test), enter your CP here. This number is used to calculate your RSS.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    UiSettingsRow {
                        spacing: 10
                        Label {
                            Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                            id: labelNickname
                            text: qsTr("Nickname:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsTextField {
                            id: nicknameTextField
                            savedText: settings.user_nickname
                            horizontalAlignment: parent.stackedRow ? Text.AlignLeft : Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onAccepted: settings.user_nickname = text
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okNicknameButton
                            text: qsTr("OK")
                            enabled: nicknameTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.user_nickname = nicknameTextField.text; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("No need to enter data here. It is for a possible future QZ feature.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    UiSettingsRow {
                        spacing: 10
                        Label {
                            Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                            id: labelEmail
                            text: qsTr("Email:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsTextField {
                            id: emailTextField
                            savedText: settings.user_email
                            horizontalAlignment: parent.stackedRow ? Text.AlignLeft : Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            validator: EmailValidator {}
                            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase
                            onAccepted: settings.user_email = text
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okEmailButton
                            text: qsTr("OK")
                            enabled: emailTextField.acceptableInput && emailTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.user_email = emailTextField.text; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Enter your email address to receive an automated email with stats and charts when you hit STOP at the end of each workout. Make sure there are no spaces before or after the email address; this is the most common reason the automated email is not sent. Privacy Note: Email addresses are not collected by the developer and are only saved locally on your device.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: unitDelegate
                        text: qsTr("Use Miles unit in UI")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.miles_unit
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        // Written at once, not after the delay of Settings: back on the home page
                        // the tile titles are read with the new units
                        onClicked: { settings.miles_unit = checked; settings.setValue("miles_unit", checked) }
                    }

                    Label {
                        text: qsTr("Turn on if you want QZ to display distance traveled in miles. Default is off and set to kilometers.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: weightKgUnitDelegate
                        text: qsTr("Use kg for weight")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.weight_kg_unit
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: { settings.weight_kg_unit = checked; settings.setValue("weight_kg_unit", checked) }
                        visible: settings.miles_unit
                    }

                    Label {
                        text: qsTr("Turn on if you want to use kilograms (kg) for weight instead of pounds (lbs). Useful for UK users who use miles for distance but kg for weight.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                        visible: settings.miles_unit
                    }

                    IndicatorOnlySwitch {
                        id: pauseOnStartDelegate
                        text: qsTr("Pause when App Starts")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.pause_on_start
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.pause_on_start = checked
                    }

                    Label {
                        text: qsTr("Turn on to set QZ to always open in PAUSE mode. This is important for Peloton classes so that you can sync the start of your QZ workout with the start of the Peloton class. Turn off to have QZ start tracking and timing your workout as soon as it opens.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: continuousMovingDelegate
                        text: qsTr("Continuous Moving")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.continuous_moving
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.continuous_moving = checked
                    }

                    Label {
                        text: qsTr("Turn this on for: - Peloton Bootcamp classes or other workouts that are on and off the bike or treadmill. QZ will continue to track your workout even when you step away from your equipment. - Capturing non-equipment-based workouts, such as yoga or strength training. NOTE: All such workouts are labeled as ‚ÄúRides‚Äù in Strava, but you can edit the label in Strava.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }                    
                }
            }

            /*Label {
                id: zwiftInfoLabel
                text: qsTr("Zwift users: keep this setting off")
                font.bold: yes
                font.italic: yes
                font.pixelSize: window.fontHint
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                verticalAlignment: Text.AlignVCenter
                color: Material.color(Material.Red)
            }*/

            AccordionElement {
                id: heartRateOptionsAccordion
                title: qsTr("Heart Rate Options")
                iconName: "favorite"
                indicatRectColor: Material.color(Material.Grey)
                textColor: Material.color(Material.Grey)
                color: Material.backgroundColor
                accordionContent: ColumnLayout {
                    spacing: 0
                    IndicatorOnlySwitch {
                        text: qsTr("Heart Rate service outside FTMS")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.bike_heartrate_service
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: { settings.bike_heartrate_service = checked; window.settings_restart_to_apply = true; }
                    }

                    Label {
                        text: qsTr("(For Android Version 10 and above, this setting cannot be changed. This setting can be changed for Android Version 9 and below and for iOS.) When this setting is turned off, QZ sends heart rate data in a format designed to improve compatibility with third-party apps, such as Zwift and Peloton. Default is off.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchBultinDelegate
                        text: qsTr("Disable HRM from Machinery")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.heart_ignore_builtin
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.heart_ignore_builtin = checked
                    }

                    Label {
                        text: qsTr("Turn this on to prevent a built-in heart rate monitor (HRM) on your exercise equipment from sending that data to QZ. This allows QZ to connect to your external HRM, such as a chest band or Apple Watch.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchBultinKcalDelegate
                        text: qsTr("Disable KCal from Machinery")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.kcal_ignore_builtin
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.kcal_ignore_builtin = checked
                    }

                    Label {
                        text: qsTr("This prevents your bike or treadmill from sending its calories-burned calculation to QZ and defaults to QZ's more accurate calculation.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchActiveCaloriesOnlyDelegate
                        text: qsTr("Calculate Active Calories Only")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.calories_active_only
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.calories_active_only = checked
                    }

                    Label {
                        text: qsTr("Enable to calculate only active calories (excluding basal metabolic rate) similar to Apple Watch. When disabled, total calories including BMR are calculated. This affects both display and Apple Health integration.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchCaloriesFromHRDelegate
                        text: qsTr("Calculate Calories from Heart Rate")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.calories_from_hr
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.calories_from_hr = checked
                    }

                    Label {
                        text: qsTr("Enable to calculate calories based on heart rate data instead of power. Requires heart rate sensor connection for accurate calorie estimation.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchTreadmillCaloriesModelDelegate
                        text: qsTr("Treadmill Calories from Walking/Running Model")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.treadmill_calories_model
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.treadmill_calories_model = checked
                        Accessible.onPressAction: { toggle(); settings.treadmill_calories_model = checked }
                    }

                    Label {
                        text: qsTr("Treadmills whose console does not report calories. Calories come from belt speed, incline and your weight, height, age and sex, using a walking model below your walk-to-run speed (set by your height) and a running model above it. Turn off to use the power-based value instead. A console that reports calories, an external power sensor (Stryd etc.), and Calculate Calories from Heart Rate when it is on, still take priority.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchWearHrAutoSleepDelegate
                        text: qsTr("Wear OS Watch Heart Rate Sleeps Between Workouts")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.wear_hr_auto_sleep
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.wear_hr_auto_sleep = checked
                        Accessible.onPressAction: { toggle(); settings.wear_hr_auto_sleep = checked }
                    }

                    Label {
                        text: qsTr("With the QZ app on a Wear OS watch, the watch measures heart rate only during a workout and sleeps in between, which saves its battery. Turn off to keep it measuring whenever QZ is open on the phone, for example for workouts where the equipment reports no speed or cadence.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: switchBikeCaloriesModelDelegate
                        text: qsTr("Bike Calories from Cycling Model")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.bike_calories_model
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.bike_calories_model = checked
                        Accessible.onPressAction: { toggle(); settings.bike_calories_model = checked }
                    }

                    Label {
                        text: qsTr("Use the ACSM cycling model to estimate calories from power and body weight. Turn off to use the legacy formula. Calories reported by the bike and heart rate calories when enabled still take priority.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    Label {
                        id: labelHeartRateBelt
                        text: qsTr("Heart Belt Name:")
                        // Modern look: apart from the description above it, the name of a picker below
                        topPadding: window.ui.modern ? 16 : 0
                        Layout.fillWidth: true
                        wrapMode: window.labelWrap
                    }
                    RowLayout {
                        spacing: 10
                        DeviceComboBox {
                            id: heartBeltNameTextField
                            labels: ({ "Disabled": qsTr("Disabled") })
                            savedText: settings.heart_rate_belt_name
                            Layout.fillHeight: false
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onActivated: {
                                console.log("combomodel activated" + heartBeltNameTextField.currentIndex)
                             }

                        }
                        UiButton {
                            applyOnSelect: false
                            id: okHeartBeltNameButton
                            text: qsTr("OK")
                            enabled: heartBeltNameTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.heart_rate_belt_name = stripRssi(heartBeltNameTextField.value); heartBeltNameTextField.showSaved(); rootItem.reconnectHeartRateBelt(settings.heart_rate_belt_name); toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        id: appleWatchLabel
                        text: qsTr("Apple Watch users: leave it disabled! Just open the app on your watch")
                        font.bold: true
                        font.italic: true
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.warning : Material.color(Material.Red)
                    }

                    UiButton {
                        id: refreshHeartBeltNameButton
                        wrapsText: true
                        text: qsTr("Refresh Devices List")
                        Layout.maximumWidth: window.ui.modern ? parent.width : Number.POSITIVE_INFINITY
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        onClicked: refresh_bluetooth_devices_clicked();
                    }

                    IndicatorOnlySwitch {
                        id: switchHeartRateBeltSuggestDelegate
                        text: qsTr("Search for a Heart Rate Sensor at Start")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.heart_rate_belt_suggest
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.heart_rate_belt_suggest = checked
                    }
                    // a tap on the switch replaces its binding: "Don't ask again" on the bar after that still shows here
                    Connections {
                        target: settings
                        function onHeart_rate_belt_suggestChanged() { switchHeartRateBeltSuggestDelegate.checked = settings.heart_rate_belt_suggest }
                    }

                    Label {
                        text: qsTr("During the first 5 minutes after the fitness machine connects, while no heart rate comes, QZ searches for a heart rate sensor once a minute: it connects the chosen heart belt as soon as it is found or, with none chosen, offers one found nearby. A tap on the heart rate tile or the Bluetooth icon on the home page searches at any time.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    AccordionElement {
                        id: heartRateZoneAccordion
                        title: qsTr("Heart Rate Zone Options")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: ColumnLayout {
                            spacing: 0
                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelheartRateZone1Ratio
                                    text: qsTr("Zone 1 %:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: heartRateZone1TextField
                                    maximum: 100
                                    savedText: settings.heart_rate_zone1
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: if (valid) settings.heart_rate_zone1 = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okHeartRateZone1Button
                                    text: qsTr("OK")
                                    enabled: heartRateZone1TextField.valid && heartRateZone1TextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.heart_rate_zone1 = heartRateZone1TextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelheartRateZone2Ratio
                                    text: qsTr("Zone 2 %:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: heartRateZone2TextField
                                    maximum: 100
                                    savedText: settings.heart_rate_zone2
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: if (valid) settings.heart_rate_zone2 = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okHeartRateZone2Button
                                    text: qsTr("OK")
                                    enabled: heartRateZone2TextField.valid && heartRateZone2TextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.heart_rate_zone2 = heartRateZone2TextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelheartRateZone3Ratio
                                    text: qsTr("Zone 3 %:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: heartRateZone3TextField
                                    maximum: 100
                                    savedText: settings.heart_rate_zone3
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: if (valid) settings.heart_rate_zone3 = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okHeartRateZone3Button
                                    text: qsTr("OK")
                                    enabled: heartRateZone3TextField.valid && heartRateZone3TextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.heart_rate_zone3 = heartRateZone3TextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelheartRateZone4Ratio
                                    text: qsTr("Zone 4 %:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: heartRateZone4TextField
                                    maximum: 100
                                    savedText: settings.heart_rate_zone4
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: if (valid) settings.heart_rate_zone4 = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okHeartRateZone4Button
                                    text: qsTr("OK")
                                    enabled: heartRateZone4TextField.valid && heartRateZone4TextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.heart_rate_zone4 = heartRateZone4TextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            Label {
                                text: qsTr("Zone 5 will be calculated automatically based on Zone 4 end percentage and max HR.")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                verticalAlignment: Text.AlignVCenter
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }

                            Label {
                                text: qsTr("Choose the percentages for where you want your zones 1-4 to end and click OK.")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                verticalAlignment: Text.AlignVCenter
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }

                            AccordionElement {
                                id: heartRatemaxOverrideAccordion
                                title: qsTr("Heart Rate Max Override")
                                indicatRectColor: Material.color(Material.Grey)
                                textColor: Material.color(Material.Red)
                                color: Material.backgroundColor
                                accordionContent: ColumnLayout {
                                    spacing: 10
                                    IndicatorOnlySwitch {
                                        id: heartRateMaxOverrideDelegate
                                        text: qsTr("Override Heart Rate Max Calc.")
                                        spacing: 0
                                        bottomPadding: 0
                                        topPadding: 0
                                        rightPadding: 0
                                        leftPadding: 0
                                        clip: false
                                        checked: settings.heart_max_override_enable
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                        Layout.fillWidth: true
                                        onClicked: settings.heart_max_override_enable = checked
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelHeartRateMaxOverrideValue
                                            text: qsTr("Max Heart Rate")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: heartRateMaxOverrideValueTextField
                                            minimum: 100
                                            maximum: 250
                                            savedText: settings.heart_max_override_value
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            onAccepted: if (valid) settings.heart_max_override_value = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okHeartRateMaxOverrideValue
                                            text: qsTr("OK")
                                            enabled: heartRateMaxOverrideValueTextField.valid && heartRateMaxOverrideValueTextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.heart_max_override_value = heartRateMaxOverrideValueTextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }

                                    Label {
                                        text: qsTr("QZ uses a standard age-based calculation for maximum heart rate and then sets the heart rate zones based on that max heart rate. If you know your actual max heart rate (the highest your heart rate is known to reach), turn this option on and enter your actual max heart rate. Then click OK.")
                                        font.bold: !window.ui.modern
                                        font.italic: !window.ui.modern
                                        font.pixelSize: window.fontHint
                                        bottomPadding: window.hintGap
                                        textFormat: Text.PlainText
                                        wrapMode: Text.WordWrap
                                        verticalAlignment: Text.AlignVCenter
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                        Layout.fillWidth: true
                                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelHeartRateRestingValue
                                            text: qsTr("Resting Heart Rate")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: heartRateRestingValueTextField
                                            decimals: 0
                                            minimum: 20
                                            maximum: 200
                                            savedText: settings.heart_rate_resting
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            onAccepted: if (valid) settings.heart_rate_resting = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okHeartRateRestingValue
                                            text: qsTr("OK")
                                            enabled: heartRateRestingValueTextField.valid && heartRateRestingValueTextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.heart_rate_resting = heartRateRestingValueTextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }

                                    Label {
                                        text: qsTr("Enter your resting heart rate (the lowest your heart rate reaches when fully rested). This is used for accurate training load calculations. Default is 60 bpm.")
                                        font.bold: !window.ui.modern
                                        font.italic: !window.ui.modern
                                        font.pixelSize: window.fontHint
                                        bottomPadding: window.hintGap
                                        textFormat: Text.PlainText
                                        wrapMode: Text.WordWrap
                                        verticalAlignment: Text.AlignVCenter
                                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                        Layout.fillWidth: true
                                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                                    }
                                }
                            }

                            AccordionElement {
                                id: powerFromHeartRateAccordion
                                title: qsTr("Power from Heart Rate Options")
                                indicatRectColor: Material.color(Material.Grey)
                                textColor: Material.color(Material.Yellow)
                                color: Material.backgroundColor
                                accordionContent: ColumnLayout {
                                    spacing: 0
                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelPowerFromHeartPWR1
                                            text: qsTr("Session 1 Watt:")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: powerFromHeartPWR1TextField
                                            minimum: 1
                                            maximum: 2000
                                            savedText: settings.power_hr_pwr1
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                                            onAccepted: if (valid) settings.power_hr_pwr1 = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okPowerFromHeartPWR1
                                            text: qsTr("OK")
                                            enabled: powerFromHeartPWR1TextField.valid && powerFromHeartPWR1TextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.power_hr_pwr1 = powerFromHeartPWR1TextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelPowerFromHeartHR1
                                            text: qsTr("Session 1 HR:")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: powerFromHeartHR1TextField
                                            minimum: 30
                                            maximum: 250
                                            savedText: settings.power_hr_hr1
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                                            onAccepted: if (valid) settings.power_hr_hr1 = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okPowerFromHeartHR1
                                            text: qsTr("OK")
                                            enabled: powerFromHeartHR1TextField.valid && powerFromHeartHR1TextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.power_hr_hr1 = powerFromHeartHR1TextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelPowerFromHeartPWR2
                                            text: qsTr("Session 2 Watt:")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: powerFromHeartPWR2TextField
                                            minimum: 1
                                            maximum: 2000
                                            savedText: settings.power_hr_pwr2
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                                            onAccepted: if (valid) settings.power_hr_pwr2 = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okPowerFromHeartPWR2
                                            text: qsTr("OK")
                                            enabled: powerFromHeartPWR2TextField.valid && powerFromHeartPWR2TextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.power_hr_pwr2 = powerFromHeartPWR2TextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Label {
                                            id: labelPowerFromHeartHR2
                                            text: qsTr("Session 2 HR:")
                                            wrapMode: window.labelWrap
                                            Layout.fillWidth: true
                                        }
                                        SettingsNumberField {
                                            id: powerFromHeartHR2TextField
                                            minimum: 30
                                            maximum: 250
                                            savedText: settings.power_hr_hr2
                                            horizontalAlignment: Text.AlignRight
                                            Layout.fillHeight: false
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                                            onAccepted: if (valid) settings.power_hr_hr2 = value
                                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                        }
                                        UiButton {
                                            id: okPowerFromHeartHR2
                                            text: qsTr("OK")
                                            enabled: powerFromHeartHR2TextField.valid && powerFromHeartHR2TextField.dirty
                                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                            onClicked: { settings.power_hr_hr2 = powerFromHeartHR2TextField.value; toast.show(qsTr("Setting saved!")); }
                                        }
                                    }
                                }
                            }
                            Label {
                                text: qsTr("Expand the bars to the right to display the options under this setting. These settings are used to calculate power (watts) for bikes that do not have power meters. Instead QZ estimates power from your cadence and heart rate. You can calibrate how QZ calculates your power from heart rate as follows: If you know that at a stable pace you produce 100W of power at a heart rate of 150 BPM and 150W at 170 BPM, you can add these values under Sessions 1 and 2 Watt and HR and QZ will calculate your power based on that trend line.")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                verticalAlignment: Text.AlignVCenter
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }
                        }
                    }               
                }
            }

            AccordionElement {
                id: bikeOptionsAccordion
                title: qsTr("Bike Options")
                iconName: "pedal_bike"
                indicatRectColor: Material.color(Material.Grey)
                textColor: Material.color(Material.Grey)
                color: Material.backgroundColor
                //width: 640
                //anchors.top: acc1.bottom
                //anchors.topMargin: 10
                accordionContent: ColumnLayout {
                    spacing: 0
                    IndicatorOnlySwitch {
                        id: speedPowerBasedDelegate
                        text: qsTr("Speed calculates on Power")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.speed_power_based
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.speed_power_based = checked
                    }
                    Label {
                        text: qsTr("QZ calculates speed based on your pedal cadence (RPMs). Enable this setting if you want your speed to be calculated based on your power output (watts), as Zwift and some other apps do. Default is off.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: gearsRestoreDelegate
                        text: qsTr("Restore Gears on Startup")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.gears_restore_value
                        enabled: !gearsRestoreValueDelegate.checked
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.gears_restore_value = checked
                    }

                    Label {
                        text: qsTr("QZ will remember the last Gears value and it will restore on startup")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    // Add the new specific gear value restore setting
                    IndicatorOnlySwitch {
                        id: gearsRestoreValueDelegate
                        text: qsTr("Restore Specific Gear Value")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.restore_specific_gear
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: {
                            settings.restore_specific_gear = checked
                            if (checked) {
                                settings.gears_restore_value = false
                            }
                        }
                    }

                    RowLayout {
                        spacing: 10
                        enabled: gearsRestoreValueDelegate.checked
                        opacity: enabled ? 1.0 : 0.5

                        Label {
                            text: qsTr("Gear Value:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: specificGearValueField
                            minimum: -9999
                            maximum: 9999
                            signed: true
                            savedText: settings.gears_current_value_f
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            enabled: gearsRestoreValueDelegate.checked
                            onAccepted: if (valid) settings.gears_current_value_f = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            enabled: gearsRestoreValueDelegate.checked && specificGearValueField.valid && specificGearValueField.dirty
                            onClicked: {
                                settings.gears_current_value_f = specificGearValueField.value
                                toast.show(qsTr("Setting saved!"))
                            }
                        }
                    }

                    Label {
                        text: qsTr("Specify a particular gear value to be restored at startup. This will override the 'Restore Gears on Startup' setting.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }
                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelRollingResistance
                            text: qsTr("Rolling Resistance Factor")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: rollingreistanceTextField
                            decimals: 4
                            savedText: settings.rolling_resistance
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.rolling_resistance = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okRollingResistanceButton
                            text: qsTr("OK")
                            enabled: rollingreistanceTextField.valid && rollingreistanceTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.rolling_resistance = rollingreistanceTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }
                    Label {
                        id: labelRollingResistanceInfo
                        text: qsTr("0.005 = Clinchers\n0.004 = Tubulars\n0.012 = MTB")
                        font.italic: true
                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        color: window.ui.modern ? window.ui.textMuted : "steelblue"
                    }
                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelBikeWeight
                            text: qsTr("Bike Weight (%1)").arg((settings.miles_unit && !settings.weight_kg_unit) ? qsTr("lbs") : qsTr("kg"))
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: bikeweightTextField
                            savedText: Number(((settings.miles_unit && !settings.weight_kg_unit)?settings.bike_weight * 2.20462:settings.bike_weight).toFixed(2))
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.bike_weight = ((settings.miles_unit && !settings.weight_kg_unit)?value / 2.20462:value)
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okBikeWeightButton
                            text: qsTr("OK")
                            enabled: bikeweightTextField.valid && bikeweightTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.bike_weight = ((settings.miles_unit && !settings.weight_kg_unit)?bikeweightTextField.value / 2.20462:bikeweightTextField.value); toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Enables QZ to include the weight of your bike when calculating speed. For example, if you are competing against yourself on VZfit, adding bike weight will 'level the playing field' against your virtual self. If you have set QZ to calculate distance in miles, enter the bike weight in pounds (lbs) unless you enable 'Use kg for weight'. Default unit is kilograms (kgs).")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelCRRGain
                            text: qsTr("Rolling Res. Gain")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: crrGainTextField
                            savedText: settings.crrGain
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.crrGain = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okCRRGainButton
                            text: qsTr("OK")
                            enabled: crrGainTextField.valid && crrGainTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.crrGain = crrGainTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }
                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelCWGain
                            text: qsTr("Wind Res. Gain")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: cwGainTextField
                            savedText: settings.cwGain
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.cwGain = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okCWGainButton
                            text: qsTr("OK")
                            enabled: cwGainTextField.valid && cwGainTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.cwGain = cwGainTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }
                    IndicatorOnlySwitch {
                        id: zwiftErgDelegate
                        text: qsTr("Zwift Workout/Erg Mode")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.zwift_erg
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.zwift_erg = checked
                    }

                    Label {
                        text: qsTr("Enable this setting ONLY when using Zwift in ERG (workout) Mode. QZ will communicate the target resistance (or automatically adjust your resistance if your bike has this capability) to match the target watts based on your cadence (RPM). In ERG Mode, the changes in road slope will not affect target resistance, as is the case in Simulation Mode. Default is off.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }                    

                    AccordionElement {
                        id: openBikeControlAccordion
                        title: qsTr("OpenBikeControl")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Grey)
                        color: Material.backgroundColor
                        accordionContent: ColumnLayout {
                            spacing: 0

                            IndicatorOnlySwitch {
                                text: qsTr("Enable OpenBikeControl")
                                leftPadding: 0
                                rightPadding: 0
                                checked: settings.mywhoosh_link_enabled
                                Layout.fillWidth: true
                                onClicked: {
                                    settings.mywhoosh_link_enabled = checked;
                                    if (checked && settings.dircon_yes) {
                                        settings.dircon_yes = false;
                                        toast.show(qsTr("OpenBikeControl enabled: Wahoo direct connect disabled."));
                                    }
                                    window.settings_restart_to_apply = true;
                                }
                            }

                            Label {
                                text: qsTr("Enable TCP server on port 21587 to send control commands using the OpenBikeControl link protocol")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }

                            IndicatorOnlySwitch {
                                text: qsTr("Override Local Gear Changes")
                                leftPadding: 0
                                rightPadding: 0
                                checked: settings.mywhoosh_link_override_gears
                                Layout.fillWidth: true
                                onClicked: { settings.mywhoosh_link_override_gears = checked; window.settings_restart_to_apply = true; }
                            }

                            Label {
                                text: qsTr("When enabled, gear shift commands go only to OpenBikeControl clients. When disabled, they go to both OpenBikeControl clients and the local gear system")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }

                            Label {
                                text: qsTr("Left Controller Buttons")
                                // Modern look: a subheader of the section, Title Small 14 Medium in the accent
                                font.weight: window.ui.modern ? Font.Medium : Font.Bold
                                font.pixelSize: window.ui.modern ? window.ui.fontLabelLarge : window.fontPx(Qt.application.font.pixelSize + 2)
                                color: window.ui.modern ? window.ui.accent : enabled ? Material.foreground : Material.hintTextColor // classic: as Label of the Material style
                                Layout.fillWidth: true
                                Layout.topMargin: 20
                                wrapMode: window.labelWrap
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Up:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_up
                                    onActivated: { settings.mywhoosh_link_left_up = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Down:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_down
                                    onActivated: { settings.mywhoosh_link_left_down = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Left:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_left
                                    onActivated: { settings.mywhoosh_link_left_left = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Right:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_right
                                    onActivated: { settings.mywhoosh_link_left_right = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Shoulder:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_shoulder
                                    onActivated: { settings.mywhoosh_link_left_shoulder = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Left Power:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_left_power
                                    onActivated: { settings.mywhoosh_link_left_power = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            Label {
                                text: qsTr("Right Controller Buttons")
                                // Modern look: a subheader of the section, Title Small 14 Medium in the accent
                                font.weight: window.ui.modern ? Font.Medium : Font.Bold
                                font.pixelSize: window.ui.modern ? window.ui.fontLabelLarge : window.fontPx(Qt.application.font.pixelSize + 2)
                                color: window.ui.modern ? window.ui.accent : enabled ? Material.foreground : Material.hintTextColor // classic: as Label of the Material style
                                Layout.fillWidth: true
                                Layout.topMargin: 20
                                wrapMode: window.labelWrap
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right Y:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_y
                                    onActivated: { settings.mywhoosh_link_right_y = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right A:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_a
                                    onActivated: { settings.mywhoosh_link_right_a = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right B:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_b
                                    onActivated: { settings.mywhoosh_link_right_b = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right Z:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_z
                                    onActivated: { settings.mywhoosh_link_right_z = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right Shoulder:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_shoulder
                                    onActivated: { settings.mywhoosh_link_right_shoulder = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            UiSettingsRow {
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Right Power:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    model: [qsTr("Disabled"), qsTr("Gear Up"), qsTr("Gear Down"), qsTr("Steer Left"), qsTr("Steer Right"), qsTr("U-Turn"), qsTr("Camera Angle"), qsTr("Emote"), qsTr("Tuck"), qsTr("Nav Up"), qsTr("Nav Down"), qsTr("Nav Left"), qsTr("Nav Right"), qsTr("Select/Confirm"), qsTr("Back/Cancel"), qsTr("Menu"), qsTr("Home")]
                                    currentIndex: settings.mywhoosh_link_right_power
                                    onActivated: { settings.mywhoosh_link_right_power = currentIndex; window.settings_restart_to_apply = true; }
                                }
                            }

                            Label {
                                text: qsTr("Note: Left and Right paddles are fixed to Steer Left/Right and cannot be configured")
                                font.bold: true
                                font.italic: true
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                                Layout.topMargin: 10
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Orange)
                            }
                        }
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelBikeResistanceOffset
                            text: qsTr("Zwift Resistance Offset:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: bikeResistanceOffsetTextField
                            minimum: -100
                            maximum: 100
                            signed: true
                            decimals: 0
                            savedText: settings.bike_resistance_offset
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            onAccepted: if (valid) settings.bike_resistance_offset = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okBikeResistanceOffsetButton
                            text: qsTr("OK")
                            enabled: bikeResistanceOffsetTextField.valid && bikeResistanceOffsetTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.bike_resistance_offset = bikeResistanceOffsetTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("This setting sets your ‚Äúflat road‚Äù in Zwift. All communicated resistance changes will be based on this setting. The value entered is personal preference and will be dependent on your level of fitness. The suggested value for Echelon bikes is between 18 and 20. Default is 4.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelBikePowerOffset
                            text: qsTr("Zwift Power Offset (W):")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: bikePowerOffsetTextField
                            signed: true
                            decimals: 0
                            savedText: settings.bike_power_offset
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            onAccepted: settings.bike_power_offset = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okBikePowerOffsetButton
                            text: qsTr("OK")
                            enabled: bikePowerOffsetTextField.valid && bikePowerOffsetTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.bike_power_offset = bikePowerOffsetTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Add an offset in watts to the requested power from apps like Zwift. Positive values increase power, negative values decrease it. Default is 0.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelBikeResistanceGain
                            text: qsTr("Zwift Resistance Gain:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: bikeResistanceGainTextField
                            savedText: settings.bike_resistance_gain_f
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.bike_resistance_gain_f = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okBikeResistanceGainButton
                            text: qsTr("OK")
                            enabled: bikeResistanceGainTextField.valid && bikeResistanceGainTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.bike_resistance_gain_f = bikeResistanceGainTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("(for bikes and treadmills when using ‚Äútreadmill as a bike‚Äù setting). This setting scales the resistance from your bike or the speed from your treadmill before sending it to Zwift. Default is 1.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    IndicatorOnlySwitch {
                        id: externalErgBiasCompensationDelegate
                        text: qsTr("External Power Meter ERG Bias Compensation")
                        spacing: 0
                        bottomPadding: 0
                        topPadding: 0
                        rightPadding: 0
                        leftPadding: 0
                        clip: false
                        checked: settings.external_erg_bias_compensation
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        onClicked: settings.external_erg_bias_compensation = checked
                    }

                    Label {
                        text: qsTr("For bikes with native ERG and an external power meter, compensate the difference between trainer and power meter readings. The Up and Down Watt Filters limit the correction in each direction. Default is off (legacy compensation).")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelZwiftErgFilter
                            text: qsTr("Zwift ERG Watt Up Filter:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: zwiftErgFilterTextField
                            savedText: settings.zwift_erg_filter
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.zwift_erg_filter = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okzwiftErgFilterButton
                            text: qsTr("OK")
                            enabled: zwiftErgFilterTextField.valid && zwiftErgFilterTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.zwift_erg_filter = zwiftErgFilterTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("In ERG Mode or during a Power Zone workout on Peloton, the app sends a ‚Äútarget output‚Äù request. If the output requested doesn‚Äôt match your current output (calculated using cadence and resistance level), your target resistance will change to help you get closer to the target output. If the filter is set to higher values, you will get less adjustment of the target resistance and you will have to increase your cadence to match the target output. The Up and Down Watt Filter settings are the upper and lower margin before the adjustment of resistance is communicated. Example: if the up and down filters are set to 10 and the target output is 100 watts, a change of your resistance will only be communicated if your bike produces less than 90 watts or more than 110 watts. Default is 10.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelZwiftErgDownFilter
                            text: qsTr("Zwift ERG Watt Down Filter:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: zwiftErgDownFilterTextField
                            savedText: settings.zwift_erg_filter_down
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.zwift_erg_filter_down = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okzwiftErgDownFilterButton
                            text: qsTr("OK")
                            enabled: zwiftErgDownFilterTextField.valid && zwiftErgDownFilterTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.zwift_erg_filter_down = zwiftErgDownFilterTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("See above. Default is 10.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelZwiftErgResistanceDown
                            text: qsTr("Min. Resistance:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: zwiftErgResistanceDownTextField
                            savedText: settings.zwift_erg_resistance_down
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.zwift_erg_resistance_down = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okzwiftErgResistanceDownButton
                            text: qsTr("OK")
                            enabled: zwiftErgResistanceDownTextField.valid && zwiftErgResistanceDownTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.zwift_erg_resistance_down = zwiftErgResistanceDownTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Use this setting to set a minimum target resistance. For example, if you do not want to ride at a resistance below 25, enter a value of 25 and QZ will not set a target resistance below 25. Default is 0.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelZwiftErgResistanceUp
                            text: qsTr("Max. Resistance:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: zwiftErgResistanceUpTextField
                            savedText: settings.zwift_erg_resistance_up
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.zwift_erg_resistance_up = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okzwiftErgResistanceUpButton
                            text: qsTr("OK")
                            enabled: zwiftErgResistanceUpTextField.valid && zwiftErgResistanceUpTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.zwift_erg_resistance_up = zwiftErgResistanceUpTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Similar to the above, but sets a maximum target resistance. Default is 999.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            id: labelBikeResistanceStart
                            text: qsTr("Resistance at Startup:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: bikeResistanceStartTextField
                            decimals: 0
                            savedText: settings.bike_resistance_start
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.bike_resistance_start = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            id: okBikeResistanceStartButton
                            text: qsTr("OK")
                            enabled: bikeResistanceStartTextField.valid && bikeResistanceStartTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.bike_resistance_start = bikeResistanceStartTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("(only for bikes with electronically-controlled resistance): Enter the resistance level you want QZ to set at startup. Default is 1.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            text: qsTr("Gears Gain:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: gearsGainTextField
                            savedText: settings.gears_gain
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.gears_gain = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            enabled: gearsGainTextField.valid && gearsGainTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.gears_gain = gearsGainTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Applies a multiplier to the gears. Default is 1.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    NewPageElement {
                        title: qsTr("Custom Gear Table")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: "customgears.qml"
                        pageSettings: settings
                    }

                    NewPageElement {
                        title: qsTr("Custom Inclination to Resistance Table")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: "custominclinationresistance.qml"
                        pageSettings: settings
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            text: qsTr("Gears Offset:")
                            wrapMode: window.labelWrap
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: gearsOffsetTextField
                            signed: true
                            savedText: settings.gears_offset
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            //inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onAccepted: settings.gears_offset = value
                            onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            enabled: gearsOffsetTextField.valid && gearsOffsetTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.gears_offset = gearsOffsetTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Applies an offset to the gears. Default is 0.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            text: qsTr("Gears Max:")
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: gearsMaxTextField
                            Accessible.name: qsTr("Gears Max:") + " " + text
                            minimum: 0
                            savedText: settings.gears_max
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onAccepted: if (valid) settings.gears_max = value
                            onActiveFocusChanged: if (this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            enabled: gearsMaxTextField.valid && gearsMaxTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.gears_max = gearsMaxTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Maximum gear value allowed. Default is 999.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    RowLayout {
                        spacing: 10
                        Label {
                            text: qsTr("Gears Min:")
                            Layout.fillWidth: true
                        }
                        SettingsNumberField {
                            id: gearsMinTextField
                            Accessible.name: qsTr("Gears Min:") + " " + text
                            signed: true
                            maximum: settings.gears_max
                            savedText: settings.gears_min
                            horizontalAlignment: Text.AlignRight
                            Layout.fillHeight: false
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onAccepted: if (valid) settings.gears_min = value
                            onActiveFocusChanged: if (this.focus) this.cursorPosition = this.text.length
                        }
                        UiButton {
                            text: qsTr("OK")
                            enabled: gearsMinTextField.valid && gearsMinTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.gears_min = gearsMinTextField.value; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("Minimum gear value allowed. Default is -999.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    AccordionElement {
                        id: automaticVirtualShiftingAccordion
                        title: qsTr("Automatic Virtual Shifting")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Red)
                        color: Material.backgroundColor
                        accordionContent: ColumnLayout {
                            spacing: 0

                            IndicatorOnlySwitch {
                                id: automaticVirtualShiftingEnabledDelegate
                                text: qsTr("Enable Automatic Virtual Shifting")
                                spacing: 0
                                bottomPadding: 0
                                topPadding: 0
                                rightPadding: 0
                                leftPadding: 0
                                clip: false
                                checked: settings.automatic_virtual_shifting_enabled
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                onClicked: settings.automatic_virtual_shifting_enabled = checked
                            }

                            Label {
                                text: qsTr("Enable automatic gear shifting based on cadence thresholds. When enabled, QZ will automatically shift gears up or down based on your pedaling cadence.")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                verticalAlignment: Text.AlignVCenter
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                            }

                            UiSettingsRow {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    text: qsTr("Profile:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    id: automaticVirtualShiftingProfileComboBox
                                    model: [qsTr("Cruise"), qsTr("Climb"), qsTr("Sprint")]
                                    currentIndex: settings.automatic_virtual_shifting_profile
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onActivated: {
                                        settings.automatic_virtual_shifting_profile = currentIndex
                                    }
                                }
                            }

                            Label {
                                text: qsTr("Cruise Profile Settings")
                                // Modern look: a subheader of the section, Title Small 14 Medium in the accent
                                font.weight: window.ui.modern ? Font.Medium : Font.Bold
                                font.pixelSize: window.ui.modern ? window.ui.fontLabelLarge : window.fontPx(Qt.application.font.pixelSize + 1)
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.accent : Material.color(Material.Grey)
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                wrapMode: window.labelWrap
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Cruise - Gear Up Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingGearUpCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_gear_up_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_gear_up_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingGearUpCadenceTextField.valid && automaticVirtualShiftingGearUpCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_gear_up_cadence = automaticVirtualShiftingGearUpCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Cruise - Gear Up Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingGearUpTimeTextField
                                    savedText: settings.automatic_virtual_shifting_gear_up_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_gear_up_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingGearUpTimeTextField.valid && automaticVirtualShiftingGearUpTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_gear_up_time = automaticVirtualShiftingGearUpTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Cruise - Gear Down Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingGearDownCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_gear_down_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_gear_down_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingGearDownCadenceTextField.valid && automaticVirtualShiftingGearDownCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_gear_down_cadence = automaticVirtualShiftingGearDownCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Cruise - Gear Down Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingGearDownTimeTextField
                                    savedText: settings.automatic_virtual_shifting_gear_down_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_gear_down_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingGearDownTimeTextField.valid && automaticVirtualShiftingGearDownTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_gear_down_time = automaticVirtualShiftingGearDownTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            Label {
                                text: qsTr("Climb Profile Settings")
                                // Modern look: a subheader of the section, Title Small 14 Medium in the accent
                                font.weight: window.ui.modern ? Font.Medium : Font.Bold
                                font.pixelSize: window.ui.modern ? window.ui.fontLabelLarge : window.fontPx(Qt.application.font.pixelSize + 1)
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.accent : Material.color(Material.Grey)
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                wrapMode: window.labelWrap
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Climb - Gear Up Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingClimbGearUpCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_climb_gear_up_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_climb_gear_up_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingClimbGearUpCadenceTextField.valid && automaticVirtualShiftingClimbGearUpCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_climb_gear_up_cadence = automaticVirtualShiftingClimbGearUpCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Climb - Gear Up Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingClimbGearUpTimeTextField
                                    savedText: settings.automatic_virtual_shifting_climb_gear_up_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_climb_gear_up_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingClimbGearUpTimeTextField.valid && automaticVirtualShiftingClimbGearUpTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_climb_gear_up_time = automaticVirtualShiftingClimbGearUpTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Climb - Gear Down Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingClimbGearDownCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_climb_gear_down_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_climb_gear_down_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingClimbGearDownCadenceTextField.valid && automaticVirtualShiftingClimbGearDownCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_climb_gear_down_cadence = automaticVirtualShiftingClimbGearDownCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Climb - Gear Down Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingClimbGearDownTimeTextField
                                    savedText: settings.automatic_virtual_shifting_climb_gear_down_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_climb_gear_down_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingClimbGearDownTimeTextField.valid && automaticVirtualShiftingClimbGearDownTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_climb_gear_down_time = automaticVirtualShiftingClimbGearDownTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            Label {
                                text: qsTr("Sprint Profile Settings")
                                // Modern look: a subheader of the section, Title Small 14 Medium in the accent
                                font.weight: window.ui.modern ? Font.Medium : Font.Bold
                                font.pixelSize: window.ui.modern ? window.ui.fontLabelLarge : window.fontPx(Qt.application.font.pixelSize + 1)
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.accent : Material.color(Material.Grey)
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                wrapMode: window.labelWrap
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Sprint - Gear Up Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingSprintGearUpCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_sprint_gear_up_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_sprint_gear_up_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingSprintGearUpCadenceTextField.valid && automaticVirtualShiftingSprintGearUpCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_sprint_gear_up_cadence = automaticVirtualShiftingSprintGearUpCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Sprint - Gear Up Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingSprintGearUpTimeTextField
                                    savedText: settings.automatic_virtual_shifting_sprint_gear_up_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_sprint_gear_up_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingSprintGearUpTimeTextField.valid && automaticVirtualShiftingSprintGearUpTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_sprint_gear_up_time = automaticVirtualShiftingSprintGearUpTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Sprint - Gear Down Cadence (RPM):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingSprintGearDownCadenceTextField
                                    minimum: 0
                                    maximum: 250
                                    decimals: 0
                                    savedText: settings.automatic_virtual_shifting_sprint_gear_down_cadence
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    onAccepted: if (valid) settings.automatic_virtual_shifting_sprint_gear_down_cadence = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingSprintGearDownCadenceTextField.valid && automaticVirtualShiftingSprintGearDownCadenceTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_sprint_gear_down_cadence = automaticVirtualShiftingSprintGearDownCadenceTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }

                            RowLayout {
                                spacing: 10
                                visible: automaticVirtualShiftingEnabledDelegate.checked
                                Label {
                                    text: qsTr("Sprint - Gear Down Time (seconds):")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: automaticVirtualShiftingSprintGearDownTimeTextField
                                    savedText: settings.automatic_virtual_shifting_sprint_gear_down_time
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.automatic_virtual_shifting_sprint_gear_down_time = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    text: qsTr("OK")
                                    enabled: automaticVirtualShiftingSprintGearDownTimeTextField.valid && automaticVirtualShiftingSprintGearDownTimeTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.automatic_virtual_shifting_sprint_gear_down_time = automaticVirtualShiftingSprintGearDownTimeTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }
                        }
                    }

                    Label {
                        text: qsTr("FTMS Bike:")
                        // Modern look: apart from the description above it, the name of a picker below
                        topPadding: window.ui.modern ? 16 : 0
                        Layout.fillWidth: true
                        wrapMode: window.labelWrap
                    }
                    RowLayout {
                        spacing: 10
                        DeviceComboBox {
                            id: ftmsBikeTextField
                            labels: ({ "Disabled": qsTr("Disabled") })
                            savedText: settings.ftms_bike
                            Layout.fillHeight: false
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onActivated: {
                                console.log("combomodel activated" + ftmsBikeTextField.currentIndex)
                             }

                        }
                        UiButton {
                            applyOnSelect: false
                            text: qsTr("OK")
                            enabled: ftmsBikeTextField.dirty
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: { settings.ftms_bike = stripRssi(ftmsBikeTextField.value); ftmsBikeTextField.showSaved(); window.settings_restart_to_apply = true; toast.show(qsTr("Setting saved!")); }
                        }
                    }

                    Label {
                        text: qsTr("If you have a generic FTMS bike and the tiles don't appear on the main QZ screen, select here the Bluetooth name of your bike.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }

                    Label {
                        text: qsTr("Expand the bars to the right to display the options under this setting. Select your specific model (if it is listed) and leave all other settings on default. If you encounter problems or have a question about the QZ settings for your equipment, open a support ticket on GitHub or ask the QZ community on the QZ Facebook Group.")
                        font.bold: !window.ui.modern
                        font.italic: !window.ui.modern
                        font.pixelSize: window.fontHint
                        bottomPadding: window.hintGap
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                        Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                        Layout.fillWidth: true
                        color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                    }                    

                    NewPageElement {
                        title: qsTr("Wahoo Options")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: "gears.qml"
                        pageSettings: settings
                    }

                    AccordionElement {
                        id: schwinnBikeAccordion
                        title: qsTr("Schwinn Bike Options")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: ColumnLayout {
                            spacing: 0
                            IndicatorOnlySwitch {
                                id: schwinnBikeResistanceDelegate
                                text: qsTr("Calc. Resistance")
                                spacing: 0
                                bottomPadding: 0
                                topPadding: 0
                                rightPadding: 0
                                leftPadding: 0
                                clip: false
                                checked: settings.schwinn_bike_resistance
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                onClicked: settings.schwinn_bike_resistance = checked
                            }
                            IndicatorOnlySwitch {
                                id: schwinnBikeResistanceV2Delegate
                                text: qsTr("Res. Alternative Calc. v2")
                                spacing: 0
                                bottomPadding: 0
                                topPadding: 0
                                rightPadding: 0
                                leftPadding: 0
                                clip: false
                                checked: settings.schwinn_bike_resistance_v2
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                onClicked: settings.schwinn_bike_resistance_v2 = checked
                            }
                            IndicatorOnlySwitch {
                                text: qsTr("Res. Alternative Calc. v3")
                                spacing: 0
                                bottomPadding: 0
                                topPadding: 0
                                rightPadding: 0
                                leftPadding: 0
                                clip: false
                                checked: settings.schwinn_bike_resistance_v3
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                onClicked: settings.schwinn_bike_resistance_v3 = checked
                            }
                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelSchwinnResistancSmoothing
                                    text: qsTr("Resistance Smoothing:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: scwhinnResistanceSmoothTextField
                                    decimals: 0
                                    savedText: settings.schwinn_resistance_smooth
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    //inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.schwinn_resistance_smooth = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okschwinnResistanceSmoothButton
                                    text: qsTr("OK")
                                    enabled: scwhinnResistanceSmoothTextField.valid && scwhinnResistanceSmoothTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.schwinn_resistance_smooth = scwhinnResistanceSmoothTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }
                            Label {
                                text: qsTr("Since this bike doesn't send resistance over Bluetooth, QZ is calculating it using cadence and wattage. The result could be a little 'jumpy' and so, with this setting, you can filter the resistance tile value. The unit is a pure resistance level, so putting 5 means that you will see a resistance changes only when the resistance is changing by 5 levels.")
                                font.bold: !window.ui.modern
                                font.italic: !window.ui.modern
                                font.pixelSize: window.fontHint
                                bottomPadding: window.hintGap
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                verticalAlignment: Text.AlignVCenter
                                Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                Layout.fillWidth: true
                                color: window.ui.modern ? window.ui.textMuted : Material.color(Material.Lime)
                            }
                        }
                    }
                    AccordionElement {
                        id: horizonBikeAccordion
                        title: qsTr("Horizon Bike Options")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        accordionContent: RowLayout {
                            spacing: 10
                            Label {
                                id: labelHorizonGr7CadenceMultiplier
                                text: qsTr("GR7 Cadence Multiplier:")
                                wrapMode: window.labelWrap
                                Layout.fillWidth: true
                            }
                            SettingsNumberField {
                                id: horizonGr7CadenceMultiplierTextField
                                savedText: settings.horizon_gr7_cadence_multiplier
                                horizontalAlignment: Text.AlignRight
                                Layout.fillHeight: false
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                //inputMethodHints: Qt.ImhFormattedNumbersOnly
                                onAccepted: settings.horizon_gr7_cadence_multiplier = value
                                onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                            }
                            UiButton {
                                id: okhorizonGr7CadenceMultiplierButton
                                text: qsTr("OK")
                                enabled: horizonGr7CadenceMultiplierTextField.valid && horizonGr7CadenceMultiplierTextField.dirty
                                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                onClicked: { settings.horizon_gr7_cadence_multiplier = horizonGr7CadenceMultiplierTextField.value; toast.show(qsTr("Setting saved!")); }
                            }
                        }
                    }

                    AccordionElement {
                        id: echelonBikeOptionsAccordion
                        title: qsTr("Echelon Bike Options")
                        indicatRectColor: Material.color(Material.Grey)
                        textColor: Material.color(Material.Yellow)
                        color: Material.backgroundColor
                        //width: 640
                        //anchors.top: acc1.bottom
                        //anchors.topMargin: 10
                        accordionContent: ColumnLayout {
                            spacing: 0
                            UiSettingsRow {
                                spacing: 10
                                Label {
                                    Layout.columnSpan: parent.stackedRow ? parent.columns : 1
                                    id: labelEchelonWattTable
                                    text: qsTr("Watt Profile:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                UiComboBox {
                                    id: echelonWattTableTextField
                                    model: [ "Echelon", "mgarcea" ]
                                    savedText: settings.echelon_watttable
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onActivated: {
                                        console.log("combomodel activated" + echelonWattTableTextField.currentIndex)
                                        displayText = echelonWattTableTextField.currentValue
                                    }

                                }
                                UiButton {
                                    id: okEchelonWattTable
                                    text: qsTr("OK")
                                    enabled: echelonWattTableTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.echelon_watttable = echelonWattTableTextField.displayText; toast.show(qsTr("Setting saved!")); }
                                }
                            }
                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelEchelonResistanceGain
                                    text: qsTr("Resistance Gain:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    id: echelonResistanceGainTextField
                                    savedText: settings.echelon_resistance_gain
                                    horizontalAlignment: Text.AlignRight
                                    Layout.fillHeight: false
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    //inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    onAccepted: settings.echelon_resistance_gain = value
                                    onActiveFocusChanged: if(this.focus) this.cursorPosition = this.text.length
                                }
                                UiButton {
                                    id: okechelonResistanceGainButton
                                    text: qsTr("OK")
                                    enabled: echelonResistanceGainTextField.valid && echelonResistanceGainTextField.dirty
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: { settings.echelon_resistance_gain = echelonResistanceGainTextField.value; toast.show(qsTr("Setting saved!")); }
                                }
                            }
                            RowLayout {
                                spacing: 10
                                Label {
                                    id: labelEchelonResistanceOffset
                                    text: qsTr("Resistance Offset:")
                                    wrapMode: window.labelWrap
                                    Layout.fillWidth: true
                                }
                                SettingsNumberField {
                                    iÎ›<ÛÜÚµÎ(ö+my◊5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ∂÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ∂÷Ç“f«VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„∂÷ÖFñ÷UFWáDfñV∆BÁf∆ñBbbFˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„∂÷ÖFñ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ∂÷Ç“Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„∂÷ÖFñ÷UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì∑–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%&V÷b∂“ˆÇ'WGFˆ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„d∂÷ÖFñ÷UFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛf∂÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛf∂÷Ç“f«VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„d∂÷ÖFñ÷UFWáDfñV∆BÁf∆ñBbbFˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„d∂÷ÖFñ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛf∂÷Ç“Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„d∂÷ÖFñ÷UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì∑–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%&V÷#"∂“ˆÇ'WGFˆ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„#$∂÷ÖFñ÷UFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ#&∂÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ#&∂÷Ç“f«VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„#$∂÷ÖFñ÷UFWáDfñV∆BÁf∆ñBbbFˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„#$∂÷ÖFñ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFˆ◊ñ˜5˜G&VF÷ñ∆≈ˆ'WGFˆÂÛ#&∂÷Ç“Fˆ◊ñ˜5G&VF÷ñ∆ƒ'WGFˆ„#$∂÷ÖFñ÷UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì∑–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%ˆˆ¬Fñ÷RÜ◊2ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢ˆ∆ƒFWfñ6UFñ÷UFWáDfñV∆@¢÷ñÊñ◊V”¢¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí≤6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷R“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ˆ∆ƒFWfñ6UFñ÷UFWáDfñV∆BÁf∆ñBbbˆ∆ƒFWfñ6UFñ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷R“ˆ∆ƒFWfñ6UFñ÷UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∑–¢–¢–¢∆&V¬∞¢FWáC¢5G"Ç$FVfV«C¢#‚6ÜÊvRFÜó2ˆÊ«íñbñ˜RÜfR&ÊFˆ“ó77VW2vóFÇ7VVB˜"ñÊ6∆ñÊFñˆ‚áG'íFÚWB3í"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñCß6ˆ∆UG&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%6ˆ∆RG&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆TñÊ6∆ñÊFñˆ‰FV∆VvFP¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚ÜWáW&ñ÷VÁF¬í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆ‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$f7BñÊ6∆ñÊFñˆ‚ÜWáW&ñ÷VÁF¬í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆÂˆf7@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆÂˆf7B“6ÜV6∂V@¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆T÷ñ∆W4FV∆VvFP¢FWáC¢5G"Ç$÷ñ∆W2VÊóBg&ˆ“FÜRFWfñ6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆ÷ñ∆W0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆ÷ñ∆W2“6ÜV6∂V@¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆Tcc4FV∆VvFP¢FWáC¢%6ˆ∆Rcc2 ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆcc0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆcc2“6ÜV6∂V@¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆TccTFV∆VvFP¢FWáC¢%6ˆ∆RccR ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆccP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈ˆccR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆UECÑFV∆VvFP¢FWáC¢%6ˆ∆RECÇ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈˜GCÄ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6ˆ∆U˜G&VF÷ñ∆≈˜GCÇ“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢FV6ÜÊˆwñ’G&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%FV6ÜÊˆwñ“˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢◊ó'V‰FV∆VvFP¢FWáC¢5G"Ç$◊ï'V‚WáW&ñ÷VÁF¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFV6ÜÊˆwñ’ˆ◊ó'VÂ˜G&VF÷ñ∆≈ˆWáW&ñ÷VÁF¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFV6ÜÊˆwñ’ˆ◊ó'VÂ˜G&VF÷ñ∆≈ˆWáW&ñ÷VÁF¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢fóG6Ü˜t66˜&Fñˆ‡¢FóF∆S¢5G"Ç$fóG6Ü˜rG&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fóG6Ü˜tÁó'V‰FV∆VvFP¢FWáC¢$Áï'V‚ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóG6Ü˜uˆÁó'V‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóG6Ü˜uˆÁó'V‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$F∆WFñ6∆ñváG7VVB ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊF∆WFñ6ˆ∆ñváG7VVE˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊF∆WFñ6ˆ∆ñváG7VVE˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fóG6Ü˜uG'VWFñ÷W$FV∆VvFP¢FWáC¢5G"Ç%G'VRFñ÷W""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G'VWFñ÷W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G'VWFñ÷W"“6ÜV6∂V@¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fóG6Ü˜t÷ñ∆W4FV∆VvFP¢FWáC¢5G"Ç$÷ñ∆W2VÊóBg&ˆ“FÜRFWfñ6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G&VF÷ñ∆≈ˆ÷ñ∆W0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G&VF÷ñ∆≈ˆ÷ñ∆W2“6ÜV6∂V@¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V∆fóG6Ü˜uG&VF÷ñ∆≈W6W$ñ@¢FWáC¢5G"Ç%W6W"îC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fóG6Ü˜uG&VF÷ñ∆≈W6W$ñEFWáDfñV∆@¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóG6Ü˜u˜W6W%ˆñ@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÊfóG6Ü˜u˜W6W%ˆñB“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂fóG6Ü˜uG&VF÷ñ∆≈W6W$ñD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fóG6Ü˜uG&VF÷ñ∆≈W6W$ñEFWáDfñV∆BÁf∆ñBbbfóG6Ü˜uG&VF÷ñ∆≈W6W$ñEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóG6Ü˜u˜W6W%ˆñB“fóG6Ü˜uG&VF÷ñ∆≈W6W$ñEFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢W6∆ñÊ∂W%G&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$U4∆ñÊ∂W"G&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢W6∆ñÊ∂W%G&VF÷ñ∆ƒ6FVÁ¶FV∆VvFP¢FWáC¢5G"Ç$6FVÁ¶G&VF÷ñ∆¬Ñ&ˆGóFˆÊRí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊW6∆ñÊ∂W%ˆ6FVÁ¶¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊW6∆ñÊ∂W%ˆ6FVÁ¶“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢W6∆ñÊ∂W%G&VF÷ñ∆≈óˆÙFV∆VvFP¢FWáC¢5G"Ç%ïÙÚ÷ñÊí6ÜÊvR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊW6∆ñÊ∂W%˜óˆ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊW6∆ñÊ∂W%˜óˆÚ“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$6˜7Fvífˆ∆FñÊr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊW6∆ñÊ∂W%ˆ6˜7Fvê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊW6∆ñÊ∂W%ˆ6˜7Fví“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢“ ¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$Ü˜&ó¶ˆ‚G&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆÂ&vˆÂÖG&VF÷ñ∆ƒ6FVÁ¶FV∆VvFP¢FWáC¢%&vˆ‚Ç ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜&vˆÂ˜Ä¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜&vˆÂ˜Ç“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆ‰eD’5G&VF÷ñ∆ƒ6FVÁ¶FV∆VvFP¢FWáC¢5G"Ç$f˜&6RW6ñÊreD’2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆf˜&6UˆgF◊0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆf˜&6UˆgF◊2“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆ„sÖG&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$Ü˜&ó¶ˆ‚r„Ç7F'Bó77VR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ÛuÛÄ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ÛuÛÇ“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆ‰ˆ÷Vv•G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢$ˆ÷Vv¢ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆˆ÷Vv˜†¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆˆ÷Vv˜¢“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆ƒFó6&∆UW6TFV∆VvFP¢FWáC¢5G"Ç$Fó6&∆RW6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆFó6&∆U˜W6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆFó6&∆U˜W6R“6ÜV6∂V@¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈7W7VÊE7FG5W6TFV∆VvFP¢FWáC¢5G"Ç%7WVÊG27FG2vÜñ∆RW6VB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜7W7VÊE˜7FG5˜W6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜7W7VÊE˜7FG5˜W6R“6ÜV6∂V@¢–†¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V∆Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S¢FWáC¢5G"Ç%W6W"¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#“Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V∆Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S ¢FWáC¢5G"Ç%W6W"#¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S%FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W# ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#"“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S$'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#"“Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S%FWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V∆Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S0¢FWáC¢5G"Ç%W6W"3¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S5FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#0¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#2“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S4'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S5FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#2“Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S5FWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V∆Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆S@¢FWáC¢5G"Ç%W6W"C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SEFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#B“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#B“Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SEFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V∆Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SP¢FWáC¢5G"Ç%W6W"S¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SUFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#R“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆ST'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SUFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈˜&ˆfñ∆U˜W6W#R“Ü˜&ó¶ˆÂG&VF÷ñ∆≈&ˆfñ∆SUFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç$&ˆGóFˆÊRG&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$f˜&6RW6ñÊreD’2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆf˜&6UˆgF◊0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜&ó¶ˆÂ˜G&VF÷ñ∆≈ˆf˜&6UˆgF◊2“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢&˜vf∆WÖG&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$&˜vf∆WÇG&VF÷ñ∆¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&˜vf∆WÖCî÷ñ∆W4FV∆VvFP¢FWáC¢5G"Ç%Cí÷íˆÇ7VVB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G&VF÷ñ∆≈ˆ÷ñ∆W0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜G&VF÷ñ∆≈ˆ÷ñ∆W2“6ÜV6∂V@¢–¢–¢“ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢÷ˆ˜fñıG&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$÷ˆ˜fñÚ˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢÷ˆ˜fñÙ«ñÁÑ∂ˆÊV7C#G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$«ñÁÇ∂ˆÊV7B"„"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê÷ˆ˜fñıˆ«ñÁÖˆ∂ˆÊV7EÛ%Û ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê÷ˆ˜fñıˆ«ñÁÖˆ∂ˆÊV7EÛ%Û“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆RFÜR7FÊF&BeD’2&WVW7B6ˆÁG&ˆ¬6ˆ÷÷ÊBf˜"÷ˆ˜fñÚ«ñÁÇ∂ˆÊV7B"„G&VF÷ñ∆«2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–¢–¢“ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢Fˆ˜'ÖG&VF÷ñ∆ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%Fˆ˜'Çˆî6ˆÁ6ˆ∆R˜FñˆÁ2"ê¢ñ6ˆ‰Ê÷S¢&fóFÊW75ˆ6VÁFW" ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ö&˜WFT∂WîFV∆VvFP¢FWáC¢5G"Ç%E%Ç$ıUDR¥Uí6ˆ◊Fñ&ñ∆óGí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁG'Ö˜&˜WFUˆ∂Wê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁG'Ö˜&˜WFUˆ∂Wí“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢G'á6WfÙFV∆VvFP¢FWáC¢%E%ÇcW2UdÚ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'ÖÛcW5ˆWf¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'ÖÛcW5ˆWfÚ“6ÜV6∂VC≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&Ö7FFV∆VvFP¢FWáC¢5G"Ç$$Ç5D6ˆ◊Fñ&ñ∆óGí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&Ö˜7FÛ ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&Ö˜7FÛ"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$$Ç5DvGFvR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&Ö˜7FÛ%˜vG@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&Ö˜7FÛ%˜vGB“6ÜV6∂VC≤–¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%Fˆ˜'Ç5%ÇS ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'Öˆ&ñ∂U˜7'ÖÛS ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'Öˆ&ñ∂U˜7'ÖÛS“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–††¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%Fˆ˜'Ç5%Ç3S ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'Ö˜7'ÖÛ3S ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'Ö˜7'ÖÛ3S“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$VÊW&fóB5ÇìSÚFˆ˜'Ç5%ÇS ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊVÊW&fóEı5ÖÛìS ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊVÊW&fóEı5ÖÛìS“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$Ñı’7˜'BÖ2”ìÇ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜ˜˜7˜'Eˆá5ÛìÖˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜ˜˜7˜'Eˆá5ÛìÖˆ&ñ∂R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%FW'Vî3ì&ñ∂R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFW'Vˆñ3ì ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFW'Vˆñ3ì“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ßGÑfóFÊW757&ñÁEG&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$•EÇfóFÊW727&ñÁBG&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊßGÖˆfóFÊW75˜7&ñÁE˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊßGÖˆfóFÊW75˜7&ñÁE˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢f∆˜tfóFÊW75'VÊÊW$GF”#îFV∆VvFP¢FWáC¢5G"Ç$f∆˜rfóFÊW72'VÊÊW"ED”#í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êf∆˜uˆfóFÊW75˜'VÊÊW%ˆGF”#ê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êf∆˜uˆfóFÊW75˜'VÊÊW%ˆGF”#í“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&VV&ˆ¥e#3G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç%&VV&ˆ≤e#3G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&VV&ˆµˆg#3˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&VV&ˆµˆg#3˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢F∂‰VÊGW'VÂG&VF÷ñ∆ƒFV∆VvFP¢FWáC¢$D¥‚VÊGW&‚G&VF÷ñ∆¬ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊF∂ÂˆVÊGW'VÂ˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊF∂ÂˆVÊGW'VÂ˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'ÖG&VF÷ñ∆√3FV∆VvFP¢FWáC¢5G"Ç%Fˆ˜'Ç2„6ˆ◊Fñ&ñ∆óGí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'ÖÛ5Û ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'ÖÛ5Û“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ñ&ñ∂TFV∆VvFP¢FWáC¢%Fˆ˜'Çˆî6ˆÁ6ˆ∆R&ñ∂R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'Öˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'Öˆ&ñ∂R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'ÑeD’5G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç%Fˆ˜'ÇeD’2G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'ÖˆgF◊5˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'ÖˆgF◊5˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ñ6ˆÊ6WDeD’5G&VF÷ñ∆ƒñÊ6∆ñÊFñˆÂF&∆TFV∆VvFP¢FWáC¢5G"Ç$î6ˆÊ6WBeD’2G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ6ˆÊ6WEˆgF◊5˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆÂ˜F&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ6ˆÊ6WEˆgF◊5˜G&VF÷ñ∆≈ˆñÊ6∆ñÊFñˆÂ˜F&∆R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'ÑeD’4&ñ∂TFV∆VvFP¢FWáC¢5G"Ç%Fˆ˜'ÇeD’2&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'ÖˆgF◊0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'ÖˆgF◊2“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ñ&ñ∂T§ƒƒî3CFV∆VvFP¢FWáC¢$§ƒ¬î3C&ñ∂R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê¶∆≈Ùî3Cˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê¶∆≈Ùî3Cˆ&ñ∂R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ñ&ñ∂TgóGFW%$ìÑFV∆VvFP¢FWáC¢5G"Ç$góGFW"$ìÇ&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊgóGFW%˜&ìÖˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊgóGFW%˜&ìÖˆ&ñ∂R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ñ&ñ∂T5dïdFV∆VvFP¢FWáC¢5G"Ç$7fóf&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê7fófˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê7fófˆ&ñ∂R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ˜'Ñ&ñ∂TÜW'G•Ö#ssFV∆VvFP¢FWáC¢$ÜW'G¢Ö"ss&ñ∂R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÜW'G•˜á%Ûss ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÜW'G•˜á%Ûss“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç&î6ˆÁ6ˆ∆RV∆∆óFñ6¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ6ˆÁ6ˆ∆UˆV∆∆óFñ6¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ6ˆÁ6ˆ∆UˆV∆∆óFñ6¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç&î6ˆÁ6ˆ∆R&˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ6ˆÁ6ˆ∆U˜&˜vW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ6ˆÁ6ˆ∆U˜&˜vW"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%Fˆ˜'ÇG&VF÷ñ∆¬Fó66˜fW'í6ˆ◊∆WFVB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFˆ˜'áG&VF÷ñ∆≈ˆFó66˜fW'ïˆ6ˆ◊∆WFV@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFˆ˜'áG&VF÷ñ∆≈ˆFó66˜fW'ïˆ6ˆ◊∆WFVB“6ÜV6∂VC≤–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%&˜vW"˜FñˆÁ2"ê¢ñ6ˆ‰Ê÷S¢'&˜vñÊr ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$D¥‚É$Ú"ÖD3sB¬WáW&ñ÷VÁF¬í"ê¢6ÜV6∂VC¢6WGFñÊw2ÊF∂ÂˆÉ&ıˆ%˜F3s@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊF∂ÂˆÉ&ıˆ%˜F3sB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6WGFñÊw2ÊF∂ÂˆÉ&ıˆ%˜F3sB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢∆&V¬∞¢FWáC¢5G"Ç$ˆÊ«íf˜"FÜR∆Vv7íD¥‚D3sB&˜vW"‚6WBeD’2&ñ∂RÊBeD’2&˜vW"FÚFó6&∆VBÊB&W7F'B¢‚FñvÊ˜7Fñ2&VB÷ˆÊ«í7W˜'B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%”2¬”B˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%6W&ñ¬˜'C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢76fW&˜vW%6W&ñ≈˜'EFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê76fU˜&˜vW ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Ê76fU˜&˜vW"“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢76fW&˜vW%6W&ñ≈˜'EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê76fU˜&˜vW"“76fW&˜vW%6W&ñ≈˜'EFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$eD’2&˜vW#¢"ê¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢'Bg&ˆ“FÜRFW67&óFñˆ‚&˜fRóB¬FÜRÊ÷Rˆbñ6∂W"&V∆˜p¢F˜FFñÊs¢vñÊF˜rÁVíÊ÷ˆFW&‚Úb¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢gF◊5&˜vW%FWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2ÊgF◊5˜&˜vW ¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤gF◊5&˜vW%FWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢gF◊5&˜vW%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊgF◊5˜&˜vW"“7G&ó'76íÜgF◊5&˜vW%FWáDfñV∆BÁf«VRì≤gF◊5&˜vW%FWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢“ †¢Vî'WGFˆ‚∞¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆∆˜w2ñ˜RFÚf˜&6R¢FÚ6ˆÊÊV7BFÚñ˜W"eD’2&˜vW"‚ñbñ˜R&Rñ‚F˜V'B¬∆VfRFÜó2Fó6&∆VBÊB6VÊB‚V÷ñ¬FÚFÜR¢7W˜'B‚FVfV«Bó2(	ƒFó6&∆VBÓ(	“"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fóG6Ü˜u&˜vW$FV∆VvFP¢FWáC¢5G"Ç$fóE6Ü˜r&˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóG6Ü˜u˜&˜vW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6∆ñ6∂VBÇì≤–¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóG6Ü˜u˜&˜vW"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6RFÜR&˜&ñWF'ífóE6Ü˜r&˜vW"&˜Fˆ6ˆ¬f˜"FWfñ6W2vÜ˜6RÊ÷R7F'G2vóFÇe2“‚FÜó2F∂W2&V6VFVÊ6R˜fW"˜FÜW"e2“FWfñ6R˜FñˆÁ2‚"ê¢fˆÁBÊ&ˆ∆C¢G'VP¢fˆÁBÊóF∆ñ3¢G'VP¢fˆÁBÁóÜV≈6ó¶S¢BÊ∆ñ6Fñˆ‚ÊfˆÁBÁóÜV≈6ó¶R“ ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢vFW'&˜vW%U4$FV∆VvFP¢FWáC¢5G"Ç%vFW%&˜vW"U4""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁvFW'&˜vW%˜W6 ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ÚÚñ‚BR„RFÜR&ˆ∆Rˆb7vóF6ÑFV∆VvFRÜ2ÊÚ7Fñˆ„¢F˜V&∆RFˆbFÜP¢ÚÚ67&VV‚&VFW"FñBÊ˜FÜñÊp¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6∆ñ6∂VBÇì≤–¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁvFW'&˜vW%˜W6"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fW'5&˜vW$FV∆VvFP¢FWáC¢5G"Ç%fW'2&˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁfW'5˜&˜vW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁfW'5˜&˜vW"“6ÜV6∂VC≤ñbÜ6ÜV6∂VBí≤6WGFñÊw2ÁfW'5˜G&VF÷ñ∆¬“f«6S≤6WGFñÊw2ÁfW'5˜G&VF÷ñ∆≈ˆ&Öˆñ&˜á7FW%˜«W2“f«6S≤6WGFñÊw2ÁfW'5˜G&VF÷ñ∆≈ˆ&Ö˜ßÉ#ˆGV∆∂óB“f«6S≤“vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%&ˆf˜&“ÙÊ˜&Fñ7G&6≤&˜vW"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%&ˆf˜&“7˜'B$¬ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&¬“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&≈˜g'sCÉ#“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%&Ùf˜&“7˜'B$¬Öe%sCÉ#‘îÂB„í ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&≈˜g'sCÉ# ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&≈˜g'sCÉ#“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&¬“f«6S∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%ÛsS"“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%&ˆf˜&“&˜vW"sS" ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%ÛsS ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%ÛsS"“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&¬“f«6S∞¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%˜7˜'E˜&≈˜g'sCÉ#“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%&Ùf˜&“&˜vW"ï¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4f˜&÷DfñV∆B∞¢ñC¢&ˆf˜&’&˜vW$ïFWáDfñV∆@¢f˜&÷C¢&Ü˜7B ¢6fVEFWáC¢6WGFñÊw2Á&ˆf˜&’˜&˜vW%ˆó ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢≤6WGFñÊw2Á&ˆf˜&’˜&˜vW%ˆó“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢&ˆf˜&’&˜vW$ïFWáDfñV∆BÁf∆ñBbb&ˆf˜&’&˜vW$ïFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&ˆf˜&’˜&˜vW%ˆó“&ˆf˜&’&˜vW$ïFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢V∆∆óFñ6ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$V∆∆óFñ6¬˜FñˆÁ2"ê¢ñ6ˆ‰Ê÷S¢&Ê˜&Fñ5˜v∆∂ñÊr ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢Fˆ◊ñ˜4V∆∆óFñ6ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç$Fˆ◊ñ˜2V∆∆óFñ6¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒFˆ◊ñ˜4V∆∆óFñ6≈7VVE&Fñ¢FWáC¢5G"Ç%7VVB&FñÛ¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢Fˆ◊ñ˜4V∆∆óFñ6≈7VVE&FñıFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊFˆ◊ñ˜5ˆV∆∆óFñ6≈˜7VVE˜&Fñ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÊFˆ◊ñ˜5ˆV∆∆óFñ6≈˜7VVE˜&FñÚ“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥Fˆ◊ñ˜4V∆∆óFñ6≈&FñÙ'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fˆ◊ñ˜4V∆∆óFñ6≈7VVE&FñıFWáDfñV∆BÁf∆ñBbbFˆ◊ñ˜4V∆∆óFñ6≈7VVE&FñıFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFˆ◊ñ˜5ˆV∆∆óFñ6≈˜7VVE˜&FñÚ“Fˆ◊ñ˜4V∆∆óFñ6≈7VVE&FñıFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢Fˆ◊ñ˜4V∆∆óFñ6ƒñÊ6∆ñÊFñˆ‰FV∆VvFP¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚7W˜'FVB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊFˆ◊ñ˜5ˆV∆∆óFñ6≈ˆñÊ6∆ñÊFñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊFˆ◊ñ˜5ˆV∆∆óFñ6≈ˆñÊ6∆ñÊFñˆ‚“6ÜV6∂V@¢–¢–¢–¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢$∆ñfRfóFÊW72ìWÜíÑ54dRí ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%6W&ñ¬˜'C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢76fVV∆∆óFñ6≈6W&ñ≈˜'EFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê76fUˆV∆∆óFñ6≈˜˜'@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Ê76fUˆV∆∆óFñ6≈˜˜'B“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢76fVV∆∆óFñ6≈6W&ñ≈˜'EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê76fUˆV∆∆óFñ6≈˜˜'B“76fVV∆∆óFñ6≈6W&ñ≈˜'EFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$eD’2V∆∆óFñ6√¢"ê¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢'Bg&ˆ“FÜRFW67&óFñˆ‚&˜fRóB¬FÜRÊ÷Rˆbñ6∂W"&V∆˜p¢F˜FFñÊs¢vñÊF˜rÁVíÊ÷ˆFW&‚Úb¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢gF◊4V∆∆óFñ6≈FWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2ÊgF◊5ˆV∆∆óFñ6¿¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤gF◊4V∆∆óFñ6≈FWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢gF◊4V∆∆óFñ6≈FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊgF◊5ˆV∆∆óFñ6¬“7G&ó'76íÜgF◊4V∆∆óFñ6≈FWáDfñV∆BÁf«VRì≤gF◊4V∆∆óFñ6≈FWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆∆˜w2ñ˜RFÚf˜&6R¢FÚ6ˆÊÊV7BFÚñ˜W"eD’2V∆∆óFñ6¬‚ñbñ˜R&Rñ‚F˜V'B¬∆VfRFÜó2Fó6&∆VBÊB6VÊB‚V÷ñ¬FÚFÜR¢7W˜'B‚FVfV«Bó2Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢wñ◊7Fñ6¥uÉcV∆∆óFñ6ƒFV∆VvFP¢FWáC¢$wñ◊7Fñ6≤uÉb„ ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êwñ◊7Fñ6µˆwÉeÛˆV∆∆óFñ6¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êwñ◊7Fñ6µˆwÉeÛˆV∆∆óFñ6¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢&ˆf˜&‘V∆∆óFñ6ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%&ˆf˜&“ÙÊ˜&Fñ7G&6≤V∆∆óFñ6¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&ˆf˜&‘áñ'&ñDFV∆VvFP¢FWáC¢%&ˆf˜&“áñ'&ñBG&ñÊW"ÖB ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆf˜&’ˆáñ'&ñE˜G&ñÊW%˜á@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&ˆf˜&’ˆáñ'&ñE˜G&ñÊW%˜áB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&ˆf˜&‘áñ'&ñEdT√3ÉTFV∆VvFP¢FWáC¢5G"Ç%&ˆf˜&“áñ'&ñBG&ñÊW"dT√3ÉR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆf˜&’ˆáñ'&ñE˜G&ñÊW%ıdT√3ÉP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&ˆf˜&’ˆáñ'&ñE˜G&ñÊW%ıdT√3ÉR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$Ê˜&Fñ7G&6≤3r„R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊ˜&Fñ7G&6µˆV∆∆óFñ6≈ˆ3uÛP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊ˜&Fñ7G&6µˆV∆∆óFñ6≈ˆ3uÛR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$Ê˜&Fñ5G&6≤V∆∆óFñ6¬4Sví ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊ˜&Fñ7G&6µ˜6Svê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊ˜&Fñ7G&6µ˜6Sví“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$Ê˜&Fñ5G&6≤V∆∆óFñ6¬76W6fW"3s ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊ˜&Fñ7G&6µˆV∆∆óFñ6≈˜3s ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊ˜&Fñ7G&6µˆV∆∆óFñ6≈˜3s“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$6ˆ◊Êñˆ‚ï¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4f˜&÷DfñV∆B∞¢ñC¢&ˆf˜&‘V∆∆óFñ6ƒ6ˆ◊Êñˆ‰ïFWáDfñV∆@¢f˜&÷C¢&Ü˜7B ¢6fVEFWáC¢6WGFñÊw2Á&ˆf˜&’ˆV∆∆óFñ6≈ˆó ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á&ˆf˜&’ˆV∆∆óFñ6≈ˆó“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢&ˆf˜&‘V∆∆óFñ6ƒ6ˆ◊Êñˆ‰ïFWáDfñV∆BÁf∆ñBbb&ˆf˜&‘V∆∆óFñ6ƒ6ˆ◊Êñˆ‰ïFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&ˆf˜&’ˆV∆∆óFñ6≈ˆó“&ˆf˜&‘V∆∆óFñ6ƒ6ˆ◊Êñˆ‰ïFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$D"&V÷˜FR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊ˜&Fñ7G&6µˆñfóEˆF%˜&V÷˜FP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊ˜&Fñ7G&6µˆñfóEˆF%˜&V÷˜FR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢“ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢6ˆ∆TV∆∆óFñ6ƒ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%6ˆ∆RV∆∆óFñ6¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆TV∆∆óFñ6ƒñÊ6∆ñÊFñˆ‰FV∆VvFP¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚7W˜'FVB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆UˆV∆∆óFñ6≈ˆñÊ6∆ñÊFñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6ˆ∆UˆV∆∆óFñ6≈ˆñÊ6∆ñÊFñˆ‚“6ÜV6∂VC≤–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6ˆ∆TV∆∆óFñ6ƒSSTFV∆VvFP¢FWáC¢5G"Ç$SSRV∆∆óFñ6¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6ˆ∆UˆV∆∆óFñ6≈ˆSSP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6ˆ∆UˆV∆∆óFñ6≈ˆSSR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç&î6ˆÊ6WBV∆∆óFñ6¬˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç&î6ˆÊ6WBV∆∆óFñ6¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ6ˆÊ6WEˆV∆∆óFñ6¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ6ˆÊ6WEˆV∆∆óFñ6¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢GfÊ6VE6WGFñÊw466˜&Fñˆ‡¢FóF∆S¢5G"Ç$GfÊ6VB6WGFñÊw2"ê¢ñ6ˆ‰Ê÷S¢&'Vñ∆B ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢Ú˜vñGFÉ¢cC ¢ÚˆÊ6Ü˜'2ÁF˜¢63Ê&˜GFˆ–¢ÚˆÊ6Ü˜'2ÁF˜÷&vñ„¢ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÁF˜÷&vñ„¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚÇ¢ ¢ñC¢∆&Vƒfñ«FW$FWfñ6P¢FWáC¢5G"Ç$÷ÁV¬FWfñ6S¢"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢fñ«FW$FWfñ6UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2Êfñ«FW%ˆFWfñ6P¢&V6ˆvÊó¶VDfó'7C¢G'VP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤fñ«FW$FWfñ6UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆ¥fñ«FW$FWfñ6T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fñ«FW$FWfñ6UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êfñ«FW%ˆFWfñ6R“7G&ó'76íÜfñ«FW$FWfñ6UFWáDfñV∆BÁf«VRì≤fñ«FW$FWfñ6UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6Ñfñ«FW$FWfñ6T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆∆˜w2ñ˜RFÚf˜&6R¢FÚ6ˆÊÊV7BFÚñ˜W"WVó÷VÁBá6VR(	ƒ&«VWFˆ˜FÇG&˜V&∆W6Üˆ˜FñÊ~(	“&V∆˜rí‚FVfV«Bó2(	ƒFó6&∆VBÓ(	“"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$6ˆÊfó&“7F˜v˜&∂˜WB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê6ˆÊfó&’˜7F˜˜v˜&∂˜W@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Ê6ˆÊfó&’˜7F˜˜v˜&∂˜WB“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6Ü˜w26ˆÊfó&÷Fñˆ‚˜W&Vf˜&R7F˜ñÊrFÜRv˜&∂˜WBg&ˆ“FÜRTí‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V«vGDˆfg6W@¢FWáC¢5G"Ç%vGBˆfg6WC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢vGDˆfg6WEFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2ÁvGEˆˆfg6W@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÁvGEˆˆfg6WB“f«VS≤6WGFñÊw2ÁG&VF÷ñ∆ƒFFˆñÁG2“"#≤6WGFñÊw2ÊW&tFFˆñÁG2“"#≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∑vGDˆfg6WD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢vGDˆfg6WEFWáDfñV∆BÁf∆ñBbbvGDˆfg6WEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁvGEˆˆfg6WB“vGDˆfg6WEFWáDfñV∆BÁf«VS≤6WGFñÊw2ÁG&VF÷ñ∆ƒFFˆñÁG2“"#≤6WGFñÊw2ÊW&tFFˆñÁG2“"#≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"vGB˜WGWBf˜"÷˜fñÊrñ˜W"fF"f7FW"˜6∆˜vW"ñ‚ßvñgB˜"˜FÜW"6ñ÷ñ∆"22víˆb6∆ñ'&FñÊrñ˜W"WVó÷VÁB‚FÜRÁV÷&W"ñ˜RVÁFW"2‚ˆfg6WBFG2FÜB÷˜VÁBFÚñ˜W"vGG2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V«vGDvñ‡¢FWáC¢5G"Ç%vGBvñ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢vGDvñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÁvGEˆvñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÁvGEˆvñ‚“f«VS≤6WGFñÊw2ÁG&VF÷ñ∆ƒFFˆñÁG2“"#≤6WGFñÊw2ÊW&tFFˆñÁG2“"#≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµvGDvñ‰'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢vGDvñÂFWáDfñV∆BÁf∆ñBbbvGDvñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁvGEˆvñ‚“vGDvñÂFWáDfñV∆BÁf«VS≤6WGFñÊw2ÁG&VF÷ñ∆ƒFFˆñÁG2“"#≤6WGFñÊw2ÊW&tFFˆñÁG2“"#≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"vGB˜WGWBf˜"÷˜fñÊrñ˜W"fF"f7FW"˜6∆˜vW"ñ‚ßvñgB˜"˜FÜW"6ñ÷ñ∆"22víˆb6∆ñ'&FñÊrñ˜W"WVó÷VÁB‚f˜"WÜ◊∆R¬FÚW6R&˜vW"FÚ7ñ6∆Rñ‚ßvñgB¬ñ˜R6˜V∆BF˜V&∆Rñ˜W"vGB˜WGWBFÚ&WGFW"÷F6Çñ˜W"7ñ6∆ñÊr7VVB'íVÁFW&ñÊr"‚FÜRÁV÷&W"ñ˜RVÁFW"ó2◊V«Fó∆ñW"∆ñVBFÚñ˜W"7GV¬vGG2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V«vGD÷Ä¢FWáC¢5G"Ç$÷ÇvGC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢vGD÷ÖFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÁvGEˆ÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢6WGFñÊw2ÁvGEˆ÷Ç“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµvGD÷Ñ'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢vGD÷ÖFWáDfñV∆BÁf∆ñBbbvGD÷ÖFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁvGEˆ÷Ç“vGD÷ÖFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆ñ÷óG2FÜRvGB˜WGWB6VÁB'í¢‚6WBFÚFÚFó6&∆RFÜR∆ñ÷óB‚FVfV«Bó2ìììír‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V«7VVDˆfg6W@¢FWáC¢5G"Ç%7VVBˆfg6WB"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢7VVDˆfg6WEFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Á7VVEˆˆfg6W@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Á7VVEˆˆfg6WB“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∑7VVDˆfg6WD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢7VVDˆfg6WEFWáDfñV∆BÁf∆ñBbb7VVDˆfg6WEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7VVEˆˆfg6WB“7VVDˆfg6WEFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"7VVBf˜"÷˜fñÊrñ˜W"fF"f7FW"˜6∆˜vW"ñ‚ßvñgBñbñ˜W"WVó÷VÁB˜WGWG27VVB'WBÊ˜BvGG2‚FÜRÁV÷&W"ñ˜RVÁFW"2‚ˆfg6WBFG2FÜB÷˜VÁBFÚñ˜W"7VVB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–††¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V«7VVDvñ‡¢FWáC¢5G"Ç%7VVBvñ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢7VVDvñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á7VVEˆvñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Á7VVEˆvñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ7VVDvñ‰'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢7VVDvñÂFWáDfñV∆BÁf∆ñBbb7VVDvñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7VVEˆvñ‚“7VVDvñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"7VVB˜WGWBf˜"÷˜fñÊrñ˜W"fF"f7FW"˜6∆˜vW"ñ‚ßvñgB˜"˜FÜW"22víˆb6∆ñ'&FñÊrñ˜W"WVó÷VÁBñbñ˜W"WVó÷VÁB˜WGWG27VVB'WBÊ˜BvGG2‚f˜"WÜ◊∆R¬FÚW6R&˜vW"FÚ7ñ6∆Rñ‚ßvñgB¬ñ˜R6˜V∆BF˜V&∆Rñ˜W"7VVB˜WGWBFÚ&WGFW"÷F6Çñ˜W"7ñ6∆ñÊr7VVB‚FÜRÁV÷&W"ñ˜RVÁFW"ó2◊V«Fó∆ñW"∆ñVBFÚñ˜W"7GV¬7VVB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V∆6FVÊ6Tˆfg6W@¢FWáC¢5G"Ç$6FVÊ6Rˆfg6WB"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢6FVÊ6Tˆfg6WEFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Ê6FVÊ6Uˆˆfg6W@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê6FVÊ6Uˆˆfg6WB“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ∂6FVÊ6Tˆfg6WD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢6FVÊ6Tˆfg6WEFWáDfñV∆BÁf∆ñBbb6FVÊ6Tˆfg6WEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê6FVÊ6Uˆˆfg6WB“6FVÊ6Tˆfg6WEFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"6FVÊ6R˜WGWB‚FÜRÁV÷&W"ñ˜RVÁFW"2‚ˆfg6WBFG2FÜB÷˜VÁBFÚñ˜W"6FVÊ6R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V∆6FVÊ6Tvñ‡¢FWáC¢5G"Ç$6FVÊ6Rvñ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢6FVÊ6TvñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê6FVÊ6Uˆvñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê6FVÊ6Uˆvñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥6FVÊ6Tvñ‰'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢6FVÊ6TvñÂFWáDfñV∆BÁf∆ñBbb6FVÊ6TvñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê6FVÊ6Uˆvñ‚“6FVÊ6TvñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚ñÊ7&V6RˆFV7&V6Rñ˜W"6FVÊ6R˜WGWB2víˆb6∆ñ'&FñÊrñ˜W"WVó÷VÁBñbñ˜W"WVó÷VÁB˜WGWG26FVÊ6R'WBÊ˜BvGG2‚FÜRÁV÷&W"ñ˜RVÁFW"ó2◊V«Fó∆ñW"∆ñVBFÚñ˜W"7GV¬6FVÊ6R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢∆&V¬∞¢ñC¢7G&f∆&V¿¢ÚÚ6∆76ñ2ˆÊ«ì¢FÜR÷ˆFW&‚∆ˆˆ≤6Ü˜w2FÜR7V&ÜVFW"&V∆˜r¬2$v&÷ñ‚6ˆÊÊV7B ¢fó6ñ&∆S¢vñÊF˜rÁVíÊ÷ˆFW&‡¢FWáC¢5G"Ç%7G&f"ê¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢–†¢∆&V¬∞¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢7V&ÜVFW"ˆbFÜR7G&f6WGFñÊw2¬2$v&÷ñ‚6ˆÊÊV7B"“FóF∆R6÷∆¬B¿¢ÚÚ÷VFóV“¬ñ‚FÜR66VÁC≤ñ‚g&÷RvóFÇ7G&fW∆ˆBóB&VB2FÜRÊ÷RˆbFÜB&˜p¢fó6ñ&∆S¢vñÊF˜rÁVíÊ÷ˆFW&‡¢FWáC¢7G&f∆&V¬ÁFWá@¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÁVíÊfˆÁD∆&Vƒ∆&vP¢fˆÁBÁvVñváC¢fˆÁB‰÷VFóV–¢6ˆ∆˜#¢vñÊF˜rÁVíÊ66VÁ@¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%7G&fW∆ˆC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢f«VT6ˆ÷&Ù&˜Ç∞¢ñC¢7G&fW∆ˆD÷ˆFP¢÷ˆFV√¢≤$«vó2"¬%&WVW7B"¬$Fó6&∆VB"–¢∆&V«3¢á≤$«vó2#¢5G"Ç$«vó2"í¬%&WVW7B#¢5G"Ç%&WVW7B"í¬$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2Á7G&f˜W∆ˆEˆ÷ˆFP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤7G&fW∆ˆD÷ˆFRÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢7G&fW∆ˆD÷ˆFRÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7G&f˜W∆ˆEˆ÷ˆFR“7G&fW∆ˆD÷ˆFRÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V≈7G&f7VffóÄ¢FWáC¢5G"Ç%7VffóÇ7FófóGì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢7G&f7VffóÖFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á7G&f˜7VffóÄ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢6WGFñÊw2Á7G&f˜7VffóÇ“FWá@¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ7G&f7VffóÑ'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢7G&f7VffóÖFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7G&f˜7VffóÇ“7G&f7VffóÖFWáDfñV∆BÁFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$FVfV«Bó2(	≈¢Ó(	“∆V6R∆VfRFÜó26WBFÚFVfV«B6ÚFÜB˜FÜW"7G&fW6W'2vñ∆¬6VRFÜR£≤FñÁí&óBˆbGfW'Fó6ñÊrFÜBÜV«2&ˆ÷˜FRFÜRÊB7W˜'BóG2FWfV∆˜÷VÁB‚ñbñ˜R6Üˆ˜6RFÚ&V÷˜fRóB¬∆V6R6ˆÁ6ñFW"6ˆÁG&ñ'WFñÊrFÚFÜRFWfV∆˜W.(	ó2G&Vˆ‚˜"'Wí÷R6ˆffVR66˜VÁG2˜"ßW7B7V'67&ñ&RFÚFÜR7vr&rñ‚FÜR∆VgB6ñFR&"FÚ∆∆˜r÷RFÚ6ˆÁFñÁVRFWfV∆˜ñÊrÊB7W˜'FñÊrFÜR‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%7G&fWáFW&Ê¬'&˜w6W"WFÇ"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G&fˆWFÖˆWáFW&Ê≈˜vV&'&˜w6W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7G&fˆWFÖˆWáFW&Ê≈˜vV&'&˜w6W"“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%¢6‚˜V‚‚WáFW&Ê¬'&˜w6W"FÚWFÜ˜&ó¶R7G&f‚FVfV«C¢Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢7G&ffó'GVƒ7FófóGîFV∆VvFP¢FWáC¢5G"Ç%7G&ffó'GV¬7FófóGíFr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G&f˜fó'GV≈ˆ7FófóGê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G&f˜fó'GV≈ˆ7FófóGí“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊBFÜRfó'GV¬FrFÚFÜR7G&f7FófóGí"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢7G&f7ñÁFÜWFñ4w5G&6¥FV∆VvFP¢FWáC¢5G"Ç%7G&f7ñÁFÜWFñ2u2G&6≤"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G&f˜7ñÁFÜWFñ5ˆw5˜G&6∞¢VÊ&∆VC¢6WGFñÊw2Á7G&f˜fó'GV≈ˆ7FófóGê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G&f˜7ñÁFÜWFñ5ˆw5˜G&6≤“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç%w&óFR7ñÁFÜWFñ2u2G&6≤FÚfó'GV¬7FófóFñW2vóFÜ˜WBu2‚7G&f÷íFÜV‚6Ü˜rV∆WfFñˆ‚¬'WBFÜR&˜WFRó2Ê˜B&V¬‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%7G&fG&VF÷ñ∆¬Fr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G&f˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G&f˜G&VF÷ñ∆¬“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊBFÜRG&VF÷ñ∆¬FrFÚFÜR7G&f7FófóGívÜV‚ñ˜R&RW6ñÊrG&VF÷ñ∆¬‚ñbñ˜RvÁBFÚ6VRFÜRV∆WfFñˆ‚ˆ‚7G&f¬ñ˜RÊVVBFÚFó6&∆RFÜó2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$FFR&VfóÇˆ‚7G&fv˜&∂˜WB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G&fˆFFU˜&VfóÄ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G&fˆFFU˜&VfóÇ“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊBFÜRFFRFÚFÜR7G&f7FófóGí2&VfóÇˆÊ«íf˜"Êˆ‚’V∆˜Fˆ‚v˜&∂˜WB"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fˆ«V÷T6ÜÊvTvV'4FV∆VvFP¢FWáC¢5G"Ç%fˆ«V÷R'WGFˆÁ26ÜÊvRvV'2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfˆ«V÷Uˆ6ÜÊvUˆvV'0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfˆ«V÷Uˆ6ÜÊvUˆvV'2“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆∆˜w2ñ˜RFÚ6ÜÊvR&W6ó7FÊ6RGW&ñÊrWFÚ÷fˆ∆∆˜r÷ˆFRW6ñÊrFÜRfˆ«V÷R'WGFˆÁ2ˆbFÜRFWfñ6R'VÊÊñÊr¢¬&«VWFˆ˜FÇÜVGÜˆÊW2˜"&«VWFˆ˜FÇ&V÷˜FR‚6ÜÊvW2÷FRW6ñÊrFÜW6RWáFW&Ê¬6ˆÁG&ˆ«2vñ∆¬&Rfó6ñ&∆Rñ‚FÜRvV'2Fñ∆R‚FÜó2ó2dU%íU4TeT¬fVGW&RFVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%fˆ«V÷R'WGFˆÁ2FV&˜VÊ6ñÊr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊvV'5˜fˆ«V÷UˆFV&˜VÊ6ñÊp¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊvV'5˜fˆ«V÷UˆFV&˜VÊ6ñÊr“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$FV&˜VÊ6RFÜRfˆ«V÷R'WGFˆÁ2¬6Úñ˜Rvñ∆¬ˆÊ«í6VRvV"7FWñbFÜW&R&R"˜"÷˜&Rfˆ«V÷RÊV"7FW2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&V≈˜vW$fp¢FWáC¢5G"Ç%˜vW"fW&vñÊr÷ˆFS¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢ñC¢˜vW$ft6ˆ÷&¢÷ˆFV√¢∑5G"Ç$ˆfb"í¬5G"Ç#26V6ˆÊG2"í¬5G"Ç#R6V6ˆÊG2"ï–¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢7W'&VÁDñÊFWÉ¢∞¢ñbá6WGFñÊw2Á˜vW%ˆfuÛ72í&WGW&‚∞¢ñbá6WGFñÊw2Á˜vW%ˆfuÛW2í&WGW&‚#∞¢&WGW&‚∞¢–¢ˆ‰7FófFVC¢∞¢ñbÜ7W'&VÁDñÊFWÇ””“í∞¢6WGFñÊw2Á˜vW%ˆfuÛ72“f«6S∞¢6WGFñÊw2Á˜vW%ˆfuÛW2“f«6S∞¢“V«6RñbÜ7W'&VÁDñÊFWÇ””“í∞¢6WGFñÊw2Á˜vW%ˆfuÛ72“G'VS∞¢6WGFñÊw2Á˜vW%ˆfuÛW2“f«6S∞¢“V«6RñbÜ7W'&VÁDñÊFWÇ””“"í∞¢6WGFñÊw2Á˜vW%ˆfuÛ72“f«6S∞¢6WGFñÊw2Á˜vW%ˆfuÛW2“G'VS∞¢–¢–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbFÜR˜vW"˜WGWB˜vGG2ñ˜W"WVó÷VÁB6VÊG2FÚ¢ó2VóFRf&ñ&∆R¬FÜó26WGFñÊrvñ∆¬&W7V«Bñ‚6÷ˆ˜FÜW"˜vW"¶ˆÊRw&á2‚FÜó2ó2«6ÚÜV«gV¬f˜"W6RvóFÇ˜vW"÷WFW"VF«2‚W6W2Ü&÷ˆÊñ2fW&vñÊrvÜñ6Ç6÷ˆ˜Fá2˜vW"7ñ∂W2&WGFW"FÜ‚&óFÜ÷WFñ2fW&vñÊr‚ñbÁí&VFñÊró2¬˜vW"ñ÷÷VFñFV«í&V6ˆ÷W2‚FVfV«Bó2ˆfbÂ∆Â∆‰î’ı%DÂB‰ıDU3•∆‚“ÊÚfW&vR˜6÷ˆ˜FÇñ‚Üˆ÷WG&ñÊW"6ˆÊfñrf˜"7FÊF&BÜˆ÷RG&ñÊW'2vÜñ6Çv˜&≤Bá¢ÑÊÚ&6R÷ˆFRfñ∆&∆Rï∆‚“Fó6&∆RfW&vRˆ‚7&B'Gí2Ö&˜WgíıßvñgBÙ◊ïvÜˆ˜6ÇWF2í˜"6V∆V7B6V2ñ‚FÜR∆‚“ÊVVBFÚW6R¢ñ‚'&ñFvR÷ˆFR∆‚“f˜"V∆óFRÜˆ÷RG&ñÊW'2˜"FÜ˜6RvÜÚÜfR&6R÷ˆFRÉá¢í¬ñbóBw2Ê˜B7Vffñ6ñVÁBf˜"6ˆ÷RW6W'2¬W6ñÊrV∆óFRÙÜˆ÷WG&ñÊW"6÷ˆ˜FÜñÊrñ‚FFóFñˆ‚FÚ¢6÷ˆ˜FÜñÊrvñ∆¬ñ◊&˜fRóB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ñÁ7FÁE˜vW$ˆÂW6P¢FWáC¢5G"Ç$ñÁ7FÁB˜vW"ˆ‚W6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊñÁ7FÁE˜˜vW%ˆˆÂ˜W6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊñÁ7FÁE˜˜vW%ˆˆÂ˜W6R“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2FÜR6∆7V∆Fñˆ‚ˆbvGG2¬WfV‚vÜñ∆Rñ‚W6R÷ˆFR‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ßvñgDÊVvFófTñÊ6∆ñÁFñˆÂÉ$FV∆VvFP¢FWáC¢5G"Ç$F˜V&∆RÊVvFófRñÊ6∆ñÊFñˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgEˆÊVvFófUˆñÊ6∆ñÊFñˆÂ˜É ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÁßvñgEˆÊVvFófUˆñÊ6∆ñÊFñˆÂ˜É"“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç%GW&‚FÜó2ˆ‚ñbñ˜RÜfR&ñ∂RvóFÇñÊ6∆ñÊFñˆ‚6&ñ∆óFñW2FÚfóÇßvñgN(	ó2'VrFÜB6VÊG2Ü∆b÷ÊVvFófRF˜vÊÜñ∆¬ñÊ6∆ñÊFñˆ‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6W@¢FWáC¢5G"Ç%ßvñgBñÊ6∆ñÊFñˆ‚ˆfg6WC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6WEFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆˆfg6W@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆˆfg6WB“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµG&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6WD'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6WEFWáDfñV∆BÁf∆ñBbbG&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6WEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆˆfg6WB“G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰ˆfg6WEFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚ˆfg6WBÊBvñ‚&RW6VBFÚFßW7BFÜRñÊ6∆ñÊR6WB'íßvñgBñÁ7FVBˆb¬˜"ñ‚FFóFñˆ‚FÚ¬W6ñÊrFÜR¢ßvñgBvñ‚6WGFñÊr‚f˜"WÜ◊∆R¬vÜV‚ßvñgB6ÜÊvW2FÜRñÊ6∆ñÊRFÚR¬ñ˜R6‚ÜfRñ˜W"G&VF÷ñ∆¬6ÜÊvRFÚ"R‚FÜRÁV÷&W"ñ˜RVÁFW"2‚ˆfg6WBFG2FÚFÜRñÊ6∆ñÊFñˆ‚6VÁBg&ˆ“ßvñgB˜"Áí˜FÜW"7&B'Gí‚FVfV«Bó2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñ‡¢FWáC¢5G"Ç%ßvñgBñÊ6∆ñÊFñˆ‚vñ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆvñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆvñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµG&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñ‰'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñÂFWáDfñV∆BÁf∆ñBbbG&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgEˆñÊ6∆ñÊFñˆÂˆvñ‚“G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰vñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜRÁV÷&W"ñ˜RVÁFW"2vñ‚ó2◊V«Fó∆ñW"∆ñVBFÚFÜRñÊ6∆ñÊFñˆ‚6VÁBg&ˆ“ßvñgB˜"Áí˜FÜW"7&B'Gí‚FVfV«Bó2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷ñÊñ◊V“ñÊ6∆ñÊFñˆ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢÷ñ‰ñÊ6∆ñÊFñˆÂFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Ê÷ñÂˆñÊ6∆ñÊFñˆ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê÷ñÂˆñÊ6∆ñÊFñˆ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢÷ñ‰ñÊ6∆ñÊFñˆÂFWáDfñV∆BÁf∆ñBbb÷ñ‰ñÊ6∆ñÊFñˆÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê÷ñÂˆñÊ6∆ñÊFñˆ‚“÷ñ‰ñÊ6∆ñÊFñˆÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RFˆ‚wBvÁBFÚvÚ&V∆˜r6W'Fñ‚ñÊ6∆ñÊFñˆ‚f«VRf˜"&ñ∂W2ÊBG&VF÷ñ∆¬6WBFÜR÷ñ‚‚f«VRÜW&R‚FVfV«C¢”ììí‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒñÊ6∆ñÊFñˆÂ7FW ¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚7FW¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢ñÊ6∆ñÊFñˆÂ7FWFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÁG&VF÷ñ∆≈˜7FWˆñÊ6∆ñÊP¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÁG&VF÷ñ∆≈˜7FWˆñÊ6∆ñÊR“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥ñÊ6∆ñÊFñˆÂ7FW'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ñÊ6∆ñÊFñˆÂ7FWFWáDfñV∆BÁf∆ñBbbñÊ6∆ñÊFñˆÂ7FWFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁG&VF÷ñ∆≈˜7FWˆñÊ6∆ñÊR“ñÊ6∆ñÊFñˆÂ7FWFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç"ÑñÊ6∆ñÊRFñ∆RíFÜó26ˆÁG&ˆ«2FÜR÷˜VÁBˆbFÜRñÊ7&V6R˜"FV7&V6Rñ‚FÜRñÊ6∆ñÊFñˆ‚vÜV‚ñ˜R&W72FÜR«W2˜"÷ñÁW2'WGFˆ‚ñ‚FÜRñÊ6∆ñÊRFñ∆Rf˜"&˜FÇG&VF÷ñ∆«2ÊB&ñ∂W2‚FVfV«Bó2„R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%6VÊB&V¬ñÊ6∆ñÊFñˆ‚FÚfó'GV¬'&ñFvR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&V≈ˆñÊ6∆ñÊFñˆÂ˜Fı˜fó'GV≈˜G&V÷ñ∆≈ˆ'&ñFvP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á&V≈ˆñÊ6∆ñÊFñˆÂ˜Fı˜fó'GV≈˜G&V÷ñ∆≈ˆ'&ñFvR“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$'íFVfV«B¢6VÊG2FÚFÜRfó'GV¬&«VWFˆ˜FÇÙDï$4Ù‚'&ñFvRFÜR7W'&VÁBñÊ6∆ñÊFñˆ‚ˆbFÜRG&VF÷ñ∆¬‚VÊ&∆ñÊrFÜó2¬óBvñ∆¬6VÊBñÁ7FVBFÜRˆÊRvñáF˜WB6ˆÁ6ñFW&ñÊrñÊ6∆ñÊFñˆ‚vñ‚˜"ˆfg6WB‚FVfV«C¢f«6R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–††¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$Fó6&∆RvGFvRg&ˆ“÷6ÜñÊW'í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁvGEˆñvÊ˜&Uˆ'Vñ«Fñ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÁvGEˆñvÊ˜&Uˆ'Vñ«Fñ‚“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜó2&WfVÁG2ñ˜W"fóFÊW72FWfñ6Rg&ˆ“6VÊFñÊróG2vGFvR6∆7V∆Fñˆ‚FÚ¢ÊBFVfV«G2FÚÆ(	ó2÷˜&R67W&FR6∆7V∆Fñˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6R&W6ó7FÊ6RñÁ7FVBˆbñÊ6∆ñÊFñˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êf˜&6U˜&W6ó7FÊ6UˆñÁ7FVEˆñÊ6∆ñÊFñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Êf˜&6U˜&W6ó7FÊ6UˆñÁ7FVEˆñÊ6∆ñÊFñˆ‚“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$f˜"FÜR6÷'BG&ñÊW'2¬W6R&W6ó7FÊ6RñÁ7FVBˆbñÊ6∆ñÊFñˆ‚‚FÜó26Ü˜V∆BÜV«ñbñ˜RFˆ‚wBvÁBFÚÜfRFÜRvÜˆÚ6∆ñ÷"˜"6ñ÷ñ∆"FÚ6ÜÊvRñÊ6∆ñÊFñˆ‚vÜV‚ñ˜R6ÜÊvRvV'2‚FVfV«C¢Fó6&∆VB"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%&W6ó7FÊ6R6ˆ◊Fñ&ñ∆óGí"ê¢fó6ñ&∆S¢6WGFñÊw2Êf˜&6U˜&W6ó7FÊ6UˆñÁ7FVEˆñÊ6∆ñÊFñˆ‡¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&W6ó7FÊ6Uˆ6ˆ◊Fñ&ñ∆óGê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á&W6ó7FÊ6Uˆ6ˆ◊Fñ&ñ∆óGí“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆RFÜó2ñb6ÜÊvñÊr&W6ó7FÊ6Rñ‚¢ˆÊ«í6WG2FÜR&ñ∂RFÚ∆WfV¬˜"÷Üñ◊V“‚6VÊG2eD’2&W6ó7FÊ6R◊V«Fó∆ñVB'í‚FVfV«C¢Fó6&∆VB‚"ê¢fó6ñ&∆S¢6WGFñÊw2Êf˜&6U˜&W6ó7FÊ6UˆñÁ7FVEˆñÊ6∆ñÊFñˆ‡¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$WFÙ∆ˆ‚Fó7FÊ6S¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢WFÙ∆ˆ‰Fó7FÊ6UFWáDfñV∆@¢6fVEFWáC¢á6WGFñÊw2Ê÷ñ∆W5˜VÊóC˜6WGFñÊw2ÊWFˆ∆ˆFó7FÊ6R¢„c#3sß6WGFñÊw2ÊWFˆ∆ˆFó7FÊ6RíÁFÙfóÜVBÉê¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÊWFˆ∆ˆFó7FÊ6R“á6WGFñÊw2Ê÷ñ∆W5˜VÊóC˜f«VR¢„cì3Cßf«VRê¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢WFÙ∆ˆ‰Fó7FÊ6UFWáDfñV∆BÁf∆ñBbbWFÙ∆ˆ‰Fó7FÊ6UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊWFˆ∆ˆFó7FÊ6R“á6WGFñÊw2Ê÷ñ∆W5˜VÊóCˆWFÙ∆ˆ‰Fó7FÊ6UFWáDfñV∆BÁf«VR¢„cì3C¶WFÙ∆ˆ‰Fó7FÊ6UFWáDfñV∆BÁf«VRì≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚G&ñvvW"WFÚ∆2ñ‚FÜRdïBfñ∆R&6VBˆ‚Fó7FÊ6R‚VÊóC¢SFVfV«C¢ÜFó6&∆VBí‚"íÊ&rá6WGFñÊw2Ê÷ñ∆W5˜VÊóBÚ5G"Ç$÷í"í¢5G"Ç$¥“"íê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$ñÊ6∆ñÊFñˆ‚FV∆ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰FV∆ïFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊñÊ6∆ñÊFñˆÂˆFV∆ï˜6V6ˆÊG0¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÊñÊ6∆ñÊFñˆÂˆFV∆ï˜6V6ˆÊG2“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰FV∆ïFWáDfñV∆BÁf∆ñBbbG&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰FV∆ïFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊñÊ6∆ñÊFñˆÂˆFV∆ï˜6V6ˆÊG2“G&VF÷ñ∆ƒñÊ6∆ñÊFñˆ‰FV∆ïFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜó26∆˜rF˜v‚FÜRñÊ6∆ñÊFñˆ‚6ÜÊvW2FFñÊrFV∆í&WGvVV‚V6Ç6ÜÊvR‚FÜó2ó2Ê˜B∆ñVBFÚ∆¬FÜR÷ˆFV¬ˆbG&VF÷ñ∆¬ˆ&ñ∂R‚FVfV«Bó2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ ¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢66W6˜&ñW466˜&Fñˆ‡¢FóF∆S¢5G"Ç$66W76˜&ñW2"ê¢ñ6ˆ‰Ê÷S¢&FWfñ6W5ˆ˜FÜW" ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢6FVÊ6U6VÁ6˜$˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç$6FVÊ6R6VÁ6˜"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢∆&V¬∞¢ñC¢6FVÊ6U6VÁ6˜$∆&V¿¢FWáC¢5G"Ç$Fˆ‚wBF˜V6ÇFÜW6R6WGFñÊw2ñbñ˜W"&ñ∂Rv˜&∑2&˜W&«í"ê¢fˆÁBÊ&ˆ∆C¢G'VP¢fˆÁBÊóF∆ñ3¢G'VP¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁv&ÊñÊr¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬Â&VBê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6FVÊ6U6VÁ6˜$4&ñ∂TFV∆VvFP¢FWáC¢5G"Ç$6FVÊ6R6VÁ6˜"2&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5ˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5ˆ&ñ∂R“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¬“f«6S∞¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6FVÊ6U6VÁ6˜$5G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$6FVÊ6R6VÁ6˜"2G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¬“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S∞¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜W"WVó÷VÁBFˆW6Ó(	óBÜfR&«VWFˆ˜FÇ¬FÜW6R6WGFñÊw2∆∆˜rñ˜RFÚW6R6FVÊ6R6VÁ6˜"6ÚóBvñ∆¬v˜&≤vóFÇ¢2&ñ∂R˜"G&VF÷ñ∆¬‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢∆&V¬∞¢ñC¢∆&Vƒ6FVÊ6U6VÁ6˜$Ê÷P¢FWáC¢5G"Ç$6FVÊ6R6VÁ6˜#¢"ê¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢'Bg&ˆ“FÜRFW67&óFñˆ‚&˜fRóB¬FÜRÊ÷Rˆbñ6∂W"&V∆˜p¢F˜FFñÊs¢vñÊF˜rÁVíÊ÷ˆFW&‚Úb¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢6FVÊ6U6VÁ6˜$Ê÷UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤6FVÊ6U6VÁ6˜$Ê÷UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆ¥6FVÊ6U6VÁ6˜$Ê÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢6FVÊ6U6VÁ6˜$Ê÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆÊ÷R“7G&ó'76íÜ6FVÊ6U6VÁ6˜$Ê÷UFWáDfñV∆BÁf«VRì≤6FVÊ6U6VÁ6˜$Ê÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6Ñ6FVÊ6U6VÁ6˜$Ê÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6RFÜó26WGFñÊrFÚ6ˆÊÊV7B¢FÚñ˜W"6FVÊ6R6VÁ6˜"‚FVfV«Bó2Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&Vƒ6FVÊ6U7VVE&Fñ¢FWáC¢5G"Ç%vÜVV¬&FñÛ¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢6FVÊ6U7VVE&FñıFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%˜7VVE˜&Fñ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%˜7VVE˜&FñÚ“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥6FVÊ6U7VVE&Fñ¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢6FVÊ6U7VVE&FñıFWáDfñV∆BÁf∆ñBbb6FVÊ6U7VVE&FñıFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%˜7VVE˜&FñÚ“6FVÊ6U7VVE&FñıFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%vÜVV¬&FñÚó2FÜR◊V«Fó∆ñW"W6VB'í¢FÚ6∆7V∆FRñ˜W"7VVB&6VBˆ‚ñ˜W"6FVÊ6R‚f˜"WÜ◊∆R¬ñbñ˜RVÁFW"f˜"ñ˜W"vÜVV¬&FñÚÊBñ˜R&R&ñFñÊrB6FVÊ6Rˆb3¬¢vñ∆¬Fó7∆íñ˜W"7VVB23∂“ˆÇ‚FÜRFVfV«Bˆb„32ó26˜'&V7Bf˜"÷˜7B&ñ∂W2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢%&ˆwVRV6ÜÚ&ñ∂R ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&ˆwVUˆV6Üıˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&ˆwVUˆV6Üıˆ&ñ∂R“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆R7V6ñ¬vGFvR6∆7V∆Fñˆ‚f˜"&ˆwVRV6ÜÚ&ñ∂S¢’˜vGB“„c#33r¢˜rá'“¬2„sc"í≤3"„cCB‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$7W7Fˆ“542&W6ó7FÊ6RıvGBF&∆R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6U˜˜vW%˜F&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6U˜˜vW%˜F&∆R“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆R7W7Fˆ“∆ñÊV"&W6ó7FÊ6R˜vGBF&∆Rf˜"542&ñ∂W2‚¶˜&˜FÚ&ñ∂W2∂VWW6ñÊrFÜVó"FVFñ6FVB&W6ó7FÊ6R˜vW"&ˆfñ∆R‚&W6ó7FÊ6Ró26∆◊VBW6ñÊrFÜRWÜó7FñÊr÷ñ‚‚&W6ó7FÊ6RÊB÷Ç‚&W6ó7FÊ6R6WGFñÊw2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%&W6ó7FÊ6R∆WfV¬¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√FWáDfñV∆BÁf∆ñBbb764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û“764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√FWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%vGB¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢764&ñ∂T7W7Fˆ’vGCFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢764&ñ∂T7W7Fˆ’vGCFWáDfñV∆BÁf∆ñBbb764&ñ∂T7W7Fˆ’vGCFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ“764&ñ∂T7W7Fˆ’vGCFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%&W6ó7FÊ6R∆WfV¬#¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√%FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û"“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√%FWáDfñV∆BÁf∆ñBbb764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜&W6ó7FÊ6Uˆ∆WfV≈Û"“764&ñ∂T7W7Fˆ’&W6ó7FÊ6T∆WfV√%FWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%vGB#¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢764&ñ∂T7W7Fˆ’vGC%FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ"“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢764&ñ∂T7W7Fˆ’vGC%FWáDfñV∆BÁf∆ñBbb764&ñ∂T7W7Fˆ’vGC%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê766&ñ∂Uˆ7W7Fˆ’˜vGEÛ"“764&ñ∂T7W7Fˆ’vGC%FWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%¢vñ∆¬'Vñ∆B∆ñÊV"WVFñˆ‚g&ˆ“FÜRGvÚ&W6ó7FÊ6R˜vGBˆñÁG2ÊB6∆◊FÜRVffV7FófR&W6ó7FÊ6RW6ñÊrFÜRWÜó7FñÊr÷ñ‚‚&W6ó7FÊ6RÊB÷Ç‚&W6ó7FÊ6R6WGFñÊw2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢7VVE6VÁ6˜$˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç%7VVB6VÁ6˜"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢7VVE6VÁ6˜$4&ñ∂TFV∆VvFP¢FWáC¢5G"Ç%7VVB6VÁ6˜"2&ñ∂R"ê¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6∆ñ6∂VBÇì≤–¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂R“6ÜV6∂VC∞¢ñbÜ6ÜV6∂VBí∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S∞¢6WGFñÊw2Ê6FVÊ6U˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¬“f«6S∞¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S∞¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¬“f«6S∞¢–¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢–¢–¢∆&V¬∞¢FWáC¢5G"Ç%W6RvÜVV¬7VVB2FÜR&ñ÷'í&ñ∂R7VVBÊBW7Fñ÷FRvGG2g&ˆ“óB‚6W&FR6FVÊ6R6VÁ6˜"6‚&V÷ñ‚6ˆÊÊV7FVB2‚66W76˜'í‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢∆&V¬∞¢ñC¢∆&V≈7VVE6VÁ6˜$Ê÷P¢FWáC¢5G"Ç%7VVB6VÁ6˜#¢"ê¢F˜FFñÊs¢vñÊF˜rÁVíÊ÷ˆFW&‚Úb¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢7VVE6VÁ6˜$Ê÷UFWáDfñV∆@¢66W76ñ&∆RÊÊ÷S¢∆&V≈7VVE6VÁ6˜$Ê÷RÁFWáB≤""≤Fó7∆ïFWá@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆµ7VVE6VÁ6˜$Ê÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢7VVE6VÁ6˜$Ê÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢∞¢6WGFñÊw2Á7VVE˜6VÁ6˜%ˆÊ÷R“7G&ó'76íá7VVE6VÁ6˜$Ê÷UFWáDfñV∆BÁf«VRì∞¢7VVE6VÁ6˜$Ê÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì∞¢vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∞¢Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì∞¢–¢–¢–¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6Ö7VVE6VÁ6˜$Ê÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–¢∆&V¬∞¢FWáC¢5G"Ç%6V∆V7BFÜR&«VWFˆ˜FÇ5427VVB6VÁ6˜"÷˜VÁFVBˆ‚FÜRvÜVV¬‚FÜRvÜVV¬6ó&7V÷fW&VÊ6Ró2F∂V‚g&ˆ“FÜRvV"6WGFñÊw2‚FÜRvGBf«VRó2‚W7Fñ÷FRÊB6Ü˜V∆B&Rf∆ñFFVBˆ‚FÜRG&ñÊW"‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢˜vW%6VÁ6˜$˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç%˜vW"6VÁ6˜"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢˜vW%6VÁ6˜$4&ñ∂TFV∆VvFP¢FWáC¢5G"Ç%˜vW"6VÁ6˜"2&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5ˆ&ñ∂P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5ˆ&ñ∂R“6ÜV6∂VC≤ñbÜ6ÜV6∂VBí6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜W"&ñ∂RFˆW6Ó(	óBÜfR&«VWFˆ˜FÇ¬FÜó26WGFñÊr∆∆˜w2ñ˜RFÚW6R˜vW"÷WFW"VF¬6VÁ6˜"6Úñ˜W"&ñ∂Rvñ∆¬v˜&≤vóFÇ¢‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢˜vW%6VÁ6˜$5G&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç%˜vW"6VÁ6˜"2G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ5˜G&VF÷ñ∆¬“6ÜV6∂VC≤ñbÜ6ÜV6∂VBí6WGFñÊw2Á7VVE˜6VÁ6˜%ˆ5ˆ&ñ∂R“f«6S≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜W"G&VF÷ñ∆¬FˆW6Ó(	óBÜfR&«VWFˆ˜FÇ¬FÜó26WGFñÊr∆∆˜w2ñ˜RFÚW6R7G'ñFR6VÁ6˜"Ü˜"6ñ÷ñ∆"í6Úñ˜W"G&VF÷ñ∆¬vñ∆¬v˜&≤vóFÇ¢‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢˜vW%6VÁ6˜%'V‰6FVÊ6TF˜V&∆TFV∆VvFP¢FWáC¢5G"Ç$F˜V&∆ñÊr6FVÊ6Rf˜"'V‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á˜w%˜6VÁ6˜%˜'VÊÊñÊuˆ6FVÊ6UˆF˜V&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á˜w%˜6VÁ6˜%˜'VÊÊñÊuˆ6FVÊ6UˆF˜V&∆R“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6ˆ÷R˜vW"6VÁ6˜'26VÊB6FVÊ6RFófñFVB'í"‚FÜó26WGFñÊrvñ∆¬fóÇFÜó2&VÜfñ˜"‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢˜vW%6VÁ6˜%'V‰6FVÊ6TÜ∆e7G&fFV∆VvFP¢FWáC¢5G"Ç$Ü∆b6FVÊ6Rˆ‚7G&f"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á˜w%˜6VÁ6˜%˜'VÊÊñÊuˆ6FVÊ6UˆÜ∆eˆˆÂ˜7G&f¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á˜w%˜6VÁ6˜%˜'VÊÊñÊuˆ6FVÊ6UˆÜ∆eˆˆÂ˜7G&f“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$FófñFRFÜR6FVÊ6R6VÁBFÚ7G&f'í"‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6R7VVBg&ˆ“FÜR˜vW"6VÁ6˜""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G'ñE˜7VVEˆñÁ7FVE˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G'ñE˜7VVEˆñÁ7FVE˜G&VF÷ñ∆¬“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RÜfR&«VWFˆ˜FÇG&VF÷ñ∆¬ÊB«6Ú7G'ñBFWfñ6R6ˆÊÊV7FVBFÚ¢ÊBñ˜RvÁBFÚW6RFÜR7VVBg&ˆ“FÜR7G'ñBñÁ7FVBˆbFÜR7VVBˆbFÜRG&VF÷ñ∆¬¬VÊ&∆RFÜó2‚FVfV«C¢Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%'VÊ‚ı7G'ñB6∆˜6VB÷∆ˆ˜G&VF÷ñ∆¬7VVB6˜'&V7Fñˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁG&VF÷ñ∆≈˜'VÊÂˆ6∆˜6VEˆ∆ˆ˜ ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÁG&VF÷ñ∆≈˜'VÊÂˆ6∆˜6VEˆ∆ˆ˜“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$WáW&ñ÷VÁF√¢w&GV∆«í6˜'&V7B¢÷6ˆÁG&ˆ∆∆VBG&VF÷ñ∆¬7VVBW6ñÊr'VÊ‚ı7G'ñBfVVF&6≤¬vÜV‚FÜRG&ófW"&˜fñFW2ñÊFWVÊFVÁB÷6ÜñÊR7VVB÷V7W&V÷VÁG2‚&WVó&W2uW6R7VVBg&ˆ“FÜR˜vW"6VÁ6˜"r‚Fó6&∆VB'íFVfV«B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢∆&V¬∞¢FWáC¢5G"Ç%˜vW"6VÁ6˜"7VVB6˜'&V7Fñˆ‚Fá&W6Üˆ∆BÇRì¢"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢˜vW%6VÁ6˜%7VVD6˜'&V7FñˆÂFá&W6Üˆ∆EFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆ6˜'&V7FñˆÂ˜Fá&W6Üˆ∆@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜vW%6VÁ6˜%7VVD6˜'&V7FñˆÂFá&W6Üˆ∆EFWáDfñV∆BÁf∆ñBbb˜vW%6VÁ6˜%7VVD6˜'&V7FñˆÂFá&W6Üˆ∆EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆ6˜'&V7FñˆÂ˜Fá&W6Üˆ∆B“˜vW%6VÁ6˜%7VVD6˜'&V7FñˆÂFá&W6Üˆ∆EFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$÷Üñ◊V“∆∆˜vVBFñffW&VÊ6R&WGvVV‚˜vW"6VÁ6˜"7VVBÊBG&VF÷ñ∆¬7VVB&Vf˜&R¢7F˜2«ññÊrFÜR&V∆FófR6˜'&V7Fñˆ‚‚FVfV«C¢#R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6RñÊ6∆ñÊFñˆ‚g&ˆ“FÜR˜vW"6VÁ6˜""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G'ñEˆñÊ6∆ñÊFñˆÂˆñÁ7FVE˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G'ñEˆñÊ6∆ñÊFñˆÂˆñÁ7FVE˜G&VF÷ñ∆¬“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RÜfR&«VWFˆ˜FÇG&VF÷ñ∆¬ÊB«6Ú'VÊ‚FWfñ6R6ˆÊÊV7FVBFÚ¢ÊBñ˜RvÁBFÚW6RFÜRñÊ6∆ñÊFñˆ‚g&ˆ“FÜR%T‰‚ñÁ7FVBˆbFÜRñÊ6∆ñÊFñˆ‚ˆbFÜRG&VF÷ñ∆¬¬VÊ&∆RFÜó2‚FVfV«C¢Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6R6FVÊ6Rg&ˆ“FÜR˜vW"6VÁ6˜""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ6FVÊ6UˆñÁ7FVE˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆ6FVÊ6UˆñÁ7FVE˜G&VF÷ñ∆¬“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RÜfR&«VWFˆ˜FÇG&VF÷ñ∆¬ÊB«6Ú˜vW"6VÁ6˜"Ü∆ñ∂R7G'ñBí6ˆÊÊV7FVBFÚ¢ÊBñ˜RvÁBFÚW6RFÜR6FVÊ6Rg&ˆ“FÜR˜vW"6VÁ6˜"ñÁ7FVBˆbFÜR6FVÊ6RˆbFÜRG&VF÷ñ∆¬¬VÊ&∆RFÜó2‚FÜó2ó2W6VgV¬vÜV‚FÜRG&VF÷ñ∆¬6FVÊ6R6VÁ6˜"ó2VÁ&V∆ñ&∆RB∆˜r7VVG2áv∆∂ñÊrˆ¶ˆvvñÊrí‚FVfV«C¢Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$FBñÊ6∆ñÊFñˆ‚vñ‚f7F˜"FÚFÜR˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7G'ñEˆFEˆñÊ6∆ñÊFñˆÂˆvñ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á7G'ñEˆFEˆñÊ6∆ñÊFñˆÂˆvñ‚“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RÜfR&«VWFˆ˜FÇG&VF÷ñ∆¬ÊB«6Ú7G'ñBFWfñ6R6ˆÊÊV7FVBFÚ¢¬'íFVfV«B7G'ñB6‚wBvWBFÜRñÊ6∆ñÊFñˆ‚g&ˆ“FÜRG&VF÷ñ∆¬‚VÊ&∆ñÊrFÜó2ÊB¢vñ∆¬FB‚ñÊ6∆ñÊFñˆ‚vñ‚FÚFÜR˜vW"&VBg&ˆ“FÜR7G'ñB‚FVfV«C¢Fó6&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢∆&V¬∞¢FWáC¢5G"Ç%˜vW"6VÁ6˜"7VVBÙñÊ6∆ñÊR6ˆVffñ6ñVÁB¢"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfdFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆñÊ6∆ñÊFñˆÂˆ6ˆVfeˆ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfdFWáDfñV∆BÁf∆ñBbb˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfdFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆñÊ6∆ñÊFñˆÂˆ6ˆVfeˆ“˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfdFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%˜vW"6VÁ6˜"7VVBÙñÊ6∆ñÊR6ˆVffñ6ñVÁB#¢"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfd%FWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆñÊ6∆ñÊFñˆÂˆ6ˆVfeˆ ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfd%FWáDfñV∆BÁf∆ñBbb˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfd%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%˜7VVEˆñÊ6∆ñÊFñˆÂˆ6ˆVfeˆ"“˜vW%6VÁ6˜%7VVDñÊ6∆ñÊFñˆ‰6ˆVfd%FWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$7W7Fˆ“6ˆVffñ6ñVÁG2f˜"˜vW"6VÁ6˜"ñÊ6∆ñÊFñˆ‚6∆7V∆Fñˆ‚W6ñÊrf˜&◊V∆¢gvGG2“Ñ≤"9r7VVBí9rñÊ6∆ñÊFñˆ‚Â∆Â∆‰f˜"7G'ñB6VÁ6˜'2W6S¢“”„ìb¬"“„35∆Â∆‰WÜ◊∆W2vóFÇFÜW6Rf«VW3•∆Ó(
"Ç∂“ˆÇ¬RñÊ6∆ñÊS¢Ç”„ìb≤„3<9sÇí9r“ìurFFVE∆Ó(
"∂“ˆÇ¬RñÊ6∆ñÊS¢Ç”„ìb≤„3<9sí9r“3urFFVE∆Â∆‰ñb&˜FÇÊB"&R¬¢vñ∆¬W6RFÜRFVfV«Bf˜&◊V∆¢í„Ç9rvVñváB9rÜñÊ6∆ñÊFñˆ‚ÛíÂ∆Â∆‰FVfV«C¢“”„ìb¬"“„32"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢∆&V¬∞¢ñC¢∆&V≈˜vW%6VÁ6˜$Ê÷P¢FWáC¢5G"Ç%˜vW"6VÁ6˜#¢"ê¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢'Bg&ˆ“FÜRFW67&óFñˆ‚&˜fRóB¬FÜRÊ÷Rˆbñ6∂W"&V∆˜p¢F˜FFñÊs¢vñÊF˜rÁVíÊ÷ˆFW&‚Úb¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢˜vW%6VÁ6˜$Ê÷UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤˜vW%6VÁ6˜$Ê÷UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆµ˜vW%6VÁ6˜$Ê÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜vW%6VÁ6˜$Ê÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á˜vW%˜6VÁ6˜%ˆÊ÷R“7G&ó'76íá˜vW%6VÁ6˜$Ê÷UFWáDfñV∆BÁf«VRì≤˜vW%6VÁ6˜$Ê÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤6WGFñÊw2ÁG&VF÷ñ∆ƒFFˆñÁG2“"#≤6WGFñÊw2ÊW&tFFˆñÁG2“"#≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6Ö˜vW%6VÁ6˜$Ê÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆VfRˆ‚Fó6&∆VB˜"6V∆V7Bg&ˆ“∆ó7Bˆbf˜VÊB&«VWFˆ˜FÇFWfñ6W2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢V∆óFT66W6˜&ñW466˜&Fñˆ‡¢FóF∆S¢5G"Ç$V∆óF^(J"&ˆGV7G2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢V∆óFU&ó¶W$˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç$V∆óFR&ó¶W"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰&«VRê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÁF˜÷&vñ„¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚÇ¢ ¢ñC¢∆&VƒV∆óFU&ó¶W$Ê÷P¢FWáC¢$V∆óFR&ó¶W#¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢V∆óFU&ó¶W$Ê÷UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2ÊV∆óFU˜&ó¶W%ˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤V∆óFU&ó¶W$Ê÷UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆ¥V∆óFU&ó¶W$Ê÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFU&ó¶W$Ê÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊV∆óFU˜&ó¶W%ˆÊ÷R“7G&ó'76íÜV∆óFU&ó¶W$Ê÷UFWáDfñV∆BÁf«VRì≤V∆óFU&ó¶W$Ê÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6ÑV∆óFU&ó¶W$Ê÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒV∆óFU&ó¶W$vñ‡¢FWáC¢5G"Ç$Fñffñ7V«GíÙvñ„¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢V∆óFU&ó¶W$vñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2ÊV∆óFU˜&ó¶W%ˆvñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÊV∆óFU˜&ó¶W%ˆvñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥V∆óFU&ó¶W$vñ‰'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFU&ó¶W$vñÂFWáDfñV∆BÁf∆ñBbbV∆óFU&ó¶W$vñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊV∆óFU˜&ó¶W%ˆvñ‚“V∆óFU&ó¶W$vñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢“ ¢“ ¢–¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢V∆óFU7FW'¶ı6÷'D˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç$V∆óFR7FW'¶Ú6÷'B˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰&«VRê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÁF˜÷&vñ„¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚÇ¢ ¢ñC¢∆&VƒV∆óFU7FW'¶ı6÷'DÊ÷P¢FWáC¢$V∆óFR7FW'¶Ú6÷'C¢ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢V∆óFU7FW'¶ı6÷'DÊ÷UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2ÊV∆óFU˜7FW'¶ı˜6÷'EˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤V∆óFU7FW'¶ı6÷'DÊ÷UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆ¥V∆óFU7FW'¶ı6÷'DÊ÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFU7FW'¶ı6÷'DÊ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊV∆óFU˜7FW'¶ı˜6÷'EˆÊ÷R“7G&ó'76íÜV∆óFU7FW'¶ı6÷'DÊ÷UFWáDfñV∆BÁf«VRì≤V∆óFU7FW'¶ı6÷'DÊ÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6ÑV∆óFU7FW'¶ı6÷'DÊ÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢gF◊466W76˜'î˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç%6÷'E7ñ„&≤˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÁF˜÷&vñ„¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚÇ¢ ¢ñC¢∆&VƒeD’466W76˜'îÊ÷P¢FWáC¢5G"Ç%6÷'E7ñ„&≤FWfñ6S¢"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢FWfñ6T6ˆ÷&Ù&˜Ç∞¢ñC¢gF◊466W76˜'îÊ÷UFWáDfñV∆@¢∆&V«3¢á≤$Fó6&∆VB#¢5G"Ç$Fó6&∆VB"í“ê¢6fVEFWáC¢6WGFñÊw2ÊgF◊5ˆ66W76˜'ïˆÊ÷P¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤gF◊466W76˜'îÊ÷UFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢«îˆÂ6V∆V7C¢f«6P¢ñC¢ˆ¥eD’466W76˜'îÊ÷T'WGFˆ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢gF◊466W76˜'îÊ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊgF◊5ˆ66W76˜'ïˆÊ÷R“7G&ó'76íÜgF◊466W76˜'îÊ÷UFWáDfñV∆BÁf«VRì≤gF◊466W76˜'îÊ÷UFWáDfñV∆BÁ6Ü˜u6fVBÇì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢Vî'WGFˆ‚∞¢ñC¢&Vg&W6ÑeD’466W76˜'îÊ÷T'WGFˆ‡¢w&5FWáC¢G'VP¢FWáC¢5G"Ç%&Vg&W6ÇFWfñ6W2∆ó7B"ê¢∆ñ˜WBÊ÷Üñ◊V’vñGFÉ¢vñÊF˜rÁVíÊ÷ˆFW&‚Ú&VÁBÁvñGFÇ¢ÁV÷&W"Âı4ïDïdUÙî‰dî‰ïEê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢&Vg&W6Öˆ&«VWFˆ˜FÖˆFWfñ6W5ˆ6∆ñ6∂VBÇì∞¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢73&µV∆˜Fˆ‰FV∆VvFP¢FWáC¢5G"Ç%V∆˜Fˆ‚&ñ∂R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á73&µ˜V∆˜Fˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜V∆˜Fˆ‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$µ6ÜñgE7FW ¢FWáC¢5G"Ç%6ÜñgB7FW"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ6ÜñgE7FWFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ6ÜñgE7FW ¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ6ÜñgE7FWFWáDfñV∆BÁf∆ñBbb73&µ6ÜñgE7FWFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW“73&µ6ÜñgE7FWFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$¥÷Ö&W6ó7FÊ6P¢FWáC¢5G"Ç$÷Ç&W6ó7FÊ6R"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&¥÷Ö&W6ó7FÊ6UFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µˆ÷Ö˜&W6ó7FÊ6P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Á73&µˆ÷Ö˜&W6ó7FÊ6R“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&¥÷Ö&W6ó7FÊ6P¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&¥÷Ö&W6ó7FÊ6UFWáDfñV∆BÁf∆ñBbb73&¥÷Ö&W6ó7FÊ6UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µˆ÷Ö˜&W6ó7FÊ6R“73&¥÷Ö&W6ó7FÊ6UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$¥÷ñÂ&W6ó7FÊ6P¢FWáC¢5G"Ç$÷ñ‚&W6ó7FÊ6R"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&¥÷ñÂ&W6ó7FÊ6UFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µˆ÷ñÂ˜&W6ó7FÊ6P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2Á73&µˆ÷ñÂ˜&W6ó7FÊ6R“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&¥÷ñÂ&W6ó7FÊ6P¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&¥÷ñÂ&W6ó7FÊ6UFWáDfñV∆BÁf∆ñBbb73&¥÷ñÂ&W6ó7FÊ6UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µˆ÷ñÂ˜&W6ó7FÊ6R“73&¥÷ñÂ&W6ó7FÊ6UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢gF◊466W76˜'îGfÊ6VD˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç$GfÊ6VB6÷'E7ñ„&≤6∆ñ'&Fñˆ‚"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰&«VRê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$µ&W6ó7FÊ6U6◊∆S¢FWáC¢5G"Ç%&W6ó7FÊ6R6◊∆R"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ&W6ó7FÊ6U6◊∆SFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ&W6ó7FÊ6U6◊∆S¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ&W6ó7FÊ6U6◊∆SFWáDfñV∆BÁf∆ñBbb73&µ&W6ó7FÊ6U6◊∆SFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ“73&µ&W6ó7FÊ6U6◊∆SFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢∆&V¬∞¢ñC¢∆&V≈53$µ6ÜñgE7FW6◊∆S¢FWáC¢5G"Ç%6ÜñgB7FW6◊∆R"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ6ÜñgE7FW6◊∆SFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ6ÜñgE7FW6◊∆S¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ6ÜñgE7FW6◊∆SFWáDfñV∆BÁf∆ñBbb73&µ6ÜñgE7FW6◊∆SFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ“73&µ6ÜñgE7FW6◊∆SFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$µ&W6ó7FÊ6U6◊∆S ¢FWáC¢5G"Ç%&W6ó7FÊ6R6◊∆R""ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ&W6ó7FÊ6U6◊∆S%FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ"“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ&W6ó7FÊ6U6◊∆S ¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ&W6ó7FÊ6U6◊∆S%FWáDfñV∆BÁf∆ñBbb73&µ&W6ó7FÊ6U6◊∆S%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ"“73&µ&W6ó7FÊ6U6◊∆S%FWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢∆&V¬∞¢ñC¢∆&V≈53$µ6ÜñgE7FW6◊∆S ¢FWáC¢5G"Ç%6ÜñgB7FW6◊∆R""ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ6ÜñgE7FW6◊∆S%FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ"“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ6ÜñgE7FW6◊∆S ¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ6ÜñgE7FW6◊∆S%FWáDfñV∆BÁf∆ñBbb73&µ6ÜñgE7FW6◊∆S%FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ"“73&µ6ÜñgE7FW6◊∆S%FWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$µ&W6ó7FÊ6U6◊∆S0¢FWáC¢5G"Ç%&W6ó7FÊ6R6◊∆R2"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ&W6ó7FÊ6U6◊∆S5FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ0¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ2“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ&W6ó7FÊ6U6◊∆S0¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ&W6ó7FÊ6U6◊∆S5FWáDfñV∆BÁf∆ñBbb73&µ&W6ó7FÊ6U6◊∆S5FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ2“73&µ&W6ó7FÊ6U6◊∆S5FWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢∆&V¬∞¢ñC¢∆&V≈53$µ6ÜñgE7FW6◊∆S0¢FWáC¢5G"Ç%6ÜñgB7FW6◊∆R2"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ6ÜñgE7FW6◊∆S5FWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ0¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ2“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ6ÜñgE7FW6◊∆S0¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ6ÜñgE7FW6◊∆S5FWáDfñV∆BÁf∆ñBbb73&µ6ÜñgE7FW6◊∆S5FWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ2“73&µ6ÜñgE7FW6◊∆S5FWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈53$µ&W6ó7FÊ6U6◊∆S@¢FWáC¢5G"Ç%&W6ó7FÊ6R6◊∆RB"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ&W6ó7FÊ6U6◊∆SEFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛ@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛB“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ&W6ó7FÊ6U6◊∆S@¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ&W6ó7FÊ6U6◊∆SEFWáDfñV∆BÁf∆ñBbb73&µ&W6ó7FÊ6U6◊∆SEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜&W6ó7FÊ6U˜6◊∆UÛB“73&µ&W6ó7FÊ6U6◊∆SEFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢∆&V¬∞¢ñC¢∆&V≈53$µ6ÜñgE7FW6◊∆S@¢FWáC¢5G"Ç%6ÜñgB7FW6◊∆RB"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢73&µ6ÜñgE7FW6◊∆SEFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛ@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛB“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµ53&µ6ÜñgE7FW6◊∆S@¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢73&µ6ÜñgE7FW6◊∆SEFWáDfñV∆BÁf∆ñBbb73&µ6ÜñgE7FW6◊∆SEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á73&µ˜6ÜñgE˜7FW˜6◊∆UÛB“73&µ6ÜñgE7FW6◊∆SEFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢fóF÷WG&ñf‰fóD˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç$fóF÷WG&ñfóFfÓ(J"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fóF÷WG&ñf‰fóDFV∆VvFP¢FWáC¢5G"Ç$VÊ&∆R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒfóF÷WG&ñf‰fóD÷ˆFP¢FWáC¢5G"Ç$÷ˆFS¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢f«VT6ˆ÷&Ù&˜Ç∞¢ñC¢fóF÷WG&ñf‰fóD÷ˆFUFWáDfñV∆@¢÷ˆFV√¢≤$ÜV'B"¬%˜vW""¬$÷ÁV¬"–¢∆&V«3¢á≤$ÜV'B#¢5G"Ç$ÜV'B"í¬%˜vW"#¢5G"Ç%˜vW""í¬$÷ÁV¬#¢5G"Ç$÷ÁV¬"í“ê¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤fóF÷WG&ñf‰fóD÷ˆFUFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥fóF÷WG&ñf‰fóD÷ˆFUFWáDfñV∆@¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fóF÷WG&ñf‰fóD÷ˆFUFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFR“fóF÷WG&ñf‰fóD÷ˆFUFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒfóF÷WG&ñf‰fóD÷ñ‡¢FWáC¢5G"Ç$÷ñ‚‚f«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fóF÷WG&ñf‰fóD÷ñÂFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥fóF÷WG&ñf‰fóD÷ñ‡¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fóF÷WG&ñf‰fóD÷ñÂFWáDfñV∆BÁf∆ñBbbfóF÷WG&ñf‰fóD÷ñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“fóF÷WG&ñf‰fóD÷ñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒfóF÷WG&ñf‰fóD÷Ä¢FWáC¢5G"Ç$÷Çf«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fóF÷WG&ñf‰fóD÷ÖFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥fóF÷WG&ñf‰fóD÷Ä¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fóF÷WG&ñf‰fóD÷ÖFWáDfñV∆BÁf∆ñBbbfóF÷WG&ñf‰fóD÷ÖFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“fóF÷WG&ñf‰fóD÷ÖFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%vÜˆÚ∂ñ6∑"ÜVEvñÊB˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$VÊ&∆R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷ˆFS¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢f«VT6ˆ÷&Ù&˜Ç∞¢ñC¢ÜVEvñÊD÷ˆFUFWáDfñV∆@¢÷ˆFV√¢≤$ÜV'B"¬%˜vW""¬$÷ÁV¬"–¢∆&V«3¢á≤$ÜV'B#¢5G"Ç$ÜV'B"í¬%˜vW"#¢5G"Ç%˜vW""í¬$÷ÁV¬#¢5G"Ç$÷ÁV¬"í“ê¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤ÜVEvñÊD÷ˆFUFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ÜVEvñÊD÷ˆFUFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFR“ÜVEvñÊD÷ˆFUFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷ñ‚‚f«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢ÜVEvñÊD÷ñÂFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ÜVEvñÊD÷ñÂFWáDfñV∆BÁf∆ñBbbÜVEvñÊD÷ñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“ÜVEvñÊD÷ñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷Çf«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢ÜVEvñÊD÷ÖFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ÜVEvñÊD÷ÖFWáDfñV∆BÁf∆ñBbbÜVEvñÊD÷ÖFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“ÜVEvñÊD÷ÖFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç$V∆óFR&ñ˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$VÊ&∆R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆVÊ&∆R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷ˆFS¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢f«VT6ˆ÷&Ù&˜Ç∞¢ñC¢V∆óFT&ñ÷ˆFUFWáDfñV∆@¢÷ˆFV√¢≤$ÜV'B"¬%˜vW""¬$÷ÁV¬"–¢∆&V«3¢á≤$ÜV'B#¢5G"Ç$ÜV'B"í¬%˜vW"#¢5G"Ç%˜vW""í¬$÷ÁV¬#¢5G"Ç$÷ÁV¬"í“ê¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤V∆óFT&ñ÷ˆFUFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢–†¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFT&ñ÷ˆFUFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ˆFR“V∆óFT&ñ÷ˆFUFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷ñ‚‚f«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢V∆óFT&ñ÷ñÂFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‡¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFT&ñ÷ñÂFWáDfñV∆BÁf∆ñBbbV∆óFT&ñ÷ñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷ñ‚“V∆óFT&ñ÷ñÂFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$÷Çf«VRÉ”ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢V∆óFT&ñ÷ÖFWáDfñV∆@¢÷ñÊñ◊V”¢ ¢÷Üñ◊V”¢ ¢6fVEFWáC¢6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ä¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢V∆óFT&ñ÷ÖFWáDfñV∆BÁf∆ñBbbV∆óFT&ñ÷ÖFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊfóF÷WG&ñˆfÊfóEˆ÷Ç“V∆óFT&ñ÷ÖFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢Ú†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%5$“FWfñ6W2˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%5$“Ö2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á7&’ˆá5ˆ6ˆÁG&ˆ∆∆W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á7&’ˆá5ˆ6ˆÁG&ˆ∆∆W"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6RóBFÚ6ÜÊvRFÜRvV'2ˆ‚¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢“¢†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%6Üñ÷ÊÚFì"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%6Üñ÷ÊÚFì"ÑB‘d≈íí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6Üñ÷ÊıˆFì%ˆ6ˆÁG&ˆ∆∆W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ÚÚBR„S¢F˜V&∆RFˆbFÜR67&VV‚&VFW"FˆW2Ê˜B&V6Çˆ‰6∆ñ6∂V@¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6WGFñÊw2Á6Üñ÷ÊıˆFì%ˆ6ˆÁG&ˆ∆∆W"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6Üñ÷ÊıˆFì%ˆ6ˆÁG&ˆ∆∆W"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6Rñ˜W"Fì"ÜˆˆB'WGFˆÁ2FÚ6ÜÊvRvV'2ˆ‚¢‚ñ‚R’ET$R&ˆ¶V7B¬76ñv‚ˆÊR'WGFˆ‚FÚB‘d≈í6ÉÜvV"WíÊBˆÊRFÚB‘d≈í6É"ÜvV"F˜v‚í¬FÜV‚6∆˜6RR’ET$R6ÚFÜRFW&ñ∆∆WW"ó2g&VRFÚ6ˆÊÊV7B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%7v6ÉÚ6É""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6Üñ÷ÊıˆFì%˜7v ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ÚÚBR„S¢F˜V&∆RFˆbFÜR67&VV‚&VFW"FˆW2Ê˜B&V6Çˆ‰6∆ñ6∂V@¢66W76ñ&∆RÊˆÂ&W747Fñˆ„¢≤Fˆvv∆RÇì≤6WGFñÊw2Á6Üñ÷ÊıˆFì%˜7v“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á6Üñ÷ÊıˆFì%˜7v“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$6É&V6ˆ÷W2vV"F˜v‚ÊB6É"vV"W‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%FÜñÊ∑&ñFW"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%FÜñÊ∑&ñFW"6ˆÁG&ˆ∆∆W""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁFÜñÊ∑&ñFW%ˆ6ˆÁG&ˆ∆∆W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁFÜñÊ∑&ñFW%ˆ6ˆÁG&ˆ∆∆W"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜñÊ∑&ñFW"e3#&V÷˜FR6ˆÁG&ˆ∆∆W"‚W6RóBFÚ6ÜÊvRvV'2ˆ‚¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç$5î5≈U2˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢$5î5≈U2$3"6ˆÁG&ˆ∆∆W" ¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê7ñ7«W5ˆ&3%ˆ6ˆÁG&ˆ∆∆W ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê7ñ7«W5ˆ&3%ˆ6ˆÁG&ˆ∆∆W"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$5î5≈U2$3"fó'GV¬6ÜñgFW"‚W6RóBFÚ6ÜÊvRvV'2ˆ‚¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢FóF∆S¢5G"Ç%ßvñgBFWfñ6W2˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ †¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%ßvñgB6∆ñ6≤"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgEˆ6∆ñ6∞¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgEˆ6∆ñ6≤“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6RóBFÚ6ÜÊvRFÜRvV'2ˆ‚¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6RßvñgB&ñváB6ˆÁG&ˆ∆∆W"ˆÊ«í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgE˜&ñváEˆ6ˆÁG&ˆ∆∆W%ˆˆÊ«ê¢VÊ&∆VC¢6WGFñÊw2ÁßvñgEˆ6∆ñ6∞¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgE˜&ñváEˆ6ˆÁG&ˆ∆∆W%ˆˆÊ«í“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$FˆW6‚wB&WVó&RßvñgBVÊ∆ˆ6≤‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%ßvñgB∆í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgE˜∆ê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgE˜∆í“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$«6Úf˜"V∆óFR7V&R‚W6RóBFÚ6ÜÊvRFÜRvV'2ˆ‚¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%ßvñgB∆ífñ'&Fñˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgE˜∆ï˜fñ'&Fñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgE˜∆ï˜fñ'&Fñˆ‚“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆Rfñ'&Fñˆ‚fVVF&6≤ˆ‚ßvñgB∆í6ˆÁG&ˆ∆∆W'2vÜV‚6ÜÊvñÊrvV'2‚FVfV«C¢VÊ&∆VB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$'WGFˆÁ2FV&˜VÊ6ñÊr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊvV'5˜fˆ«V÷UˆFV&˜VÊ6ñÊp¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊvV'5˜fˆ«V÷UˆFV&˜VÊ6ñÊr“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$FV&˜VÊ6RFÜR'WGFˆÁ2¬6Úñ˜Rvñ∆¬ˆÊ«í6VRvV"7FWWfV‚ñbñ˜R&R∂VW&W76ñÊrFÜR'WGFˆÁ2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%7v6ñFW2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁßvñgG∆ï˜7v ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁßvñgG∆ï˜7v“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%ñ˜R6‚7vFÜR∆VgBFÚFÜR&ñváB6ˆÁG&ˆ∆∆W"ÊBfñ6WfW'6‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%W6RßvñgB&FñÚf˜"vV'2ÑWáW&ñ÷VÁF¬í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊvV'5˜ßvñgE˜&Fñ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊvV'5˜ßvñgE˜&FñÚ“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6RFÜRßvñgBvV'2F&∆RñÁ7FVBˆbFÜR¢6∆76ñ2vV'2∆v˜&óFÜ“‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢∆&V¬∞¢FWáC¢5G"Ç$vV"6ˆÁG&ˆ«2"ê¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢7V&ÜVFW"ˆbFÜR6V7Fñˆ‚¬FóF∆R6÷∆¬B÷VFóV“ñ‚FÜR66VÁ@¢fˆÁBÁvVñváC¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚfˆÁB‰÷VFóV“¢fˆÁB‰&ˆ∆@¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÊfˆÁD∆&Vƒ∆&vR¢vñÊF˜rÊfˆÁEÇÖBÊ∆ñ6Fñˆ‚ÊfˆÁBÁóÜV≈6ó¶R≤"ê¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÊ66VÁB¢VÊ&∆VBÚ÷FW&ñ¬Êf˜&Vw&˜VÊB¢÷FW&ñ¬ÊÜñÁEFWáD6ˆ∆˜"ÚÚ6∆76ñ3¢2∆&V¬ˆbFÜR÷FW&ñ¬7Gñ∆P¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÁF˜÷&vñ„¢# ¢w&÷ˆFS¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚFWáBÂv˜&Ew&¢vñÊF˜rÊ∆&V≈w& ¢–†¢∆&V¬∞¢FWáC¢5G"Ç$76ñv‚V6Çáó6ñ6¬'WGFˆ‚FÚvV"W¬vV"F˜v‚˜"Fó6&∆VB‚∆ñW2&Vf˜&RFÜR7v6ñFW2˜Fñˆ‚&˜fR‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$∆VgB6ÜñgFW"WÑ≈3ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ«3¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ«3“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$∆VgB6ÜñgFW"F˜v‚Ñ≈3"ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ«3 ¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ«3"“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%&ñváB6ÜñgFW"WÖ%3ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜'3¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜'3“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%&ñváB6ÜñgFW"F˜v‚Ö%3"ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜'3 ¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜'3"“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$∆VgBFF∆RÖ§¬ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜FF∆Uˆ∆Vg@¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜FF∆Uˆ∆VgB“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%&ñváBFF∆RÖ•"ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜FF∆U˜&ñvá@¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜FF∆U˜&ñváB“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%˜vW"WÑƒ"ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ∆ ¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%ˆ∆"“7W'&VÁDñÊFWÄ¢–¢–†¢Vï6WGFñÊw5&˜r∞¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%&ñFRˆ‚Ö$"ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢÷ˆFV√¢∑5G"Ç$Fó6&∆VB"í¬5G"Ç$vV"W"í¬5G"Ç$vV"F˜v‚"ï–¢7W'&VÁDñÊFWÉ¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜& ¢ˆ‰7FófFVC¢6WGFñÊw2ÁßvñgG∆ïˆvV%˜&"“7W'&VÁDñÊFWÄ¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç%ˆˆ¬Fñ÷RÜ◊2ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞†êêêêêêêêêêêêêêêêêññC¢ßvñgDFWeˆ∆≈Fñ÷UFWáDfñV∆@†êêêêêêêêêêêêêêêêêñ÷ñÊñ◊V”¢†êêêêêêêêêêêêêêêêêñFV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí≤6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷R“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢ßvñgDFWeˆ∆≈Fñ÷UFWáDfñV∆BÁf∆ñBbbßvñgDFWeˆ∆≈Fñ÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áˆ∆≈ˆFWfñ6U˜Fñ÷R“ßvñgDFWeˆ∆≈Fñ÷UFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS∑–¢–¢–¢∆&V¬∞¢FWáC¢5G"Ç$FVfV«C¢#◊2‚∆˜vW"óBñbñ˜RvÁBFÚñ◊&˜fRFÜRvV"&V7FófóGí‚v&ÊñÊs¢∆˜vW&ñÊrFÜó2f«VRvñ∆¬6W6R÷˜&R˜vW"W6VBˆ‚FÜR¢FWfñ6R"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢“ ¢–¢–†¢ÊWuvTV∆V÷VÁB∞¢ñC¢∆&V≈EE56WGFñÊw0¢FóF∆S¢5G"Ç%EE2ÖFWáBFÚ7VV6Çí6WGFñÊw2	˘H¢"ê¢ñ6ˆ‰Ê÷S¢'&V6˜&E˜fˆñ6Uˆ˜fW" ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢'6WGFñÊw2◊GG2Á÷¬ ¢vU6WGFñÊw3¢6WGFñÊw0¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢÷466˜&Fñˆ‡¢FóF∆S¢5G"Ç$÷2	˘{Æ˚àÚ"ê¢ñ6ˆ‰Ê÷S¢&÷ ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢Ú˜vñGFÉ¢cC ¢ÚˆÊ6Ü˜'2ÁF˜¢63Ê&˜GFˆ–¢ÚˆÊ6Ü˜'2ÁF˜÷&vñ„¢ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢ñC¢∆&Vƒ÷5GóP¢FWáC¢5G"Ç$÷2GóS¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢Vî6ˆ÷&Ù&˜Ç∞¢ñC¢÷5GóUFWáDfñV∆@¢÷ˆFV√¢≤#$B"¬#4B"–¢6fVEFWáC¢6WGFñÊw2Ê÷5˜GóP¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰7FófFVC¢∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ&6ˆ÷&ˆ÷ˆFV¬7FófFVB"≤÷5GóUFWáDfñV∆BÊ7W'&VÁDñÊFWÇê¢Fó7∆ïFWáB“÷5GóUFWáDfñV∆BÊ7W'&VÁEf«VP¢–†¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥÷5GóP¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢÷5GóUFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê÷5˜GóR“÷5GóUFWáDfñV∆BÊFó7∆ïFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢wÑ∆ˆ˜FV∆VvFP¢FWáC¢5G"Ç$∆ˆ˜7F'B‘VÊB’7F'B"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊwÖˆ∆ˆ˜ ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÊwÖˆ∆ˆ˜“6ÜV6∂V@¢–¢–¢–†¢Ú†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢fñFVÙ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%fñFVÚ	¯ÍR"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢Ú˜vñGFÉ¢cC ¢ÚˆÊ6Ü˜'2ÁF˜¢63Ê&˜GFˆ–¢ÚˆÊ6Ü˜'2ÁF˜÷&vñ„¢ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&V≈fñFVıvñÊF˜p¢FWáC¢5G"Ç%vñÊF˜rFñ÷Rá6V2‚ì¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fñFVıvñÊF˜uFWáDfñV∆@¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2ÁfñFVı˜∆ñ&6µ˜vñÊF˜u˜0¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢6WGFñÊw2ÁfñFVı˜∆ñ&6µ˜vñÊF˜u˜2“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢ñC¢ˆµfñFVıvñÊF˜p¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fñFVıvñÊF˜uFWáDfñV∆BÁf∆ñBbbfñFVıvñÊF˜uFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2ÁfñFVı˜∆ñ&6µ˜vñÊF˜u˜2“fñFVıvñÊF˜uFWáDfñV∆BÁf«VP¢–¢–¢–¢“¢†¢ÚÚ7FFñ2ñ‚˜&FW"FÚÜÊF∆RFÜR66˜&Fñˆ‰6ÜV6¥V∆V÷VÁ@¢7FFñ466˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢WáW&ñ÷VÁFƒfVGW&T66˜&Fñˆ‡¢FóF∆S¢5G"Ç$WáW&ñ÷VÁF¬fVGW&W2"ê¢ñ6ˆ‰Ê÷S¢'66ñVÊ6R ¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢Ú˜vñGFÉ¢cC ¢ÚˆÊ6Ü˜'2ÁF˜¢63Ê&˜GFˆ–¢ÚˆÊ6Ü˜'2ÁF˜÷&vñ„¢ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ ¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢wñ‘÷ˆFTFV∆VvFP¢FWáC¢5G"Ç$wñ“÷ˆFR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êwñ’ˆ÷ˆFP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êwñ’ˆ÷ˆFR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%W6VgV¬ñ‚wñ◊2vóFÇ◊V«Fó∆R6ñ÷ñ∆"÷6ÜñÊW2‚vÜV‚VÊ&∆VB¬¢66Á2ÊV&'íWVó÷VÁBB7F'GWÊB6∑2ñ˜RvÜñ6ÇG&ñÊW"FÚW6R&Vf˜&R˜VÊñÊrÁí&«VWFˆ˜FÇ6ˆÊÊV7Fñˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&«VWFˆ˜FÖ&V∆ÜVDFV∆VvFP¢FWáC¢5G"Ç%&V∆ÜVB&«VWFˆ˜FÇf˜"÷BFWfñ6W2"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&«VWFˆ˜FÖ˜&V∆ÜV@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&«VWFˆ˜FÖ˜&V∆ÜVB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆VfRFÜó26WGFñÊrˆfbVÊ∆W72FÜR7W˜'B7Ffb6∑2ñ˜RFÚGW&‚óBˆ‚GW&ñÊrG&˜V&∆W6Üˆ˜FñÊr‚6‚ñ◊&˜fRFÜRÊG&ˆñB&«VWFˆ˜FÇ6ˆÊÊV7Fñˆ‚FÚßvñgB‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&«VWFˆ˜FÉ3‘ÜÊw4FV∆VvFP¢FWáC¢5G"Ç$&«VWFˆ˜FÇÜÊw2gFW"3“"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&«VWFˆ˜FÖÛ3’ˆÜÊw0¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&«VWFˆ˜FÖÛ3’ˆÜÊw2“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6÷R2(	≈&V∆ÜVB&«VWFˆ˜FÇf˜"÷BFWfñ6W>(	“‚∆VfRˆfbVÊ∆W72FÜR7W˜'B7Ffb6∑2ñ˜RFÚGW&‚óBˆ‚‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&GFW'ï6W'fñ6TFV∆VvFP¢FWáC¢5G"Ç%6ñ◊V∆FR&GFW'í6W'fñ6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&GFW'ï˜6W'fñ6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&GFW'ï˜6W'fñ6R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆VfRFÜó2ˆfbVÊ∆W72FÜR7W˜'B7Ffb6∑2ñ˜RFÚGW&‚óBˆ‚‚VÊ&∆W2ÊWr&«VWFˆ˜FÇ6W'fñ6R¬ñÊFñ6FñÊrFÜR&GFW'í∆WfV¬ˆbñ˜W"FWfñ6R‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢Ú†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢6W'fñ6T6ÜÊvVDFV∆VvFP¢FWáC¢5G"Ç%6W'fñ6R6ÜÊvVB6W'fñ6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á6W'fñ6Uˆ6ÜÊvV@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Á6W'fñ6Uˆ6ÜÊvVB“6ÜV6∂V@¢–¢¢¢66˜&Fñˆ‰6ÜV6¥V∆V÷VÁB∞¢ñC¢fó'GVƒFWfñ6T66˜&Fñˆ‡¢FóF∆S¢5G"Ç$VÊ&∆Rfó'GV¬FWfñ6R"ê¢∆ñÊ∂VD&ˆˆ≈6WGFñÊs¢'fó'GV≈ˆFWfñ6UˆVÊ&∆VB ¢6WGFñÊw3¢6WGFñÊw0¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢66˜&Fñˆ‰6ÜV6¥V∆V÷VÁB∞¢ñC¢fó'GVƒ&Wfñ6T&«VWFˆ˜FÑ66˜&Fñˆ‡¢FóF∆S¢5G"Ç%fó'GV¬FWfñ6R&«VWFˆ˜FÇ"ê¢∆ñÊ∂VD&ˆˆ≈6WGFñÊs¢'fó'GV≈ˆFWfñ6Uˆ&«VWFˆ˜FÇ ¢6WGFñÊw3¢6WGFñÊw0¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6TˆÊ«îÜV'DFV∆VvFP¢FWáC¢5G"Ç%fó'GV¬ÜV'BˆÊ«í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6UˆˆÊ«ñÜV'@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6UˆˆÊ«ñÜV'B“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$f˜&6W2¢FÚ6ˆ÷◊VÊñ6FRÙ‰≈íFÜRÜV'B&FR÷WG&ñ2FÚFÜó&B◊'Gí2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6TV6ÜV∆ˆ‰FV∆VvFP¢FWáC¢5G"Ç%fó'GV¬V6ÜV∆ˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6UˆV6ÜV∆ˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6UˆV6ÜV∆ˆ‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2¢FÚ6ˆ÷◊VÊñ6FRvóFÇFÜRV6ÜV∆ˆ‚‚FÜó26WGFñÊr6‚ˆÊ«í&RW6VBvóFÇîı2'VÊÊñÊr¢ÊBîı2'VÊÊñÊrFÜRV6ÜV∆ˆ‚‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6U&˜vW$FV∆VvFP¢FWáC¢5G"Ç%fó'GV¬&˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2¢FÚ6VÊB&˜vW"&«VWFˆ˜FÇ&ˆfñ∆RñÁ7FVBˆb&ñ∂R&ˆfñ∆RFÚFÜó&B'Gí2FÜB7W˜'B&˜vñÊrÜWÜ◊∆W3¢∂ñÊˆ÷ÊB&óDwñ“í‚FÜó26Ü˜V∆B&Rˆfbf˜"ßvñgB‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6U&˜vW%”TFV∆VvFP¢FWáC¢5G"Ç%fó'GV¬&˜vW"2”R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%˜”P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢fó6ñ&∆S¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%˜”R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%vÜV‚VÊ&∆VB¬FÜRfó'GV¬&˜vW"vñ∆¬W6RFÜR6ˆÊ6WC"”R&˜Fˆ6ˆ¬ñÁ7FVBˆbeD’2‚FÜó2&˜fñFW26ˆ◊Fñ&ñ∆óGívóFÇ2∆ñ∂R◊óvÜˆ˜6ÇFÜBˆÊ«í7W˜'B”R&˜vW'2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢fó6ñ&∆S¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW ¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢fó'GV≈&˜vW$˜FñˆÁ466˜&Fñˆ‡¢FóF∆S¢5G"Ç%&˜vW"˜FñˆÁ2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢fó6ñ&∆S¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$6FVÊ6Rvñ‚"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fó'GV≈&˜vW$6FVÊ6TvñÂFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆvñ‡¢66W76ñ&∆RÊÊ÷S¢5G"Ç$6FVÊ6Rvñ‚"í≤#¢"≤FWá@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢ñbáf∆ñBí≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆvñ‚“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fó'GV≈&˜vW$6FVÊ6TvñÂFWáDfñV∆BÁf∆ñBbbfó'GV≈&˜vW$6FVÊ6TvñÂFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆvñ‚“fó'GV≈&˜vW$6FVÊ6TvñÂFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$◊V«Fó∆ñW"∆ñVBˆÊ«íFÚFÜR7G&ˆ∂R&FR6VÁB'íFÜRfó'GV¬&˜vW"‚FVfV«Bó2„≤W6R„#RFÚ6ˆÁfW'B&ñ∂TU$r%“FÚFÜR&WVW7FVBUÖ"7G&ˆ∂R&FR‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$6FVÊ6Rˆfg6WB"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢fó'GV≈&˜vW$6FVÊ6Tˆfg6WEFWáDfñV∆@¢6ñvÊVC¢G'VP¢6fVEFWáC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆˆfg6W@¢66W76ñ&∆RÊÊ÷S¢5G"Ç$6FVÊ6Rˆfg6WB"í≤#¢"≤FWá@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢ñbáf∆ñBí≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆˆfg6WB“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢fó'GV≈&˜vW$6FVÊ6Tˆfg6WEFWáDfñV∆BÁf∆ñBbbfó'GV≈&˜vW$6FVÊ6Tˆfg6WEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜&˜vW%ˆ6FVÊ6Uˆˆfg6WB“fó'GV≈&˜vW$6FVÊ6Tˆfg6WEFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ˆfg6WBFFVBgFW"FÜRvñ‚‚FVfV«Bó2„‚¢w2ñÁFW&Ê¬6FVÊ6RFó7∆íÊBv˜&∂˜WB÷WG&ñ72&V÷ñ‚VÊ6ÜÊvVB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–††¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6Tf˜&6UG&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$f˜&6Rfó'GV¬G&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6Uˆf˜&6U˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6Uˆf˜&6U˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%vÜV‚VÊ&∆VB¬f˜&6W2¢FÚñ◊W'6ˆÊFRfó'GV¬G&VF÷ñ∆¬&Vv&F∆W72ˆbFÜR˜&ñvñÊ¬FWfñ6RGóR‚FÜó2∆∆˜w2ÁíFWfñ6RÜ&ñ∂R¬&˜vW"¬V∆∆óFñ6¬¬WF2‚íFÚV"2G&VF÷ñ∆¬FÚFÜó&B'Gí2‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒ&ñ∂Tf˜&6U&W6ó7FÊ6TFV∆VvFP¢FWáC¢5G"Ç%ßvñgBf˜&6R&W6ó7FÊ6R"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV∆&ñ∂Uˆf˜&6W&W6ó7FÊ6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢6WGFñÊw2Áfó'GV∆&ñ∂Uˆf˜&6W&W6ó7FÊ6R“6ÜV6∂V@¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2FÜó&B◊'Gí2FÚ6ÜÊvRFÜR&W6ó7FÊ6Rˆbñ˜W"WVó÷VÁB‚FVfV«Bó2ˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–††¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢&ñ∂U˜vW%6VÁ6˜$FV∆VvFP¢FWáC¢5G"Ç$&ñ∂R˜vW"6VÁ6˜""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê&ñ∂U˜˜vW%˜6VÁ6˜ ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê&ñ∂U˜˜vW%˜6VÁ6˜"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜó26ÜÊvW2FÜRfó'GV¬&«VWFˆ˜FÇ'&ñFvRg&ˆ“FÜR7FÊF&BeD’2FÚFÜR˜vW"6VÁ6˜"ñÁFW&f6R‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢fó'GVƒFWfñ6TñfóDFV∆VvFP¢FWáC¢5G"Ç%fó'GV¬îfóB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6Uˆñfó@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6UˆñfóB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2fó'GV¬&«VWFˆ˜FÇ'&ñFvRFÚFÜRîfóB‚FÜó26WGFñÊr&WVó&W2FÜBB∆V7BˆÊRFWfñ6R&RÊG&ˆñB‚f˜"WÜ◊∆R¬FÜó26WGFñÊrFˆW2‰ıBv˜&≤vóFÇ¢ˆ‚îı2ÊBîfóBFÚîı2¬'WBDÙU2v˜&≤vóFÇ¢ˆ‚îı2ÊBîfóBFÚÊG&ˆñB‚ˆ‚ÊG&ˆñB&V÷V÷&W"FÚ&VÊ÷Rñ˜W"FWfñ6RñÁFÚïÙT¬ñÁFÚFÜRÊG&ˆñB6WGFñÊw2ÊB&V&ˆ˜Bñ˜W"FWfñ6R‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢Vï7vóF6ÑFV∆VvFR∞¢ÚÚˆ‚îı2FÜRFóF∆Rˆb7vóF6Ç∂WBFÜR6ó¶RˆbFÜR7Gñ∆RvÜñ∆RFÜRFWáB&˜VÊBóBw&Ws¢vóFÇ6ó¶R˜FÜW"FÜ‚RóBF∂W2FÜRˆÊRˆbFÜRvñÊF˜rfˆÁ@¢ÚÚÜñ‚FÜR÷ˆFW&‚∆ˆˆ≤FÜR&ˆGí∆&vRˆbFÜR&˜w2¬2FÜR&˜w2ˆbFñ∆W2˜FñˆÁ2ê¢&ñÊFñÊrˆ‚fˆÁBÁóÜV≈6ó¶R≤vÜV„¢vñÊF˜rÁ66∆VDfˆÁEÇ‚≤f«VS¢vñÊF˜rÁ&˜u66∆VEÉ≤&W7F˜&T÷ˆFS¢&ñÊFñÊrÂ&W7F˜&T&ñÊFñÊt˜%f«VR–¢FWáC¢5G"Ç%fó'GV¬F7Ç"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜F7Ä¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Áfó'GV≈ˆFWfñ6U˜F7Ç“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2fó'GV¬&«VWFˆ˜FÇ'&ñFvRFÚFÜRF7Ç‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÊfˆÁDÜñÁB¢vñÊF˜rÊfˆÁEÇÉíê¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–¢66˜&Fñˆ‰6ÜV6¥V∆V÷VÁB∞¢ñC¢Fó&6ˆ‰66˜&Fñˆ‡¢FóF∆S¢5G"Ç%vÜˆÚFó&V7B6ˆÊÊV7B"ê¢∆ñÊ∂VD&ˆˆ≈6WGFñÊs¢&Fó&6ˆÂ˜ñW2 ¢6WGFñÊw3¢6WGFñÊw0¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢vÜˆı$uDFó&6ˆ‰FV∆VvFP¢FWáC¢5G"Ç$◊ïvÜˆ˜6Ç6ˆ◊Fñ&ñ∆óGí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÁvÜˆı˜&wEˆFó&6ˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÁvÜˆı˜&wEˆFó&6ˆ‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÊ&∆W2FÜR6ˆ◊Fñ&ñ∆óGíˆbFÜRvÜˆÚ¥î4µ"&˜Fˆ6ˆ¬FÚ◊ïvÜˆ˜6Ç‚∆VfRFÜR◊ïvÜˆ˜6Ç6ˆ◊Fñ&ñ∆óGíFó6&∆VBñ‚˜&FW"FÚW6RßvñgB‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$îC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢Fó&6ˆ‰ñEFWáDfñV∆@¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2ÊFó&6ˆÂˆñ@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2ÊFó&6ˆÂˆñB“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fó&6ˆ‰ñEFWáDfñV∆BÁf∆ñBbbFó&6ˆ‰ñEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFó&6ˆÂˆñB“Fó&6ˆ‰ñEFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜RÜfR◊V«Fó∆R¢ñÁ7FÊ6W2¬ñ˜R6‚6ÜÊvRFÜRñBˆbFÜRfó'GV¬vÜˆÚFWfñ6R‚FVfV«C¢"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢ñC¢∆&VƒFó&6ˆÂ6W'fW%˜'@¢FWáC¢5G"Ç%6W'fW"˜'C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢Fó&6ˆÂ6W'fW%˜'EFWáDfñV∆@¢÷ñÊñ◊V”¢¢÷Üñ◊V”¢cSS3P¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2ÊFó&6ˆÂ˜6W'fW%ˆ&6U˜˜'@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2ÊFó&6ˆÂ˜6W'fW%ˆ&6U˜˜'B“f«VP¢–¢Vî'WGFˆ‚∞¢ñC¢ˆ¥Fó&6ˆÂ6W'fW%˜'@¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢Fó&6ˆÂ6W'fW%˜'EFWáDfñV∆BÁf∆ñBbbFó&6ˆÂ6W'fW%˜'EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊFó&6ˆÂ˜6W'fW%ˆ&6U˜˜'B“Fó&6ˆÂ6W'fW%˜'EFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–¢–¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢◊GD66˜&Fñˆ‡¢FóF∆S¢5G"Ç$’EB6WGFñÊw2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$’EBÜ˜7C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢◊GDÜ˜7EFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê◊GEˆÜ˜7@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢6WGFñÊw2Ê◊GEˆÜ˜7B“FWá@¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢◊GDÜ˜7EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê◊GEˆÜ˜7B“◊GDÜ˜7EFWáDfñV∆BÁFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÁFW"FÜR’EB'&ˆ∂W"Ü˜7FÊ÷R˜"ïFG&W72"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$’EB˜'C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢◊GE˜'EFWáDfñV∆@¢÷ñÊñ◊V”¢¢÷Üñ◊V”¢cSS3P¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2Ê◊GE˜˜'@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí6WGFñÊw2Ê◊GE˜˜'B“f«VP¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢◊GE˜'EFWáDfñV∆BÁf∆ñBbb◊GE˜'EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê◊GE˜˜'B“◊GE˜'EFWáDfñV∆BÁf«VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÁFW"FÜR’EB'&ˆ∂W"˜'BÜFVfV«C¢ÉÉ2í"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ÚÚW6W&Ê÷RfñV∆@¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%W6W&Ê÷S¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢◊GEW6W&Ê÷UFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê◊GE˜W6W&Ê÷P¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢6WGFñÊw2Ê◊GE˜W6W&Ê÷R“FWá@¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢◊GEW6W&Ê÷UFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê◊GE˜W6W&Ê÷R“◊GEW6W&Ê÷UFWáDfñV∆BÁFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÁFW"FÜR’EB'&ˆ∂W"W6W&Ê÷RÜñb&WVó&VBí"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ÚÚ77v˜&BfñV∆@¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç%77v˜&C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢◊GE77v˜&EFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê◊GE˜77v˜&@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢V6ÜÙ÷ˆFS¢FWáDñÁWBÂ77v˜&@¢ˆ‰66WFVC¢6WGFñÊw2Ê◊GE˜77v˜&B“FWá@¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢◊GE77v˜&EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê◊GE˜77v˜&B“◊GE77v˜&EFWáDfñV∆BÁFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÁFW"FÜR’EB'&ˆ∂W"77v˜&BÜñb&WVó&VBí"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ÚÚFWfñ6RîBfñV∆@¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$FWfñ6RîC¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw5FWáDfñV∆B∞¢ñC¢◊GDFWfñ6TñEFWáDfñV∆@¢6fVEFWáC¢6WGFñÊw2Ê◊GEˆFWfñ6Vñ@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰66WFVC¢6WGFñÊw2Ê◊GEˆFWfñ6VñB“FWá@¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢◊GDFWfñ6TñEFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê◊GEˆFWfñ6VñB“◊GDFWfñ6TñEFWáDfñV∆BÁFWáC≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$VÁFW"VÊóVRFWfñ6RñFVÁFñfñW"f˜"’EB6∆ñVÁB"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢“ †¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢˜6466˜&Fñˆ‡¢FóF∆S¢5G"Ç$ı426WGFñÊw2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬ÂñV∆∆˜rê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢76ñÊs¢ †¢Vï6WGFñÊw5&˜r∞¢76ñÊs¢ ¢∆&V¬∞¢∆ñ˜WBÊ6ˆ«V÷Â7„¢&VÁBÁ7F6∂VE&˜rÚ&VÁBÊ6ˆ«V÷Á2¢¢FWáC¢5G"Ç$ı42ï¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4f˜&÷DfñV∆B∞¢ñC¢˜64ïFWáDfñV∆@¢f˜&÷C¢&ó ¢6fVEFWáC¢6WGFñÊw2Ê˜65ˆó ¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢&VÁBÁ7F6∂VE&˜rÚFWáB‰∆ñv‰∆VgB¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢≤6WGFñÊw2Ê˜65ˆó“FWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜64ïFWáDfñV∆BÁf∆ñBbb˜64ïFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê˜65ˆó“˜64ïFWáDfñV∆BÁFWáC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–†¢&˜t∆ñ˜WB∞¢76ñÊs¢ ¢∆&V¬∞¢FWáC¢5G"Ç$ı42˜'C¢"ê¢w&÷ˆFS¢vñÊF˜rÊ∆&V≈w& ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢–¢6WGFñÊw4ÁV÷&W$fñV∆B∞¢ñC¢˜65˜'EFWáDfñV∆@¢÷ñÊñ◊V”¢¢÷Üñ◊V”¢cSS3P¢FV6ñ÷«3¢ ¢6fVEFWáC¢6WGFñÊw2Ê˜65˜˜'@¢Ü˜&ó¶ˆÁFƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂ&ñvá@¢∆ñ˜WBÊfñ∆ƒÜVñváC¢f«6P¢ñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷ÑFñvóG4ˆÊ«ê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ÚˆñÁWD÷WFÜˆDÜñÁG3¢B‰ñ÷Ñf˜&÷GFVDÁV÷&W'4ˆÊ«ê¢ˆ‰66WFVC¢ñbáf∆ñBí≤6WGFñÊw2Ê˜65˜˜'B“f«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢ˆ‰7FófTfˆ7W46ÜÊvVC¢ñbáFÜó2Êfˆ7W2íFÜó2Ê7W'6˜%˜6óFñˆ‚“FÜó2ÁFWáBÊ∆VÊwFÄ¢–¢Vî'WGFˆ‚∞¢FWáC¢5G"Ç$Ù≤"ê¢VÊ&∆VC¢˜65˜'EFWáDfñV∆BÁf∆ñBbb˜65˜'EFWáDfñV∆BÊFó'Gê¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñvÂ&ñváB¬B‰∆ñvÂd6VÁFW ¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê˜65˜˜'B“˜65˜'EFWáDfñV∆BÁf«VS≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤Fˆ7BÁ6Ü˜rá5G"Ç%6WGFñÊr6fVB"íì≤–¢–¢–¢–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç%&6R÷ˆFR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á&6Uˆ÷ˆFP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á&6Uˆ÷ˆFR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$'íFVfV«B¢6VÊG2FÜRñÊfÚFÚßvñgB˜"Áí˜FÜW"7&B'Gí2vóFÇ◊2ñÁFW'f¬&FR‚VÊ&∆ñÊrFÜR&6R÷ˆFR6WGFñÊrvñ∆¬6W6R¢FÚ6VÊBFÜV“FÚ◊2Éá¢í‚ˆb6˜W'6RFÜR&˜GF∆VÊV6≤vñ∆¬&R«vó2ñ˜W"&ñ∂R˜G&VF÷ñ∆¬‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢'V‰6FVÊ6U6VÁ6˜$FV∆VvFP¢FWáC¢5G"Ç%'V‚6FVÊ6R6VÁ6˜""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Á'VÂˆ6FVÊ6U˜6VÁ6˜ ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Á'VÂˆ6FVÊ6U˜6VÁ6˜"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$f˜&6W2FÜRfó'GV¬&«VWFˆ˜FÇ'&ñFvRFÚ6VÊBˆÊ«íFÜR6FVÊ6RñÊf˜&÷Fñˆ‚ñÁ7FVBˆbFÜRgV∆¬eD’2÷WG&ñ72‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢66˜&Fñˆ‰V∆V÷VÁB∞¢ñC¢FV◊∆FU6WGFñÊw466˜&Fñˆ‡¢FóF∆S¢5G"Ç%FV◊∆FR6WGFñÊw2"ê¢ñÊFñ6E&V7D6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢FWáD6ˆ∆˜#¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰w&Wíê¢6ˆ∆˜#¢÷FW&ñ¬Ê&6∂w&˜VÊD6ˆ∆˜ ¢ÚÚFÜR∆ˆFW"ˆb66˜&Fñˆ‰V∆V÷VÁB7&VFW2FÜR6ˆÁFVÁBV6ÇFñ÷RFÜR6V7Fñˆ‚˜VÁ2¿¢ÚÚ6ÚFÜRFV◊∆FRVÁG&ñW2&R÷FRg&ˆ“FÜW&S¢FÜR6ˆÁFVÁBó26ˆ◊ˆÊVÁB¬óG0¢ÚÚñBó2Ê˜B&V6Ü&∆Rg&ˆ“FÜR66˜&Fñˆ‚w2˜v‚6ˆ◊ˆÊVÁBÊˆ‰6ˆ◊∆WFV@¢66˜&Fñˆ‰6ˆÁFVÁC¢6ˆ«V÷‰∆ñ˜WB∞¢ñC¢FV◊∆FU6WGFñÊw46ˆÁFVÁ@¢6ˆ◊ˆÊVÁBÊˆ‰6ˆ◊∆WFVC¢FV◊∆FU6WGFñÊw466˜&Fñˆ‚Ê7&VFUFV◊∆FW2áFV◊∆FU6WGFñÊw46ˆÁFVÁBê¢–¢gVÊ7Fñˆ‚7&VFUFV◊∆FW2á&VÁDóFV“í∞¢∆WBFV◊∆FUˆñG2“6WGFñÊw2Áf«VRÇ'FV◊∆FU˜W6W%ˆñG2"¬µ“ì∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ'FV◊∆FUˆñG27W'&VÁBf¬"∑FV◊∆FUˆñG2ì∞¢ñbáFV◊∆FUˆñG2í∞¢∆WB66˜&Fñˆ‰6ÜV6¥6ˆ◊ˆÊVÁB“BÊ7&VFT6ˆ◊ˆÊVÁBÇ$66˜&Fñˆ‰6ÜV6¥V∆V÷VÁBÁ÷¬"ì∞¢∆WB6ˆ◊ˆÊVÁD÷“∑”∞¢FV◊∆FUˆñG2Êf˜$V6ÇÜgVÊ7Fñˆ‚áFV◊∆FUˆñBí∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ'FV◊∆FUˆñB7W'&VÁB"∑FV◊∆FUˆñBì∞¢∆WBFV◊∆FU˜GóR“6WGFñÊw2Áf«VRÇ'FV◊∆FUÚ"≤FV◊∆FUˆñB≤%˜GóR"¬""ì∞¢ñbáFV◊∆FU˜GóRí∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ'FV◊∆FU˜GóR7W'&VÁB"∑FV◊∆FU˜GóRì∞¢ñbÇ6ˆ◊ˆÊVÁD÷∑FV◊∆FU˜GóU“ê¢6ˆ◊ˆÊVÁD÷∑FV◊∆FU˜GóU““BÊ7&VFT6ˆ◊ˆÊVÁBÇ%FV◊∆FR"≤FV◊∆FU˜GóR≤"Á÷¬"ì∞¢∆WB6ˆ◊ˆÊVÁB“6ˆ◊ˆÊVÁD÷∑FV◊∆FU˜GóU”∞¢ñbÜ6ˆ◊ˆÊVÁBí∞¢∆WB∂WïˆVÊ&∆VB“'FV◊∆FUÚ"≤FV◊∆FUˆñB≤%ˆVÊ&∆VB#∞¢6ˆÁ6ˆ∆RÊ∆ˆrÇ$7&VFñÊr6ˆ◊ˆÊVÁBˆ&¶V7Bf˜"ñB"∑FV◊∆FUˆñBì∞¢ÚÚ&VÁDóFV“˜vÁ2óB¬6ÚóBó2Ê˜Bv&&vR6ˆ∆∆V7FVBÊBvˆW2vóFÇFÜR6V7Fñˆ‡¢∆WBFV◊∆FUˆˆ&¶V7B“6ˆ◊ˆÊVÁBÊ7&VFTˆ&¶V7Bá&VÁDóFV“¿¢∞¢6WGFñÊw3¢6WGFñÊw2¿¢FV◊∆FTñC¢FV◊∆FUˆñ@¢“ì∞¢∆WB66˜&Fñˆ‰6ÜV6≤“66˜&Fñˆ‰6ÜV6¥6ˆ◊ˆÊVÁBÊ7&VFTˆ&¶V7Bá&VÁDóFV“¿¢∞¢FóF∆S¢FV◊∆FUˆñB≤"Ç"≤FV◊∆FU˜GóR≤"í"¿¢6WGFñÊw3¢6WGFñÊw2¿¢∆ñÊ∂VD&ˆˆ≈6WGFñÊs¢∂WïˆVÊ&∆VB¿¢66˜&Fñˆ‰6ˆÁFVÁC¢FV◊∆FUˆˆ&¶V7@¢“ì∞¢–¢–¢“ì∞¢–¢–¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ÊG&ˆñEv∂T∆ˆ6¥FV∆VvFP¢FWáC¢5G"Ç$ÊG&ˆñBv∂T∆ˆ6≤"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊG&ˆñE˜v∂V∆ˆ6∞¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊG&ˆñE˜v∂V∆ˆ6≤“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$f˜&6W2ÊG&ˆñBFWfñ6W2FÚ&V÷ñ‚v∂RvÜñ∆R¢ó2'VÊÊñÊr‚FVfV«Bó2ˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ñ˜5V∆˜FˆÂv˜&∂&˜VÊDFV∆VvFP¢FWáC¢5G"Ç&îı2V∆˜Fˆ‚v˜&∂&˜VÊB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ˜5˜V∆˜FˆÂ˜v˜&∂&˜VÊ@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ˜5˜V∆˜FˆÂ˜v˜&∂&˜VÊB“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%FÜó2’U5B&R«vó2Ù‚ˆ‚‚îı2FWfñ6R‚GW&ÊñÊróBÙdbvñ∆¬∆VBFÚVÊWáV7FVB7&6ÜW2ˆb¢‚FVfV«Bó2ˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç&îı2&«VWFˆ˜FÇFWfñ6RÊFófR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ˜5ˆ'FFWfñ6UˆÊFófP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ˜5ˆ'FFWfñ6UˆÊFófR“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ñbñ˜R&RWáW&ñVÊ6ñÊr7&6Çˆ‚îı2÷ñG&ñFR¬G'íFÚGW&‚FÜó2ˆ‚‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç&îı2&6∂w&˜VÊB∂VW∆ófR"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ˜5ˆ&6∂w&˜VÊEˆ∂VW∆ófP¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ˜5ˆ&6∂w&˜VÊEˆ∂VW∆ófR“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç&îı2ˆÊ«í‚∂VW2¢'VÊÊñÊrvÜV‚FÜR67&VV‚ó2ˆfb˜"¢ó2ñ‚&6∂w&˜VÊB¬6ÚFÜBFÜR&«VWFˆ˜FÇ6ˆÊÊV7FñˆÁ2ÊBFÜR6W76ñˆ‚Fñ÷W'2Fˆ‚wBg&VW¶R‚óBW6W26ñ∆VÁBVFñÚG&6≤÷óÜVBvóFÇñ˜W"◊W6ñ2¬6ÚÊ˜FÜñÊrñ˜Rw&R∆ó7FVÊñÊrFÚó2ñÁFW''WFVB‚VÊ&∆RóBñbñ˜RÊVVBFÚG&ñ‚vóFÇFÜR67&VV‚∆ˆ6∂VB˜"vóFÇ¢ñ‚&6∂w&˜VÊB‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢fó6ñ&∆S¢BÁ∆Ff˜&“Ê˜2””“&ñ˜2 ¢FWáC¢5G"Ç$ÊFófRîı2v˜&∂˜WB6W76ñˆ‚ÑWáW&ñ÷VÁF¬í"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ˜5ˆÊFófU˜v˜&∂˜WE˜6W76ñˆ‡¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ˜5ˆÊFófU˜v˜&∂˜WE˜6W76ñˆ‚“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢fó6ñ&∆S¢BÁ∆Ff˜&“Ê˜2””“&ñ˜2 ¢FWáC¢5G"Ç%&V6VófRÜV'B&FRg&ˆ“7W˜'FVBó%ˆG2˜"˜FÜW"ÜV«FÑ∂óB6˜W&6W2WfV‚vÜV‚FÜRïÜˆÊR67&VV‚ó2ˆfb˜"∆ˆ6∂VB‚&WVó&W2îı2#b˜"ÊWvW"‚ñb&ˆ◊FVB¬∆∆˜r66W72FÚv˜&∂˜WBFFvÜñ∆R∆ˆ6∂VB‚FVfV«Bó2ˆfb‚&W7F'B¢gFW"6ÜÊvñÊrFÜó26WGFñÊr‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢∆UvF6Ñf∂TFWfñ6TFV∆VvFP¢FWáC¢5G"Ç$f∂RFWfñ6RÑ&ñ∂Rí"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê∆WvF6Öˆf∂VFWfñ6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê∆WvF6Öˆf∂VFWfñ6R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6ñ◊V∆FW2¢&VñÊr6ˆÊÊV7FVBFÚ&ñ∂R‚vÜV‚FÜó2ó2GW&ÊVBˆ‚¢vñ∆¬6∆7V∆FR¥6¬&6VBˆ‚ñ˜W"ÜV'B&FR‚WÜ◊∆W2ˆbvÜV‚FÚW6RFÜó26WGFñÊs¢)x≤FÚ6GW&RV∆˜Fˆ‚6∆72FFf˜"6∆76W2vóFÜ˜WB6ˆÊÊV7FVBWVó÷VÁBÜRÊr‚¬7G&VÊwFÇ˜"ñˆvv˜&∂˜WBí‚‚)x≤FÚ'&ÊvRFñ∆W2ˆ‚FÜR¢F6Ü&ˆ&BvóFÜ˜WB6ˆÊÊV7FñÊrFÚñ˜W"WVó÷VÁB‚)x≤FÚW6RFÜR¢∆RvF6ÇvóFÜ˜WB6ˆÊÊV7FñÊrFÚñ˜W"WVó÷VÁB‚"í≤""≤5G"Ç%FÚ&ñFR¬GW&‚ˆ‚FÜRF&vWB˜vW"Fñ∆Rñ‚Fñ∆W2˜FñˆÁ2ÊB&W72≤ˆ‚FÜRBÂ˜vW"ÖríFñ∆Rˆ‚FÜR÷ñ‚67&VV‚‚"í≤""≤5G"Ç$ñbFÜRv˜&∂˜WBó2W6VB˜"7F˜VB¬&W727F'Bfó'7B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢f∂UG&VF÷ñ∆ƒFV∆VvFP¢FWáC¢5G"Ç$f∂RG&VF÷ñ∆¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êf∂VFWfñ6U˜G&VF÷ñ∆¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êf∂VFWfñ6U˜G&VF÷ñ∆¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6÷R2f∂RFWfñ6R'WBñÁ7FVBˆb6ñ◊V∆FñÊr&ñ∂RóB6ñ◊V∆FW2G&VF÷ñ∆¬‚"í≤""≤5G"Ç%FÚ÷˜fR¬&W72≤ˆ‚FÜR7VVBFñ∆Rˆ‚FÜR÷ñ‚67&VV‚‚"í≤""≤5G"Ç$ñbFÜRv˜&∂˜WBó2W6VB˜"7F˜VB¬&W727F'Bfó'7B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢∆UvF6Ñ5G&VF÷ñ∆≈7VVDFV∆VvFP¢FWáC¢5G"Ç%W6R∆RvF6Ç6FVÊ6Rf˜"f∂RG&VF÷ñ∆¬7VVB"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê∆WvF6Öˆ5˜G&VF÷ñ∆≈˜7VV@¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê∆WvF6Öˆ5˜G&VF÷ñ∆≈˜7VVB“6ÜV6∂VC≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç&îı2ˆÊ«í‚f˜"f∂RG&VF÷ñ∆¬÷ˆFS¢vÜV‚ÊÚáó6ñ6¬G&VF÷ñ∆¬ó26ˆÊÊV7FVB¬FW&ófW27VVBg&ˆ“∆RvF6Ç7FW6FVÊ6RW6ñÊrFÜRvÜVV¬&FñÚVÊFW"66W76˜&ñW2‚6FVÊ6R6VÁ6˜"˜FñˆÁ2‚FÜR7ñ6∆ñÊrFVfV«Bó2f"FˆÚÜñvÇf˜"'VÊÊñÊr“G'í„B”„RFWVÊFñÊrˆ‚6R¬g&ˆ“v∆∂ñÊrFÚ'VÊÊñÊr¬ÊBGVÊRFÚF7FR‚W6VgV¬vóFÇ2∆ñ∂R∂ñÊˆ÷˜"ßvñgB‚FVfV«Bó2ˆfb‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢f∂TV∆∆óFñ6ƒFV∆VvFP¢FWáC¢5G"Ç$f∂RV∆∆óFñ6¬"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êf∂VFWfñ6UˆV∆∆óFñ6¿¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êf∂VFWfñ6UˆV∆∆óFñ6¬“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6÷R2f∂RFWfñ6R'WBñÁ7FVBˆb6ñ◊V∆FñÊr&ñ∂RóB6ñ◊V∆FW2‚V∆∆óFñ6¬‚"í≤""≤5G"Ç$óBFˆW2Ê˜B÷˜fR'íóG6V∆b‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$f∂R&˜vW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êf∂VFWfñ6U˜&˜vW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êf∂VFWfñ6U˜&˜vW"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%6÷R2f∂RFWfñ6R'WBñÁ7FVBˆb6ñ◊V∆FñÊr&ñ∂RóB6ñ◊V∆FW2&˜vW"‚"í≤""≤5G"Ç%FÚ&˜r¬GW&‚ˆ‚FÜRF&vWB˜vW"Fñ∆Rñ‚Fñ∆W2˜FñˆÁ2ÊB&W72≤ˆ‚FÜRBÂ˜vW"ÖríFñ∆Rˆ‚FÜR÷ñ‚67&VV‚‚"í≤""≤5G"Ç$ñbFÜRv˜&∂˜WBó2W6VB˜"7F˜VB¬&W727F'Bfó'7B‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢∆TÜV'D66ÜTFV∆VvFP¢FWáC¢5G"Ç&îı2ÜV'B66ÜñÊr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Êñ˜5ˆ66ÜUˆÜV'EˆFWfñ6P¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Êñ˜5ˆ66ÜUˆÜV'EˆFWfñ6R“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$∆VfRFÜó2ˆ‚VÊ∆W72ñ˜RÜfRó77VW26ˆÊÊV7FñÊrñ˜W"&«VWFˆ˜FÇÖ$“FÚ¢‚ñbGW&ÊñÊrFÜó2ˆfbFˆW2Ê˜B6ˆ«fRFÜR6ˆÊÊV7Fñˆ‚ó77VR¬˜V‚7W˜'BFñ6∂WBˆ‚vóDáV"‚FVfV«Bó2ˆ‚‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢ÊG&ˆñDÊ˜Fñfñ6Fñˆ‰FV∆VvFP¢FWáC¢5G"Ç$ÊG&ˆñBÊ˜Fñfñ6Fñˆ‚"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊG&ˆñEˆÊ˜Fñfñ6FñˆÂ˜c ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ÚÚ∆ñVBBˆÊ6RáFÜR6W'fñ6R7F'G2˜"7F˜2í¬ÊÚ&W7F'BÊVVFV@¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊG&ˆñEˆÊ˜Fñfñ6FñˆÂ˜c"“6ÜV6∂VC≤&ˆ˜DóFV“ÊÊG&ˆñEˆÊ˜Fñfñ6FñˆÂˆ«íÜ6ÜV6∂VBì≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ÊG&ˆñBˆÊ«ì¢VÊ&∆RFÜó2FÚf˜&6RÊG&ˆñBFÚFˆ‚wB∂ñ∆¬¢vÜV‚óBw2'VÊÊñÊrˆ‚&6∂w&˜VÊB"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢FWáC¢5G"Ç$ÊG&ˆñBf˜&6RFˆ7V÷VÁG2ı¢fˆ∆FW""ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2ÊÊG&ˆñEˆFˆ7V÷VÁG5ˆfˆ∆FW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2ÊÊG&ˆñEˆFˆ7V÷VÁG5ˆfˆ∆FW"“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$ÊG&ˆñBˆÊ«ì¢f˜&6R¢FÚW6RFÜRÙFˆ7V÷VÁG2ı¢fˆ∆FW"f˜"FV'Vr∆ˆrÊBfóBfñ∆W2"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢“ †¢ñÊFñ6F˜$ˆÊ«ï7vóF6Ç∞¢ñC¢∆ˆtFV'VtFV∆VvFP¢FWáC¢5G"Ç$FV'Vr∆ˆr"ê¢76ñÊs¢ ¢&˜GFˆ’FFñÊs¢ ¢F˜FFñÊs¢ ¢&ñváEFFñÊs¢ ¢∆VgEFFñÊs¢ ¢6∆ó¢f«6P¢6ÜV6∂VC¢6WGFñÊw2Ê∆ˆuˆFV'Vp¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢ˆ‰6∆ñ6∂VC¢≤6WGFñÊw2Ê∆ˆuˆFV'Vr“6ÜV6∂VC≤vñÊF˜rÁ6WGFñÊw5˜&W7F'E˜Fıˆ«í“G'VS≤–¢–†¢∆&V¬∞¢FWáC¢5G"Ç%GW&‚FÜó2ˆ‚FÚ6fRFV'Vr∆ˆrFÚñ˜W"FWfñ6Rf˜"W6RvÜV‚&WVW7FñÊrÜV«vóFÇ'Vr‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–†¢w&ñD∆ñ˜WB∞¢ñC¢∆ˆw4'WGFˆÁ4∆ñ˜W@¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ÷ñÊñ◊V’vñGFÉ¢ ¢6ˆ«V÷Á3¢vñGFÇ„“6∆V$∆ˆw2Êñ◊∆ñ6óEvñGFÇ≤6Ü˜t∆ˆw2Êñ◊∆ñ6óEvñGFÇ≤6ˆ«V÷Â76ñÊrÚ"¢†¢Vî'WGFˆ‚∞¢ñC¢6∆V$∆ˆw0¢FWáC¢5G"Ç$6∆V"Üó7F˜'í"ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ÷ñÊñ◊V’vñGFÉ¢ ¢ˆ‰6∆ñ6∂VC¢&ˆ˜DóFV“Ê6∆V$fñ∆W2Çì∞¢–†¢Vî'WGFˆ‚∞¢ñC¢6Ü˜t∆ˆw0¢FWáC¢5G"Ç%6Ü˜r∆ˆw2fˆ∆FW""ê¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢∆ñ˜WBÊ÷ñÊñ◊V’vñGFÉ¢ ¢ˆ‰6∆ñ6∂VC¢∞¢Fˆ7BÁ6Ü˜rá&ˆ˜DóFV“ÊvWEw&óF&∆TFó"Çíê¢–¢–¢–†¢∆&V¬∞¢FWáC¢5G"Ç$6∆V'2∆¬FÜR¢∆ˆw2¬¢ÊfóBfñ∆W2ÊB¢ñ÷vW2áFÜW6Rfñ∆W2&R6fVB'í¢f˜"WfW'í6W76ñˆ‚íg&ˆ“ñ˜W"FWfñ6RvÜñ∆R÷ñÁFñÊñÊrñ˜W"6fVB&ˆfñ∆W2ÊB6WGFñÊw2‚"ê¢fˆÁBÊ&ˆ∆C¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÊóF∆ñ3¢vñÊF˜rÁVíÊ÷ˆFW&‡¢fˆÁBÁóÜV≈6ó¶S¢vñÊF˜rÊfˆÁDÜñÁ@¢&˜GFˆ’FFñÊs¢vñÊF˜rÊÜñÁDv ¢FWáDf˜&÷C¢FWáBÂ∆ñÂFWá@¢w&÷ˆFS¢FWáBÂv˜&Ew& ¢fW'Fñ6ƒ∆ñvÊ÷VÁC¢FWáB‰∆ñvÂd6VÁFW ¢∆ñ˜WBÊ∆ñvÊ÷VÁC¢B‰∆ñv‰∆VgB¬B‰∆ñvÂF˜ ¢∆ñ˜WBÊfñ∆≈vñGFÉ¢G'VP¢6ˆ∆˜#¢vñÊF˜rÁVíÊ÷ˆFW&‚ÚvñÊF˜rÁVíÁFWáD◊WFVB¢÷FW&ñ¬Ê6ˆ∆˜"Ñ÷FW&ñ¬‰∆ñ÷Rê¢–¢–¢–¢–†¢ÚÚ÷ˆFW&‚∆ˆˆ≥¢∆óGF∆Ró"gFW"FÜR∆7B6V7Fñˆ‚¬6ÚóBFˆW2Ê˜BF˜V6ÇFÜR67&VV‡¢ÚÚVFvR‚‚óFV“ˆbFÜR6ˆ«V÷‚¬Ê˜B"FFVBFÚ6ˆÁFVÁDÜVñváB&˜fS¢FÜB÷FRîı2∆ˆp¢ÚÚ$&ñÊFñÊr∆ˆ˜FWFV7FVBf˜"&˜W'Gí6ˆÁFVÁDÜVñváB"vÜV‚6V7Fñˆ‚v2˜VÊVBvÜñ∆P¢ÚÚÊ˜FÜW"ˆÊRv2˜V‡¢óFV“∞¢fó6ñ&∆S¢vñÊF˜rÁVíÊ÷ˆFW&‡¢∆ñ˜WBÁ&VfW'&VDÜVñváC¢ ¢∆ñ˜WBÁ&VfW'&VEvñGFÉ¢¢–¢–†¢Fñ÷W"∞¢ñC¢67&ˆ∆≈Fñ÷W ¢ñÁFW'f√¢# ¢&WVC¢f«6P¢ˆÂG&ñvvW&VC¢∞¢ñbÜv&÷ñ‰˜FñˆÁ466˜&Fñˆ‚bbv&÷ñ‰˜FñˆÁ466˜&Fñˆ‚Áí”“VÊFVfñÊVBí∞¢f"ï˜2“v&÷ñ‰˜FñˆÁ466˜&Fñˆ‚Áí“# ¢ñbáï˜2¬íï˜2“ ¢ñbá6WGFñÊw5ÊRÊ6ˆÁFVÁDóFV“í∞¢6WGFñÊw5ÊRÊ6ˆÁFVÁDóFV“Ê6ˆÁFVÁEí“ï˜0¢–¢–¢–¢–¢–¢Ú¢25‚20§FW6ñvÊW"∞¢G∂ì£∂f˜&÷VFóF˜%¶ˆˆ”£„cc#c##cC3w–ß–¢25‚22¢†