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
