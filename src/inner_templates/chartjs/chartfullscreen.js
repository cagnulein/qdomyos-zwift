// Full screen charts (chartjs/chart.htm and the workout history, previewchart/chart.htm, with
// chartfullscreen.css): a button in the top-left corner of every chart card spreads the card over
// the whole page; there the shown charts go one after another with a swipe, or by themselves after a
// tap on the counter "i / N" in the other corner, and the button or the back key (ChartJsTest.qml,
// PreviewChart.qml: handleBack) bring the page back.
// The charts come through qzcharttheme.js (create, restyle), which calls prepare/chartChanged.
// The app learns the state from a 'chartfullscreen' message to QZ (main_ws_manager.js), not from
// the page title: the iOS web view of Qt 5.15 sends titleChanged only when a load ends.
// Plain ES5.
(function () {
    var ICON_EXPAND = 'M7 14H5v5h5v-2H7v-3zm-2-4h2V7h3V5H5v5zm12 7h-3v2h5v-5h-2v3zM14 5v2h3v3h2V5h-5z';
    var ICON_COLLAPSE = 'M5 16h3v3h2v-5H5v2zm3-8H5v2h5V5H8v3zm6 11h2v-3h3v-2h-5v5zm2-11V5h-2v5h5V8h-3z';
    var ICON_PLAY = 'M8 5v14l11-7z';
    var ICON_PAUSE = 'M6 19h4V5H6v14zm8-14v14h4V5h-4z';
    var SWIPE_MIN_PX = 60;
    var SWIPE_MAX_MS = 800;
    var TOAST_MS = 3000;
    var BUTTON_ROW_PX = 36; // the height of the button (chartfullscreen.css)
    var BIG_BUTTON_PX = 48; // and on a spread chart
    var BASE_FONT_PX = 12;  // Chart.js default font size, the one the page's charts use
    var LINE = 1.2;         // Chart.js default line height of the title and the labels
    var TITLE_TOP_PX = 14;  // above the title: its text in the middle of the 36 px button
    var TITLE_BOTTOM_PX = 12;
    // room kept free on each side of the centred title of a spread chart: the button (48 px) on the
    // left, the counter with its play / pause icon on the right; more when that is wider (titleSide())
    var TITLE_SIDE_PX = 104;
    var COUNTER_EDGE_PX = 8; // from the counter to the edge of the screen (chartfullscreen.css)
    var TITLE_EDGE_PX = 12; // the same for a title in the row below them
    var CYCLE_KEY = 'chart_auto_advance_seconds'; // General UI Options, 1 to 60
    var CYCLE_DEFAULT_S = 5;
    var CYCLE_RETRY_MS = 1000; // the next chart still grows: it is not spread yet
    var measure = null;     // a 2d context to measure the title

    var current = null;     // the spread card
    var saved = [];         // [{obj, key, had, value}] the options changed for the big look
    var toastTimer = null;
    var touch = null;
    var cycling = false;    // the charts switch by themselves: always off when the full screen opens
    var cycleTimer = null;
    var cycleSeconds = CYCLE_DEFAULT_S;
    var held = false;       // a finger is on the screen: the chart under it stays

    function tr(key, fallback) {
        return window.qzTranslate ? window.qzTranslate(key, fallback) : fallback;
    }

    // the cards in the order the page shows them: the workout history puts every chart in a
    // <section> and orders them with CSS order (Workout History Charts in the settings), not in
    // the markup, so the swipe and the "i / N" counter follow that order
    function cards() {
        var list = [];
        var canvases = document.querySelectorAll('canvas[id^="canvas"]');
        for (var i = 0; i < canvases.length; i++) {
            if (canvases[i].parentNode)
                list.push({ card: canvases[i].parentNode, order: sectionOrder(canvases[i]), index: i });
        }
        list.sort(function (a, b) { return a.order - b.order || a.index - b.index; });
        return list.map(function (item) { return item.card; });
    }

    // CSS order of the <section> around the element; 0 without one (the live charts page)
    function sectionOrder(el) {
        for (; el && el !== document.body; el = el.parentNode) {
            if (el.tagName === 'SECTION')
                return Number(window.getComputedStyle(el).order) || 0;
        }
        return 0;
    }

    // a card the page shows: not inside a hidden box (display: none, or height 0 as the
    // resistance charts of the workout history without resistance), and its chart is made
    function shown(card) {
        if (card !== current && card.offsetParent === null)
            return false;
        for (var el = card; el && el !== document.body; el = el.parentNode) {
            var style = el.style;
            if (style && (style.display === 'none' || style.height === '0' || style.height === '0px'))
                return false;
        }
        return !!chartOf(card);
    }

    function chartOf(card) {
        var canvas = card.querySelector('canvas');
        return canvas && window.Chart && Chart.getChart ? Chart.getChart(canvas) : null;
    }

    // the chart still grows (its first animation): the end of that animation saves its picture
    // for the mail (animation.onComplete), and a spread chart would go there big
    function growing(chart) {
        return !!(chart && Chart.animator && Chart.animator.running(chart));
    }

    function iconSvg(path) {
        return '<svg viewBox="0 0 24 24" width="24" height="24" aria-hidden="true"><path fill="currentColor" d="' +
               path + '"/></svg>';
    }

    function updateButton(card) {
        var button = card.querySelector('.qz-fs-button');
        if (!button)
            return;
        var on = card === current;
        button.innerHTML = iconSvg(on ? ICON_COLLAPSE : ICON_EXPAND);
        button.setAttribute('aria-label', on ? tr('chart.exitFullScreen', 'Exit full screen')
                                             : tr('chart.fullScreen', 'Full screen'));
    }

    function addButtons() {
        cards().forEach(function (card) {
            if (card.querySelector('.qz-fs-button'))
                return;
            card.classList.add('qz-fs-card');
            var button = document.createElement('button');
            button.type = 'button';
            button.className = 'qz-fs-button';
            // not in the summary picture of the workout mail (html2canvas)
            button.setAttribute('data-html2canvas-ignore', 'true');
            button.addEventListener('click', function (e) {
                e.stopPropagation();
                if (growing(chartOf(card)))
                    return;
                if (current === card)
                    exit();
                else
                    enter(card, true);
            });
            card.appendChild(button);
            updateButton(card);
        });
    }

    // The changes are kept as paths from the options root, not as the objects: Chart.js
    // merges the scales into new objects on every update, the old ones are not drawn any more
    function setPath(options, path, value) {
        var obj = options;
        for (var i = 0; i < path.length - 1; i++) {
            if (!obj[path[i]] || typeof obj[path[i]] !== 'object')
                obj[path[i]] = {};
            obj = obj[path[i]];
        }
        var key = path[path.length - 1];
        saved.push({ path: path, had: Object.prototype.hasOwnProperty.call(obj, key), value: obj[key] });
        obj[key] = value;
    }

    function restoreOptions(options) {
        for (var i = saved.length - 1; i >= 0 && options; i--) {
            var s = saved[i];
            var obj = options;
            for (var j = 0; obj && j < s.path.length - 1; j++)
                obj = obj[s.path[j]];
            if (!obj || typeof obj !== 'object')
                continue;
            var key = s.path[s.path.length - 1];
            if (s.had)
                obj[key] = s.value;
            else
                delete obj[key];
        }
        saved = [];
    }

    // the spread chart fills the screen (no aspect ratio) with fonts readable from the
    // treadmill. Works on the raw options (chart.config.options, as qzcharttheme.js does),
    // only the sizes: the theme keeps its colours and weights in the same objects
    function bigOptions(options) {
        var side = Math.min(window.innerWidth, window.innerHeight);
        var tick = Math.max(14, Math.min(28, Math.round(side / 24)));
        setPath(options, ['maintainAspectRatio'], false);
        var scales = options.scales || {};
        Object.keys(scales).forEach(function (id) {
            var scale = scales[id];
            if (!scale || typeof scale !== 'object')
                return;
            setPath(options, ['scales', id, 'ticks', 'font', 'size'], tick);
            // the big labels side by side, some skipped: turned ones (Chart.js turns what does not fit)
            // went off the bottom edge with the negative padding below (the empty heart rate chart
            // of the workout history: 11 labels turned by 46 degrees)
            setPath(options, ['scales', id, 'ticks', 'maxRotation'], 0);
            // zone names drawn inside the chart (a negative padding in px) grow with the font
            var padding = scale.ticks && scale.ticks.padding; // raw options: ticks may be missing
            if (typeof padding === 'number' && padding < 0)
                setPath(options, ['scales', id, 'ticks', 'padding'], Math.round(padding * tick / BASE_FONT_PX));
            if (scale.title && scale.title.display)
                setPath(options, ['scales', id, 'title', 'font', 'size'], tick);
        });
        var below = bigTitle(options, tick);
        // the title row for the big button and the big fonts set above
        var room = titleRoom(options, BIG_BUTTON_PX, below);
        setPath(options, room.path, room.value);
        setPath(options, ['plugins', 'legend', 'labels', 'font', 'size'], tick);
        // the values under a held finger, readable as the axes
        setPath(options, ['plugins', 'tooltip', 'titleFont', 'size'], tick);
        setPath(options, ['plugins', 'tooltip', 'bodyFont', 'size'], tick);
    }

    // Android draws the text of the counter larger with the font size of the phone, not that of the
    // canvas: the width as it is on the screen
    function titleSide() {
        var counter = document.getElementById('qz_fs_counter');
        var width = counter ? counter.offsetWidth : 0; // 0 while it is hidden
        return Math.max(TITLE_SIDE_PX, width + COUNTER_EDGE_PX + 4);
    }

    // the title of the spread chart, 1.2 times the labels; one that does not fit between the button
    // and the counter (the uk "Peloton Resistance vs Target Peloton Resistance" went under both)
    // gets smaller, down to the size of the labels, then goes on two lines: Chart.js does not wrap it.
    // One that is still too wide (a narrow phone in portrait) goes in the row below them: true then
    function bigTitle(options, tick) {
        var size = Math.round(tick * 1.2);
        var below = false;
        var title = options.plugins && options.plugins.title;
        var text = title && title.display ? title.text : null;
        if (typeof text === 'string' && text.length) {
            var font = title.font || {};
            var family = font.family || (Chart.defaults.font && Chart.defaults.font.family) || 'sans-serif';
            var weight = font.weight || 'bold'; // Chart.js default of the title
            if (!measure)
                measure = document.createElement('canvas').getContext('2d');
            var width = function (t) {
                measure.font = weight + ' ' + size + 'px ' + family;
                return measure.measureText(t).width;
            };
            var lines = null;
            var fits = function (room) {
                size = Math.round(tick * 1.2);
                var full = width(text);
                if (full > room)
                    size = Math.max(tick, Math.floor(size * room / full));
                lines = width(text) > room ? twoLines(text, width) : null;
                return (lines ? Math.max(width(lines[0]), width(lines[1])) : width(text)) <= room;
            };
            below = !fits(window.innerWidth - 2 * titleSide());
            if (below)
                fits(window.innerWidth - 2 * TITLE_EDGE_PX);
            if (lines)
                setPath(options, ['plugins', 'title', 'text'], lines);
        }
        setPath(options, ['plugins', 'title', 'font', 'size'], size);
        return below;
    }

    // the text split at the space that makes the longer of the two lines the shortest; null
    // without a space
    function twoLines(text, width) {
        var best = null;
        var bestWidth = 0;
        for (var i = text.indexOf(' '); i > 0; i = text.indexOf(' ', i + 1)) {
            var lines = [text.slice(0, i), text.slice(i + 1)];
            var w = Math.max(width(lines[0]), width(lines[1]));
            if (!best || w < bestWidth) {
                best = lines;
                bestWidth = w;
            }
        }
        return best;
    }

    // The y labels drawn inside the chart (a negative padding) and aligned to the end of their tick
    // stand above it: the top one (the zone name of the heart rate and power charts) rises over the
    // plot area into the title row. The size of the biggest such label, 0 without any
    function labelAbovePx(options) {
        var scales = options.scales || {};
        var px = 0;
        Object.keys(scales).forEach(function (id) {
            var scale = scales[id];
            var ticks = scale && scale.ticks;
            var vertical = id.charAt(0) === 'y' || scale && (scale.axis === 'y' ||
                scale.position === 'left' || scale.position === 'right');
            if (vertical && ticks && ticks.align === 'end' && ticks.padding < 0)
                px = Math.max(px, ticks.font && ticks.font.size || BASE_FONT_PX);
        });
        return px;
    }

    // The button sits in the title row: the plot area starts one such label below the button, so
    // the label rising from it stays clear (the empty heart rate chart put "zone 5" under the button).
    // The values for a button of buttonPx with the fonts the options have now; titleBelow: the title
    // is in the row under the button
    function titleRoom(options, buttonPx, titleBelow) {
        var label = labelAbovePx(options);
        var below = label ? Math.ceil(LINE * label) + 2 : 0;
        var title = options.plugins && options.plugins.title;
        if (!(title && title.display))
            return { path: ['layout', 'padding'], value: { top: buttonPx + below } };
        var size = title.font && title.font.size || BASE_FONT_PX;
        var lines = Array.isArray(title.text) ? title.text.length : 1;
        var top = titleBelow ? buttonPx : TITLE_TOP_PX;
        var bottom = Math.max(TITLE_BOTTOM_PX, titleBelow ? below : 0,
                              Math.ceil(buttonPx + below - top - LINE * size * lines));
        return { path: ['plugins', 'title', 'padding'], value: { top: top, bottom: bottom } };
    }

    // the page look, set on the options as they come (every chart of the page has the button)
    function roomForButton(options) {
        var room = titleRoom(options, BUTTON_ROW_PX);
        var obj = options;
        for (var i = 0; i < room.path.length - 1; i++) {
            if (!obj[room.path[i]])
                obj[room.path[i]] = {};
            obj = obj[room.path[i]];
        }
        obj[room.path[room.path.length - 1]] = room.value;
    }

    function redraw(chart) {
        if (!chart)
            return;
        // update first: resize() sizes by the options resolved at the last update
        chart.update('none');
        chart.resize();
    }

    function showToast(text) {
        var toast = document.getElementById('qz_fs_toast');
        if (!toast) {
            toast = document.createElement('div');
            toast.id = 'qz_fs_toast';
            toast.setAttribute('data-html2canvas-ignore', 'true');
            document.body.appendChild(toast);
        }
        toast.textContent = text;
        toast.classList.add('on');
        clearTimeout(toastTimer);
        toastTimer = setTimeout(function () { toast.classList.remove('on'); }, TOAST_MS);
    }

    function hideToast() {
        var toast = document.getElementById('qz_fs_toast');
        clearTimeout(toastTimer);
        if (toast)
            toast.classList.remove('on');
    }

    // "i / N" with the play or pause icon, a button that starts and stops the automatic switching;
    // hidden with a single chart. A live refresh comes here every time, so the button stays the
    // same element (a screen reader keeps its focus) and only what changed is written
    function updateCounter() {
        var counter = document.getElementById('qz_fs_counter');
        if (!counter) {
            counter = document.createElement('button');
            counter.type = 'button';
            counter.id = 'qz_fs_counter';
            counter.setAttribute('data-html2canvas-ignore', 'true');
            counter.innerHTML = '<span></span><span></span>';
            counter.addEventListener('click', function (e) {
                e.stopPropagation();
                if (cycling)
                    stopCycle();
                else
                    startCycle();
                updateCounter();
            });
            document.body.appendChild(counter);
        }
        var list = cards().filter(shown);
        var many = !!current && list.length > 1;
        if (!many)
            stopCycle();
        counter.classList[many ? 'add' : 'remove']('on');
        var place = many ? (list.indexOf(current) + 1) + ' / ' + list.length : '';
        var icon = cycling ? 'pause' : 'play';
        if (counter.getAttribute('data-icon') !== icon) {
            counter.setAttribute('data-icon', icon);
            counter.firstChild.innerHTML = iconSvg(cycling ? ICON_PAUSE : ICON_PLAY);
        }
        if (counter.lastChild.textContent !== place)
            counter.lastChild.textContent = place;
        var label = (cycling ? tr('chart.stopAutoSwitch', 'Stop switching charts automatically')
                             : tr('chart.startAutoSwitch', 'Switch charts automatically')) + ', ' + place;
        if (counter.getAttribute('aria-label') !== label)
            counter.setAttribute('aria-label', label);
    }

    // the next chart after the period; every call starts the period again (a swipe, a finger lifted).
    // Not while the page is hidden (QZ in the background): nobody sees the charts
    function scheduleCycle(ms) {
        clearTimeout(cycleTimer);
        cycleTimer = null;
        if (!cycling || held || document.hidden)
            return;
        cycleTimer = setTimeout(function () {
            cycleTimer = null;
            if (!step(1))
                scheduleCycle(CYCLE_RETRY_MS);
        }, ms || cycleSeconds * 1000);
    }

    function startCycle() {
        cycling = true;
        hideToast(); // the hint about the swipe
        scheduleCycle();
        askCycleSeconds();
    }

    function stopCycle() {
        cycling = false;
        clearTimeout(cycleTimer);
        cycleTimer = null;
    }

    // the period from the settings, asked at every start; the last known one runs until the answer
    function askCycleSeconds() {
        if (typeof MainWSQueueElement !== 'function')
            return;
        new MainWSQueueElement({
            msg: 'getsettings',
            content: { keys: [CYCLE_KEY] }
        }, function (msg) {
            // not the answer to another request of the page
            return msg.msg === 'R_getsettings' && msg.content && CYCLE_KEY in msg.content ? msg.content : null;
        }, 5000, 1).enqueue().then(function (settings) {
            var seconds = Number(settings[CYCLE_KEY]); // null (0 here) until it is saved for the first time
            seconds = seconds >= 1 ? Math.min(60, seconds) : CYCLE_DEFAULT_S;
            if (seconds === cycleSeconds)
                return;
            cycleSeconds = seconds;
            scheduleCycle();
        }).catch(function (err) {
            console.error('Error is ' + err);
        });
    }

    // the app folds its header while a chart is spread (ChartJsTest.qml, PreviewChart.qml). A
    // message waits in the queue until the socket is open; each one is taken off by its own answer
    // (QZ sends the state back), not by that of the other state
    function tellApp(fullscreen) {
        if (typeof MainWSQueueElement !== 'function')
            return;
        new MainWSQueueElement({
            msg: 'chartfullscreen',
            content: fullscreen
        }, function (msg) {
            return msg.msg === 'R_chartfullscreen' && msg.content === fullscreen ? {} : null;
        }, 15000, 1).enqueue().catch(function (err) {
            console.error('Error is ' + err);
        });
    }

    function enter(card, hint) {
        var was = !!current;
        // every card has its own exit button: the focus of the page goes along
        var focused = was && document.activeElement === current.querySelector('.qz-fs-button');
        if (current && current !== card)
            leave(current);
        current = card;
        card.classList.add('qz-fs-on');
        document.documentElement.classList.add('qz-fs');
        updateCounter(); // first: the title gets the room the counter leaves
        var chart = chartOf(card);
        if (chart)
            bigOptions(chart.config.options);
        redraw(chart);
        updateButton(card);
        if (focused)
            card.querySelector('.qz-fs-button').focus();
        scheduleCycle();
        // the live charts page skips the refreshes of a chart off screen (dochart.js): this one is on
        // screen now, with the points of the moment it was last seen
        if (typeof window.drawPendingLive === 'function')
            window.drawPendingLive();
        if (!was)
            tellApp(true);
        if (hint && cards().filter(shown).length > 1)
            showToast(tr('chart.swipeHint', 'Swipe left or right to switch charts'));
    }

    // the card back in the page, the options as the page made them
    function leave(card) {
        card.classList.remove('qz-fs-on');
        current = null;
        var chart = chartOf(card);
        restoreOptions(chart && chart.config.options);
        // no tooltip of the finger that swiped the card away: an update replays the last event
        // of the chart, a mouseout drops it and the tooltip (Chart.js 3)
        if (chart && chart.canvas)
            chart.canvas.dispatchEvent(new MouseEvent('mouseout'));
        redraw(chart);
        updateButton(card);
    }

    function exit() {
        if (!current)
            return;
        var card = current;
        stopCycle();
        leave(card);
        document.documentElement.classList.remove('qz-fs');
        hideToast();
        updateCounter();
        tellApp(false);
        // back where it was in the page, not at the top
        if (card.scrollIntoView)
            card.scrollIntoView();
    }

    // true when another chart is spread now
    function step(delta) {
        if (!current)
            return false;
        var list = cards().filter(shown);
        if (list.length < 2)
            return false;
        var i = list.indexOf(current);
        var next = list[(i + delta + list.length) % list.length];
        // not a chart that still grows, as the button (its picture for the mail would go big)
        if (growing(chartOf(next)))
            return false;
        enter(next, false);
        return true;
    }

    // a finger on the screen (it shows the values under it) stops the count, the last one lifted
    // starts the period again. Before the swipe handlers below: a swipe spreads the next chart
    function hold(e) {
        held = e.touches.length > 0;
        scheduleCycle();
    }
    document.addEventListener('touchstart', hold, true);
    document.addEventListener('touchend', hold, true);
    document.addEventListener('touchcancel', hold, true);
    document.addEventListener('visibilitychange', function () { scheduleCycle(); });

    document.addEventListener('touchstart', function (e) {
        if (!current || e.touches.length !== 1) {
            touch = null;
            return;
        }
        touch = { x: e.touches[0].clientX, y: e.touches[0].clientY, t: Date.now() };
    }, true);

    document.addEventListener('touchend', function (e) {
        if (!current || !touch || !e.changedTouches.length)
            return;
        var dx = e.changedTouches[0].clientX - touch.x;
        var dy = e.changedTouches[0].clientY - touch.y;
        var quick = Date.now() - touch.t < SWIPE_MAX_MS;
        touch = null;
        if (quick && Math.abs(dx) >= SWIPE_MIN_PX && Math.abs(dx) > 1.5 * Math.abs(dy))
            step(dx < 0 ? 1 : -1);
    }, true);

    // a turn of the screen: the new size and the fonts for it
    window.addEventListener('resize', function () {
        if (!current)
            return;
        var chart = chartOf(current);
        if (!chart)
            return;
        restoreOptions(chart.config.options);
        bigOptions(chart.config.options);
        redraw(chart);
    });

    document.addEventListener('qz-translations-updated', function () {
        cards().forEach(updateButton);
        if (current)
            updateCounter();
    });

    window.qzChartFullscreen = {
        // qzcharttheme.js before it makes or refreshes the chart of a canvas: a live refresh brings
        // new options, the spread chart gets the big look on them before it is drawn (the old
        // options are dropped with what was saved of them)
        prepare: function (canvas, options) {
            if (!options)
                return;
            roomForButton(options);
            if (current && canvas && canvas.parentNode === current) {
                saved = [];
                bigOptions(options);
            }
        },
        // and after: a new chart may be the first one of its card
        chartChanged: function () {
            addButtons();
            if (current)
                updateCounter();
        },
        // the app's back (ChartJsTest.qml, PreviewChart.qml): true when it closed the full screen
        exit: function () {
            var was = !!current;
            exit();
            return was;
        },
        active: function () {
            return !!current;
        }
    };
})();
