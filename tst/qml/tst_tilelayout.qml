import QtQuick 2.12
import QtTest 1.12
import "../../src/TileLayout.js" as TileLayout

// TileLayout.js: where the tiles of the home page go when some of them take more than one cell.
// Run: qmltestrunner -input tst/qml   (QT_QPA_PLATFORM=offscreen)
TestCase {
    name: "TileLayout"

    // "2x1 1x1" as the sizes of the list
    function sizes(text) {
        return text === "" ? [] : text.split(" ").map(function(s) { return s.split("x").map(Number) })
    }
    // the page as text: a letter for each tile of the list, a dot for an empty cell, "/" between the rows
    function page(text, columns) {
        var places = TileLayout.place(sizes(text), columns)
        var out = []
        for (var row = 0; row < TileLayout.rows(places); row++) {
            var line = ""
            for (var col = 0; col < columns; col++) {
                var at = TileLayout.tileAt(places, col, row)
                line += at < 0 ? "." : String.fromCharCode(97 + at)
            }
            out.push(line)
        }
        return out.join("/")
    }

    function test_place_data() {
        return [
            { tag: "none", sizes: "", columns: 2, page: "" },
            { tag: "one cell each: a plain grid", sizes: "1x1 1x1 1x1 1x1 1x1", columns: 2, page: "ab/cd/e." },
            { tag: "wide", sizes: "2x1 1x1 1x1", columns: 2, page: "aa/bc" },
            { tag: "the hole before a wide one is filled", sizes: "1x1 2x1 1x1", columns: 2, page: "ac/bb" },
            { tag: "tall", sizes: "1x2 1x1 1x1", columns: 2, page: "ab/ac" },
            { tag: "large", sizes: "1x1 2x2 1x1 1x1", columns: 3, page: "abb/cbb/d.." },
            { tag: "one column: no wider than the page", sizes: "2x1 1x1 2x2", columns: 1, page: "a/b/c/c" }
        ]
    }
    function test_place(data) {
        compare(page(data.sizes, data.columns), data.page)
    }

    // as page(), with two letters for each cell: its upper and its lower half. "h" is the size 1x0.5
    function halves(text, columns) {
        var places = TileLayout.place(sizes(text.split("h").join("1x0.5")), columns)
        var out = []
        for (var row = 0; row < TileLayout.rows(places); row++) {
            var line = []
            for (var col = 0; col < columns; col++) {
                line.push([0, 0.5].map(function(half) {
                    var at = TileLayout.tileAt(places, col, row + half)
                    return at < 0 ? "." : String.fromCharCode(97 + at)
                }).join(""))
            }
            out.push(line.join(" "))
        }
        return out.join("/")
    }
    function test_halves_data() {
        return [
            { tag: "one: the lower half stays empty", sizes: "h 1x1 1x1", columns: 2, page: "a. bb/cc .." },
            { tag: "two in a row: one under the other", sizes: "h h 1x1", columns: 2, page: "ab cc" },
            { tag: "three", sizes: "h h h 1x1", columns: 2, page: "ab c./dd .." },
            { tag: "four", sizes: "h h h h 1x1", columns: 2, page: "ab cd/ee .." },
            { tag: "apart: none goes to the other", sizes: "h 1x1 h 1x1", columns: 2, page: "a. bb/c. dd" },
            { tag: "the hole before a wide one takes a pair", sizes: "1x1 2x1 h h", columns: 2, page: "aa cd/bb bb" },
            { tag: "beside a tall one", sizes: "1x2 h h h", columns: 2, page: "aa bc/aa d." },
            { tag: "one column", sizes: "h h h 2x1", columns: 1, page: "ab/c./dd" }
        ]
    }
    function test_halves(data) {
        compare(halves(data.sizes, data.columns), data.page)
    }

    function test_halves_order_and_drop() {
        var pair = sizes("1x0.5 1x0.5 1x1 1x1")
        // a row of the page: the upper half, its neighbour, then the lower half
        compare(TileLayout.readingOrder(TileLayout.place(pair, 2)), [0, 2, 1, 3])
        compare(TileLayout.rows(TileLayout.place(sizes("1x0.5"), 2)), 1)
        // a half tile under a lone one: the finger over its empty lower half
        var apart = sizes("1x0.5 1x1 1x1 1x1 1x0.5")
        compare(TileLayout.dropIndex(apart, 2, 4, 0, 0.5), 1)
        // over itself it stays, in the lower half of its cell too
        compare(TileLayout.dropIndex(apart, 2, 4, 0, 2), 4)
        compare(TileLayout.dropIndex(apart, 2, 4, 0, 2.5), 4)
        // the lower half of a cell means nothing on a page without half tiles
        var plain = sizes("1x1 2x1 1x1 1x2 1x1")
        for (var from = 0; from < 5; from++)
            for (var row = 0; row < 5; row++)
                for (var col = 0; col < 2; col++)
                    compare(TileLayout.dropIndex(plain, 2, from, col, row + 0.5), TileLayout.dropIndex(plain, 2, from, col, row))
        // to half a row and back: the tile keeps its place in the list
        compare(TileLayout.growIndex(pair, 2, 1, [1, 1]), 1)
        compare(TileLayout.growIndex(pair, 2, 3, [1, 0.5]), 3)
        // the lower half of the last column goes to the next row when it grows, its neighbours stay
        compare(TileLayout.growIndex(sizes("1x0.5 1x0.5 1x0.5 1x0.5"), 2, 3, [2, 1]), 3)
    }

    function test_readingOrder() {
        // "ac/bb": the third tile stands beside the first one
        compare(TileLayout.readingOrder(TileLayout.place(sizes("1x1 2x1 1x1"), 2)), [0, 2, 1])
    }

    function test_dropIndex() {
        var list = sizes("1x1 1x1 1x1 1x1")
        // one cell each: the number of the cell
        for (var cell = 0; cell < 4; cell++)
            compare(TileLayout.dropIndex(list, 2, 0, cell % 2, Math.floor(cell / 2)), cell)
        // a finger over the tile itself does not move it
        compare(TileLayout.dropIndex(sizes("1x1 2x1 1x1"), 2, 1, 1, 1), 1)
        // under all the tiles: the last place, in every column
        compare(TileLayout.dropIndex(list, 2, 0, 1, 9), 3)
        compare(TileLayout.dropIndex(list, 2, 0, 0, 2), 3)
        compare(TileLayout.dropIndex(sizes("2x1 1x1 1x1 1x1 1x1"), 2, 1, 0, 3), 4)
    }

    function test_growIndex() {
        var list = sizes("1x1 1x1 1x1 1x1")
        // there is room on the right
        compare(TileLayout.growIndex(list, 2, 2, [2, 1]), 2)
        // the last column: the place of the left neighbour, so the tile stays in its row
        compare(TileLayout.growIndex(list, 2, 3, [2, 1]), 2)
        compare(TileLayout.growIndex(list, 2, 3, [1, 2]), 3)
        // one column: the page has no wider tiles
        compare(TileLayout.growIndex(list, 1, 3, [2, 1]), 3)
        // the left neighbour starts in the row above
        compare(TileLayout.growIndex(sizes("1x2 1x1 1x1"), 2, 2, [2, 1]), 2)
    }
}
