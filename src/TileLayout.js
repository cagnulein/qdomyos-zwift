.pragma library

// Where the tiles of the home page go when a tile may take 1 or 2 cells each way. Pure functions.
// The order of the tiles is a plain list (tile_*_order), a size is [columns, rows]. The places are not stored: they come
// from the list, the sizes and the number of columns, so a turn of the page only runs place() again

// The size a tile really gets: never wider than the page. The stored one is kept for a wider page
function fitted(size, columns) {
    return [Math.max(1, Math.min(size[0], columns)), Math.max(1, size[1])]
}

function isFree(taken, columns, col, row, w, h) {
    if (col + w > columns)
        return false
    for (var r = row; r < row + h; r++)
        for (var c = col; c < col + w; c++)
            if (taken[r * columns + c])
                return false
    return true
}

// The places of the tiles, in the order of the list: [{ col, row, w, h }]. Each tile takes the first place it fits,
// looking from the top, so a small tile fills the hole left before a wide one. 1x1 tiles only: a plain grid
function place(sizes, columns) {
    var taken = {}, out = [], from = 0
    for (var i = 0; i < sizes.length; i++) {
        var s = fitted(sizes[i], columns)
        // the first cell that may be free: 1x1 tiles do not walk the whole page each time
        while (taken[from])
            from++
        var at = from
        while (!isFree(taken, columns, at % columns, Math.floor(at / columns), s[0], s[1]))
            at++
        var p = { col: at % columns, row: Math.floor(at / columns), w: s[0], h: s[1] }
        for (var r = p.row; r < p.row + p.h; r++)
            for (var c = p.col; c < p.col + p.w; c++)
                taken[r * columns + c] = true
        out.push(p)
    }
    return out
}

function rows(places) {
    var n = 0
    for (var i = 0; i < places.length; i++)
        n = Math.max(n, places[i].row + places[i].h)
    return n
}

// The tile over a cell, -1 for an empty one
function tileAt(places, col, row) {
    for (var i = 0; i < places.length; i++) {
        var p = places[i]
        if (col >= p.col && col < p.col + p.w && row >= p.row && row < p.row + p.h)
            return i
    }
    return -1
}

// The indexes from the top left to the bottom right: how the eye and a screen reader go. It differs from the list only
// where a tile has filled a hole above
function readingOrder(places) {
    var out = []
    for (var i = 0; i < places.length; i++)
        out.push(i)
    out.sort(function(a, b) { return places[a].row - places[b].row || places[a].col - places[b].col })
    return out
}

// The list with the item taken from one index and put at another, as homeform::moveTile()
function moved(list, from, to) {
    var out = list.slice()
    var one = out.splice(from, 1)[0]
    out.splice(Math.max(0, Math.min(to, out.length)), 0, one)
    return out
}

// The index at which the tile `from` lies under the finger (a cell) once the others have made room, or the nearest one;
// of several, the one that moves it the least. It depends on the cell only, not on what the page shows now: the tiles
// do not go to and fro under a finger that stands still. Below all the tiles: the end of the list
function dropIndex(sizes, columns, from, col, row) {
    if (row >= rows(place(sizes, columns)))
        return sizes.length - 1
    var best = from, bestFar = Infinity
    for (var to = 0; to < sizes.length; to++) {
        var p = place(moved(sizes, from, to), columns)[to]
        var far = Math.max(p.col - col, 0, col - p.col - p.w + 1) + Math.max(p.row - row, 0, row - p.row - p.h + 1)
        if (far < bestFar || (far === bestFar && Math.abs(to - from) < Math.abs(best - from))) {
            best = to
            bestFar = far
        }
    }
    return best
}

// The index a tile needs to grow where it stands. In the last column there is no room on the right: a wider tile would
// go down a row, away from the finger. It takes the place of its left neighbour, which goes after it. The same index
// when there is room, or when the neighbour starts in a row above
function growIndex(sizes, columns, index, size) {
    var s = fitted(size, columns)
    var places = place(sizes, columns), p = places[index]
    if (p.col + s[0] <= columns)
        return index
    var left = tileAt(places, columns - s[0], p.row)
    return left >= 0 && left < index && places[left].row === p.row ? left : index
}
