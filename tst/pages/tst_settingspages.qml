import QtQuick 2.12
import QtTest 1.12
import "qrc:/MachineTypes.js" as MachineTypes

// The settings page and the tiles page of the app, by kind of machine (MachineFilter.qml), in both looks: what a chip
// shows, that it changes nothing else, the search, another machine, a restart. PagesHost.qml stands for the main window.
// Built and run by .github/workflows/settings-fields.yml, see pages.pro
Item {
    id: root
    width: 640
    height: 960

    Loader { id: hostLoader; anchors.fill: parent }

    TestCase {
        id: testCase
        name: "SettingsPages"
        when: windowShown

        readonly property var host: hostLoader.item

        // The sections of the settings page that are not for every machine
        readonly property var sections: ({
            "Bike Options": "bike rower elliptical",
            "Treadmill Options": "treadmill rower elliptical",
            "Rower Options": "rower",
            "Elliptical Options": "elliptical"
        })
        // The settings a driver reads for a machine whose section they do not stand in, and where they are shown for it
        readonly property var shared: [
            { key: "domyos_treadmill_distance_display", label: "Distance on Console", machine: "bike",
              path: ["Bike Options", "Domyos Bike Options"],
              home: ["Treadmill Options", "Domyos Treadmill Options"] },
            { key: "proform_hybrid_trainer_PFEL03815", label: "Proform Hybrid Trainer PFEL03815", machine: "bike",
              path: ["Bike Options", "Proform/Norditrack Options"],
              home: ["Elliptical Options", "Proform/Nordictrack Elliptical Options"] },
            { key: "domyos_elliptical_speed_ratio", label: "Domyos - Speed Ratio:", machine: "rower",
              path: ["Rower Options"], home: ["Elliptical Options", "Domyos Elliptical Options"], homeLabel: "Speed Ratio:" }
        ]
        // Values of the user in every group of settings a chip hides, none of them the default
        readonly property var stored: ({
            profile_name: "Test profile",
            domyos_treadmill_distance_display: false, proform_hybrid_trainer_PFEL03815: true,
            domyos_elliptical_speed_ratio: 1.7, treadmill_step_incline: 1.5, bike_resistance_offset: 7,
            tile_speed_enabled: true, tile_speed_order: 5, tile_cadence_enabled: true, tile_cadence_order: 3,
            tile_gears_enabled: true, tile_gears_order: 1, tile_strokes_count_enabled: true, tile_strokes_count_order: 0,
            tile_pace_enabled: false, tile_pace_order: 8, tile_step_count_enabled: true, tile_step_count_order: 2
        })

        function looks() { return [{ tag: "modern", modern: true }, { tag: "classic", modern: false }] }

        function start(data, machine) {
            var values = { ui_modern: data.modern }
            for (var key in stored)
                values[key] = stored[key]
            app.reset(values)
            hostLoader.source = "qrc:/PagesHost.qml"
            host.ui.modern = data.modern
            if (machine)
                app.use(machine, true)
        }
        function cleanup() { hostLoader.source = "" }

        // QZ closed and started again: the store and the last machine are read from the disk
        function restart(modern) {
            wait(700) // Qt.labs.settings writes 500 ms after a change
            hostLoader.source = ""
            app.restart()
            hostLoader.source = "qrc:/PagesHost.qml"
            host.ui.modern = modern
        }

        function settled() {
            tryCompare(host.stack, "busy", false, 10000)
            return host.stack.currentItem
        }
        function openSettings() {
            var page = host.openSettings()
            verify(page, "settings.qml opens")
            return settled()
        }
        function openTiles() {
            var row = find(host.stack.currentItem, function (item) { return item.accordionContent === "settings-tiles.qml" })
            verify(row, "the row of the tiles page")
            host.openPage(row)
            return settled()
        }
        function reopen() {
            host.navigateBack()
            settled()
            compare(host.stack.depth, 1)
            return openSettings()
        }

        function find(item, wanted) {
            var kids = item.children
            for (var i = 0; i < kids.length; i++) {
                if (wanted(kids[i]))
                    return kids[i]
                var found = find(kids[i], wanted)
                if (found)
                    return found
            }
            return null
        }
        function collect(item, wanted, list) {
            var kids = item.children
            for (var i = 0; i < kids.length; i++) {
                if (wanted(kids[i]))
                    list.push(kids[i])
                collect(kids[i], wanted, list)
            }
            return list
        }

        // The middle of the item, or a place from its right edge: a switch of the settings turns by its handle only
        // (IndicatorOnlySwitch.qml)
        function tap(page, item, fromRight) {
            var flick = page.contentItem
            waitForRendering(page, 1000)
            var at = item.mapToItem(flick.contentItem, 0, 0)
            flick.contentY = Math.max(0, Math.min(at.y - 200, flick.contentHeight - flick.height))
            waitForRendering(page, 1000)
            mouseClick(item, fromRight ? item.width - fromRight : item.width / 2, item.height / 2)
        }
        function chips(page) {
            return find(page, function (item) { return item.kinds !== undefined && item.filter !== undefined })
        }
        function tapChip(page, kind) {
            var strip = chips(page)
            var list = collect(strip, function (item) { return item.selected !== undefined }, [])
            compare(list.length, strip.kinds.length)
            var chip = list[strip.kinds.indexOf(kind)]
            strip.show(chip)
            tap(page, chip)
            compare(page.machineFilter.current, kind)
            verify(chip.selected)
        }
        function othersButton(page) {
            var row = find(page, function (item) {
                return item.filter === page.machineFilter && item.kinds === undefined
            })
            verify(row, "the row for the other machines")
            return row.children[0]
        }
        function section(page, title) {
            return find(page, function (item) {
                return item.isOpen !== undefined && item.accordionContent !== undefined && item.title === title
            })
        }
        function openPath(page, path) {
            var item = page
            for (var i = 0; i < path.length; i++) {
                item = section(item, path[i])
                verify(item, path[i])
                item.isOpen = true
                wait(50)
            }
            return item
        }
        function shownRows(page, label) {
            // A control with this text, not the label it is drawn with
            return collect(page, function (item) {
                for (var up = item.parent; up; up = up.parent)
                    if (up.text === label)
                        return false
                return item.text === label && item.visible
            }, [])
        }

        function values(page) {
            var settings = page.machineFilter.settings
            var list = {}
            for (var key in settings) {
                var type = typeof settings[key]
                if (key !== "settings_machine" && (type === "boolean" || type === "number" || type === "string"))
                    list[key] = settings[key]
            }
            return list
        }
        function compareValues(actual, expected, when) {
            compare(Object.keys(actual).length, Object.keys(expected).length, when)
            for (var key in expected)
                compare(actual[key], expected[key], key + ", " + when)
        }

        function search(page, text) {
            var field = find(page, function (item) { return item.placeholderText !== undefined && item.displayText !== undefined })
            verify(field)
            if (!host.ui.modern)
                page.showSettingsSearch()
            field.text = text
            tryCompare(page, "settingsSearchPending", false, 10000)
            verify(page.settingsSearchActive)
            verify(page.filteredSettings.length > 0, text)
        }
        // As the user does: Clear in the classic look; in the modern one the search bar stays, with a cross in the field
        function finishSearch(page) {
            if (!host.ui.modern) {
                page.hideSettingsSearch()
                return
            }
            if (!page.settingsSearchActive)
                host.navigateBack()
            verify(page.settingsSearchActive)
            find(page, function (item) { return item.placeholderText !== undefined && item.displayText !== undefined }).clear()
            verify(!page.settingsSearchActive)
        }
        function openResult(page, key) {
            tryVerify(function () { return page.settingsIndex !== null }, 20000)
            var card = null
            tryVerify(function () {
                card = find(page, function (item) {
                    return item.titleText !== undefined && item.entry !== undefined && item.entry.key === key
                })
                return card !== null
            }, 5000, "the result " + key)
            card.open()
            return settled()
        }

        // ---- what a chip shows

        function test_sections_data() { return looks() }
        function test_sections(data) {
            start(data, "bike")
            var page = openSettings()
            compare(page.machineFilter.current, "bike")
            var kinds = MachineTypes.kinds.concat(["all"])
            for (var k = 0; k < kinds.length; k++) {
                tapChip(page, kinds[k])
                for (var title in sections)
                    compare(section(page, title).visible,
                            kinds[k] === "all" || sections[title].split(" ").indexOf(kinds[k]) >= 0,
                            title + " for " + kinds[k])
                verify(section(page, "General UI Options").visible)
            }
            var limited = collect(page, function (item) { return item.machines !== undefined && item.machines !== "" }, [])
            compare(limited.length, Object.keys(sections).length, "a section missing in this test")
        }

        function test_tiles_data() { return looks() }
        function test_tiles(data) {
            start(data, "bike")
            openSettings()
            var page = openTiles()
            compare(page.machineFilter.current, "bike")
            // The tiles in a section of their own (Required Speed) are made when it opens
            collect(page, function (item) {
                return item.isOpen !== undefined && item.accordionContent !== undefined && item.linkedBoolSetting === undefined &&
                       typeof item.accordionContent !== "string"
            }, []).forEach(function (item) { item.isOpen = true })
            wait(100)
            var cards = collect(page, function (item) { return item.linkedBoolSetting !== undefined && item.card === true }, [])
            verify(cards.length > 50)
            var kinds = MachineTypes.kinds.concat(["all"])
            for (var k = 0; k < kinds.length; k++) {
                tapChip(page, kinds[k])
                for (var i = 0; i < cards.length; i++) {
                    var machines = MachineTypes.tiles[cards[i].linkedBoolSetting]
                    compare(cards[i].visible, machines === undefined || kinds[k] === "all" ||
                                              machines.split(" ").indexOf(kinds[k]) >= 0,
                            cards[i].linkedBoolSetting + " for " + kinds[k])
                }
            }
            var missing = Object.keys(MachineTypes.tiles).filter(function (key) {
                return !cards.some(function (card) { return card.linkedBoolSetting === key })
            })
            compare(missing.join(" "), "", "tiles of the list that are not on the page")
        }

        function test_other_machines_data() { return looks() }
        function test_other_machines(data) {
            start(data, "bike")
            var page = openSettings()
            for (var pass = 0; pass < 2; pass++) {
                var item = pass === 0 ? section(page, "Treadmill Options")
                                      : find(page, function (it) { return it.linkedBoolSetting === "tile_step_count_enabled" })
                verify(!item.visible)
                tap(page, othersButton(page))
                verify(item.visible)
                verify(item.otherMachine)
                compare(page.machineFilter.current, "bike", "the chip stays")
                tap(page, othersButton(page))
                verify(!item.visible)
                if (pass === 0)
                    page = openTiles()
            }
        }

        // ---- a chip changes nothing else

        function test_chips_change_nothing_data() { return looks() }
        function test_chips_change_nothing(data) {
            start(data, "bike")
            var page = openSettings()
            var before = values(page)
            for (var key in stored)
                compare(before[key], stored[key], key + " was read")
            // The page settles first: what it writes by itself when it opens is not the work of a chip
            wait(700)
            var storedBefore = app.stored()
            var pages = [page, null]
            for (var p = 0; p < pages.length; p++) {
                var current = pages[p] || openTiles()
                var kinds = MachineTypes.kinds.concat(["all"])
                for (var k = 0; k < kinds.length; k++) {
                    tapChip(current, kinds[k])
                    tap(current, kinds[k] === "all" ? chips(current) : othersButton(current))
                    compareValues(values(current), before, "chip " + kinds[k])
                }
                verify(!host.settings_restart_to_apply, "no question about a restart")
            }
            host.navigateBack()
            settled()
            verify(!page.profileSaveReminderNeeded())
            verify(!page.settingsChangedSinceOpen())
            wait(700)
            var storedAfter = app.stored()
            delete storedBefore.settings_machine
            delete storedAfter.settings_machine
            compareValues(storedAfter, storedBefore, "in the store")

            // The other way round: the reminder does come for a setting
            page.machineFilter.settings.bike_resistance_offset = 9
            verify(page.profileSaveReminderNeeded())
            page.machineFilter.settings.bike_resistance_offset = 7
            host.navigateBack()
            settled()
            verify(!host.reminded)
        }

        // ---- settings used by more machines than their section is for

        function test_shared_data() {
            var rows = []
            looks().forEach(function (look) {
                shared.forEach(function (setting) {
                    rows.push({ tag: look.tag + ", " + setting.key, modern: look.modern, setting: setting })
                })
            })
            return rows
        }
        function test_shared(data) {
            var setting = data.setting
            start(data, setting.machine)
            var page = openSettings()
            var before = values(page)
            openPath(page, setting.path)
            compare(shownRows(page, setting.label).length, 1, "shown in the section of the machine")

            // Its value is the one stored, and it changes this setting alone
            var row = shownRows(page, setting.label)[0]
            if (typeof stored[setting.key] === "boolean") {
                compare(row.checked, stored[setting.key])
                tap(page, row, 25)
                before[setting.key] = !stored[setting.key]
            } else {
                var field = find(row.parent, function (item) { return item.savedText !== undefined })
                compare(field.value, stored[setting.key])
                field.text = "2.5"
                field.accepted()
                before[setting.key] = 2.5
            }
            compareValues(values(page), before, "after a change of " + setting.key)

            // Its own section is on the page: once, there, with the same value
            var homeLabel = setting.homeLabel || setting.label
            tap(page, othersButton(page))
            openPath(page, setting.home)
            compare(shownRows(page, homeLabel).length, 1, "in its own section")
            if (homeLabel !== setting.label)
                compare(shownRows(page, setting.label).length, 0)
            var homeRow = shownRows(page, homeLabel)[0]
            if (typeof stored[setting.key] === "boolean") {
                compare(homeRow.checked, before[setting.key])
                // Changed here and there by turns: each row follows the other
                for (var turn = 0; turn < 2; turn++) {
                    tap(page, homeRow, 25)
                    before[setting.key] = !before[setting.key]
                    compareValues(values(page), before, "after a change in its own section")
                    tap(page, othersButton(page))
                    row = shownRows(page, setting.label)[0]
                    compare(row.checked, before[setting.key])
                    tap(page, row, 25)
                    before[setting.key] = !before[setting.key]
                    tap(page, othersButton(page))
                    compare(homeRow.checked, before[setting.key])
                }
            } else {
                compare(find(homeRow.parent, function (item) { return item.savedText !== undefined }).value, before[setting.key])
            }
            tapChip(page, "all")
            compare(shownRows(page, homeLabel).length, 1, "with All")
        }

        // ---- the search

        function test_search_back_data() { return looks() }
        function test_search_back(data) {
            start(data, "bike")
            var page = openSettings()
            tapChip(page, "rower")
            var filter = page.machineFilter
            var saved = filter.settings.settings_machine

            // Two results one after another, back after each
            var keys = [["Distance on Console", "domyos_treadmill_distance_display"], ["PFEL03815", "proform_hybrid_trainer_PFEL03815"]]
            for (var i = 0; i < keys.length; i++) {
                search(page, keys[i][0])
                openResult(page, keys[i][1])
                verify(!page.settingsSearchActive)
                compare(filter.current, i === 0 ? "rower" : "all")
                compare(filter.settings.settings_machine, saved)
                host.navigateBack()
                verify(page.settingsSearchActive, "back brings the results")
                compare(filter.current, "rower", "with the chip of before")
            }

            // Another search without back, then a setting of the chosen machine: nothing of the one before is left
            openResult(page, "proform_hybrid_trainer_PFEL03815")
            compare(filter.current, "all")
            search(page, "FTMS Rower")
            compare(filter.current, "rower")
            openResult(page, "ftms_rower")
            compare(filter.current, "rower")

            finishSearch(page)
            compare(filter.current, "rower")
            compare(filter.settings.settings_machine, saved)
        }

        function test_search_closed_data() { return looks() }
        function test_search_closed(data) {
            start(data, "bike")
            var page = openSettings()
            search(page, "PFEL03815")
            openResult(page, "proform_hybrid_trainer_PFEL03815")
            compare(page.machineFilter.current, "all")
            finishSearch(page)
            compare(page.machineFilter.current, "bike")
            compare(page.machineFilter.settings.settings_machine, "")
        }

        // A page opened from the section of the result: back from it the section is still there
        function test_page_over_result_data() { return looks() }
        function test_page_over_result(data) {
            start(data, "bike")
            var page = openSettings()
            search(page, "treadmill_incline_max")
            openResult(page, "treadmill_incline_max")
            wait(400) // revealTimer
            var treadmill = section(page, "Treadmill Options")
            verify(treadmill.visible)
            var row = find(treadmill, function (item) {
                return item.accordionContent === "settings-treadmill-inclination-override.qml"
            })
            host.openPage(row)
            verify(settled() !== page)
            host.navigateBack()
            compare(settled(), page)
            verify(treadmill.visible)
            verify(page.contentItem.contentY > 0)
            compare(page.machineFilter.settings.settings_machine, "")
            // The next visit starts with the chip of before
            compare(reopen().machineFilter.current, "bike")
        }

        function test_opened_from_outside_data() { return looks() }
        function test_opened_from_outside(data) {
            start(data, "bike")
            var page = openSettings()
            var filter = page.machineFilter
            page.openSetting("proform_hybrid_trainer_PFEL03815")
            tryCompare(filter, "current", "all", 20000)
            // The next one is of this machine
            page.openSetting("bike_resistance_offset")
            tryCompare(filter, "current", "bike")
            page.openSetting("proform_hybrid_trainer_PFEL03815")
            compare(filter.current, "all")
            compare(filter.settings.settings_machine, "")
            // Back leaves the page, there is no search to return to
            page = reopen()
            compare(page.machineFilter.current, "bike")
        }

        function test_tile_result_data() { return looks() }
        function test_tile_result(data) {
            start(data, "bike")
            var page = openSettings()
            search(page, "tile_step_count_enabled")
            var tiles = openResult(page, "tile_step_count_enabled")
            verify(tiles !== page, "the tiles page")
            compare(tiles.machineFilter.current, "all")
            verify(find(tiles, function (it) { return it.linkedBoolSetting === "tile_step_count_enabled" }).visible)
            host.navigateBack()
            compare(settled(), page)
            verify(page.settingsSearchActive, "back brings the results")
            compare(page.machineFilter.current, "bike")
            finishSearch(page)
            compare(openTiles().machineFilter.current, "bike", "the tiles page opened by itself")
            compare(page.machineFilter.settings.settings_machine, "")
        }

        // ---- the machine, reopening, a restart

        function test_machines_data() { return looks() }
        function test_machines(data) {
            start(data, "")
            var page = openSettings()
            compare(page.machineFilter.current, "all", "no machine yet")

            // Bike, treadmill and the bike again in one session
            var used = ["bike", "treadmill", "bike"]
            for (var i = 0; i < used.length; i++) {
                app.use(used[i], true)
                page = reopen()
                compare(page.machineFilter.current, used[i])
                app.disconnect()
                page = reopen()
                compare(page.machineFilter.current, used[i], "disconnected")
            }
            // Found, but not connected
            app.use("rower", false)
            app.disconnect()
            restart(data.modern)
            page = openSettings()
            compare(page.machineFilter.current, "bike", "after a restart")
        }

        function test_choice_is_kept_data() { return looks() }
        function test_choice_is_kept(data) {
            start(data, "bike")
            var page = openSettings()
            tapChip(page, "elliptical")
            compare(openTiles().machineFilter.current, "elliptical", "the tiles page has the same chip")
            host.navigateBack()
            settled()
            page = reopen()
            compare(page.machineFilter.current, "elliptical")
            app.disconnect()
            restart(data.modern)
            page = openSettings()
            compare(page.machineFilter.current, "elliptical")
            compareValues(pick(values(page)), stored, "after a restart")

            // Another machine brings its own chip
            app.use("treadmill", true)
            page = reopen()
            compare(page.machineFilter.current, "treadmill")
            // The chip of the own machine: nothing is kept
            app.use("bike", true)
            page = reopen()
            tapChip(page, "bike")
            compare(page.machineFilter.settings.settings_machine, "")
        }
        function pick(all) {
            var list = {}
            for (var key in stored)
                list[key] = all[key]
            return list
        }
    }
}
