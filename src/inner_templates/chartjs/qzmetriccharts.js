// The metrics of a workout - power, speed, incline, resistance,
// cadence - each on its own small chart with its own scale, one under another. The chips at
// the top right ("On one chart:") put the selected metrics (two or more) together on one shared
// chart above the others; the choice is kept per page. The workout preview and the workout editor give it
// their prepared metrics:
//
//   var charts = QzMetricCharts.create(host, { storageKey: 'qz.workoutpreview.together' });
//   charts.update({ totalSeconds: 1800, series: [{ key: 'power', label: 'Power', unit: 'W',
//       color: '#3b82f6', points: [{ x: 0, y: 150 }, ...] }, ...] });
//
// A series: key, label, unit, color ('#rrggbb'), points ({x seconds, y; openEnded and
// segmentLabel of an open ended step}), stepped, floor - values below it mean "not set" and
// leave a gap (0 by default, the incline goes down to -50); axisTitle - the title of its scale
// ("label (unit)" by default); beginAtZero - false for a scale fitted to the values (by default
// a scale starts at zero unless the floor is below it); zones - [{from, color}] by rising from: alone on
// its chart the area is in the colours of the zones, as on the chart tiles (ChartTile.qml), with a thin
// edge on top of each step. A series without a set value is not drawn.
// Options: storageKey (localStorage - per page origin, and the app gives its inner
// server a new port at every start, so the choice lasts while the app runs); colors() - {tick,
// grid, title} of the axes, {outline, tonal} of the chips, surface - the card, muted - the grey of
// the lowest zone (a light page by default; the workout editor gives the ink of its page); timeTitle() -
// the title of the time axis under the last chart; caption() - the words before the chips;
// fitHeight() - the height in px the charts and the chips have to fit in: when the charts, each
// no lower than BOX_MIN, do not fit, every metric is drawn on one shared chart until a chip is
// tapped (a phone held sideways); without it the page scrolls. make(ctx, config) and
// restyle(chart, config) - how the page makes a chart and takes a redraw in place (the workout
// preview gives qzChartTheme's, which theme the charts in the modern look and leave them as they
// are in the classic one; new Chart by default). refresh() of the
// returned object draws the charts and chips again in the current colours (the theme changed).
(function () {
    var BOX_MIN = 140, BOX_GAP = 8, BAR_HEIGHT = 40;
    // Spacing by margins, not the flex gap: the WebView of the older Android consoles predates
    // Chrome 84, which brought gap to flex (the API 30 emulator has WebView 83)
    var STYLE = ''
        + '.qzmc-host{display:flex;flex-direction:column;min-height:0}'
        + '.qzmc-bar{display:flex;flex-wrap:wrap;justify-content:flex-end;align-items:center;margin:-4px 0 4px}'
        + '.qzmc-bar>*{margin:4px 0 4px 8px}'
        + '.qzmc-bar:empty{display:none}'
        + '.qzmc-caption{font-size:13px;opacity:.7;margin-right:2px}'
        // Material 3 filter chips: 32px high, corner 8px, an outline when off, a tonal fill and a
        // check when on; the touch area reaches 8px above and below the chip
        + '.qzmc-chip{position:relative;display:inline-flex;align-items:center;height:32px;padding:0 12px 0 8px;'
        + 'border:1px solid var(--qzmc-outline);border-radius:8px;background:transparent;color:inherit;font-family:inherit;font-size:14px;font-weight:500;line-height:1;'
        + 'cursor:pointer;white-space:nowrap;-webkit-tap-highlight-color:transparent}'
        + '.qzmc-chip:hover{border-color:var(--qzmc-outline)}'
        // a tapped chip stays and keeps the focus: no ring around it (Chrome 86 to 89 draws one); the ring
        // of a keyboard is left as it is. qz-webview: ok - Chrome 86; for the older ones see injectStyle()
        + '.qzmc-chip:focus:not(:focus-visible){outline:none}'
        + '.qzmc-chip::after{content:"";position:absolute;left:0;right:0;top:-8px;bottom:-8px}'
        + '.qzmc-dot{width:10px;height:10px;border-radius:50%;margin:0 2px}'
        + '.qzmc-check{display:none;width:18px;height:18px}'
        + '.qzmc-chip>:last-child{margin-left:6px}'
        + '.qzmc-chip[aria-pressed="true"]{border-color:transparent;background:var(--qzmc-tonal)}'
        + '.qzmc-chip[aria-pressed="true"] .qzmc-dot{display:none}'
        + '.qzmc-chip[aria-pressed="true"] .qzmc-check{display:block}'
        + '.qzmc-list{display:flex;flex-direction:column;flex:1 1 auto;min-height:0}'
        + '.qzmc-box{position:relative;flex:1 1 0;min-height:' + BOX_MIN + 'px}'
        + '.qzmc-box+.qzmc-box{margin-top:' + BOX_GAP + 'px}'
        // a single chart (one metric, or all of them shared) takes the view however low it is,
        // as the one chart did before (a phone held sideways leaves less than 140px)
        + '.qzmc-single .qzmc-box{min-height:0}'
        + '.qzmc-box canvas{width:100%!important;height:100%!important}';

    function injectStyle() {
        if (document.getElementById('qzmc-style')) {
            return;
        }
        var style = document.createElement('style');
        style.id = 'qzmc-style';
        style.textContent = STYLE;
        // A WebView without :focus-visible (older than Chrome 86) drops the rule above for a tapped chip:
        // no ring at all there
        // qz-webview: ok - Chrome 86; only asked for here, an older WebView answers no
        if (!(window.CSS && CSS.supports && CSS.supports('selector(:focus-visible)'))) {
            style.textContent += '.qzmc-chip:focus{outline:none}';
        }
        document.head.appendChild(style);
    }

    function clock(seconds) {
        var s = Math.round(seconds), h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60);
        function two(n) { return (n < 10 ? '0' : '') + n; }
        return (h ? h + ':' + two(m) : m) + ':' + two(s % 60);
    }

    // Round minutes for the marks of the time axis: by itself Chart.js takes round numbers of seconds,
    // 1000 s is a mark at 16:40. A mark needs 46px, 60px with hours
    var TIME_STEPS = [5, 10, 15, 30, 60, 120, 300, 600, 900, 1200, 1800, 3600, 7200, 10800, 14400, 21600, 43200, 86400];

    function timeTicks(axis) {
        var length = axis.max - axis.min;
        if (!(length > 0) || !(axis.width > 0)) {
            return;
        }
        var most = Math.max(2, axis.width / (axis.max >= 3600 ? 60 : 46));
        var step = TIME_STEPS.filter(function (s) { return length / s <= most; })[0];
        if (!step) {
            return;
        }
        var ticks = [];
        for (var t = Math.ceil(axis.min / step) * step; t <= axis.max; t += step) {
            ticks.push({ value: t });
        }
        axis.ticks = ticks;
    }

    // [r, g, b] of a CSS colour, a name too: the canvas gives it back as "#rrggbb"
    function rgb(color) {
        var ctx = document.createElement('canvas').getContext('2d');
        ctx.fillStyle = color;
        var hex = ctx.fillStyle;
        return [1, 3, 5].map(function (i) { return parseInt(hex.substr(i, 2), 16); });
    }

    function luminance(c) {
        var l = c.map(function (v) {
            v /= 255;
            return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        });
        return 0.2126 * l[0] + 0.7152 * l[1] + 0.0722 * l[2];
    }

    // The colour moved to black on a light card, to white on a dark one, until it is 3:1 on the card
    // (WCAG for a graphic): the pale yellow of a zone is lost on white
    function edgeColor(c, card) {
        var base = luminance(card);
        var end = base > 0.18 ? 0 : 255;
        for (var part = 0; part < 1; part += 0.05) {
            var mixed = c.map(function (v) { return Math.round(v + (end - v) * part); });
            var l = luminance(mixed);
            if ((Math.max(l, base) + 0.05) / (Math.min(l, base) + 0.05) >= 3) {
                return mixed;
            }
        }
        return c;
    }

    // The colours of the zones on the card
    function zoneColors(zones, c) {
        var card = rgb(c.surface);
        return zones.map(function (zone) {
            // "white" is the zone below all the others: grey, seen on a card of any theme
            var color = rgb(zone.color === 'white' ? c.muted : zone.color);
            return { from: zone.from, fill: 'rgba(' + color.join(',') + ',0.6)', edge: 'rgb(' + edgeColor(color, card).join(',') + ')' };
        });
    }

    // Draws a dataset with zones: the area in their colours and the edge on top of it. One path for all the parts
    // of a zone: with a segment style of Chart.js for each part, a program that changes every second (a workout
    // saved as a program) took the time of its changes squared
    var zonePainter = {
        id: 'qzZones',
        beforeDatasetsDraw: function (chart) {
            var dataset = chart.data.datasets[0];
            if (!dataset || !dataset.zones) {
                return;
            }
            var zones = dataset.zones, points = dataset.data, area = chart.chartArea, ctx = chart.ctx;
            var xs = chart.scales.x, ys = chart.scales.y;
            var top = points.reduce(function (most, p) { return Math.max(most, p.y || 0); }, 0);

            function has(i) {
                return i < points.length && points[i].y !== null;
            }
            function zoneOf(i) {
                var n = 0;
                while (n + 1 < zones.length && points[i].y >= zones[n + 1].from) {
                    n++;
                }
                return n;
            }
            function to(command, i) {
                ctx[command](xs.getPixelForValue(points[i].x), ys.getPixelForValue(points[i].y));
            }

            // the parts of each zone: from the point first to the point last
            var parts = zones.map(function () { return []; });
            for (var first = 0; first < points.length; first = last) {
                var last = first + 1;
                if (!has(first) || !has(last)) {
                    continue;
                }
                var zone = zoneOf(first);
                while (has(last + 1) && zoneOf(last) === zone) {
                    last++;
                }
                parts[zone].push([first, last]);
            }

            ctx.save();
            ctx.beginPath();
            ctx.rect(area.left, area.top - 1, area.right - area.left, area.bottom - area.top + 1);
            ctx.clip();
            ctx.lineWidth = 1.5;
            parts.forEach(function (list, n) {
                ctx.fillStyle = zones[n].fill;
                ctx.beginPath();
                list.forEach(function (part) {
                    ctx.moveTo(xs.getPixelForValue(points[part[0]].x), area.bottom);
                    for (var i = part[0]; i <= part[1]; i++) {
                        to('lineTo', i);
                    }
                    ctx.lineTo(xs.getPixelForValue(points[part[1]].x), area.bottom);
                    ctx.closePath();
                });
                ctx.fill();
                // The top of a step, not its sides: the sides of short intervals ran together into one block. A
                // ramp changes a little every second and keeps its edge. Dashed on an open ended step
                [false, true].forEach(function (dashed) {
                    ctx.strokeStyle = zones[n].edge;
                    ctx.setLineDash(dashed ? OPEN_ENDED_DASH : []);
                    ctx.beginPath();
                    list.forEach(function (part) {
                        var drawing = false;
                        for (var i = part[0]; i < part[1]; i++) {
                            var side = Math.abs(points[i + 1].y - points[i].y) > top * 0.05;
                            var open = !!(points[i].openEnded || points[i + 1].openEnded);
                            if (side || open !== dashed) {
                                drawing = false;
                                continue;
                            }
                            if (!drawing) {
                                to('moveTo', i);
                                drawing = true;
                            }
                            to('lineTo', i + 1);
                        }
                    });
                    ctx.stroke();
                });
            });
            ctx.restore();
        }
    };

    var OPEN_ENDED_DASH = [6, 5];

    function openEndedDash(ctx) {
        return (ctx.p0.raw && ctx.p0.raw.openEnded) || (ctx.p1.raw && ctx.p1.raw.openEnded) ? OPEN_ENDED_DASH : undefined;
    }

    function axisTitle(series) {
        if (series.axisTitle) {
            return series.axisTitle;
        }
        return series.unit ? series.label + ' (' + series.unit + ')' : series.label;
    }

    function floorOf(series) {
        return typeof series.floor === 'number' ? series.floor : 0;
    }

    // "Not set" values become gaps; a series with no set value at all is dropped
    function clean(seriesList) {
        var out = [];
        (seriesList || []).forEach(function (series) {
            var floor = floorOf(series);
            var any = false;
            var points = (series.points || []).map(function (p) {
                var y = p && typeof p === 'object' ? p.y : p;
                if (y === null || y === undefined || y === '' || isNaN(Number(y)) || Number(y) < floor) {
                    return Object.assign({}, p, { y: null });
                }
                any = true;
                return p;
            });
            if (any) {
                out.push(Object.assign({}, series, { points: points }));
            }
        });
        return out;
    }

    function readTogether(key) {
        try {
            var v = key && window.localStorage.getItem(key);
            var list = v ? JSON.parse(v) : [];
            return Array.isArray(list) ? list : [];
        } catch (e) {
            return [];
        }
    }

    function writeTogether(key, list) {
        try {
            if (key) {
                window.localStorage.setItem(key, JSON.stringify(list));
            }
        } catch (e) {
            // no storage (private window, preview): the choice lasts while the page is open
        }
    }

    window.QzMetricCharts = {
        create: function (host, options) {
            options = options || {};
            injectStyle();
            host.classList.add('qzmc-host');
            var bar = document.createElement('div');
            bar.className = 'qzmc-bar';
            var list = document.createElement('div');
            list.className = 'qzmc-list';
            host.appendChild(bar);
            host.appendChild(list);

            var together = readTogether(options.storageKey);
            var payload = null;
            // {chart, left, right} for each group of the plan, in its order; left and right - the
            // padding that lines its plot area up with the others (align)
            var charts = [];
            var layout = '';
            // a chip tapped on the forced shared chart of a short view: it is not forced again
            // while the page is open, the choice stands even if the page has to scroll
            var touched = false;

            function colors() {
                return Object.assign({ tick: '#666', grid: 'rgba(0, 0, 0, 0.05)', title: '#666', surface: '#fff', muted: '#666',
                                       outline: '#79747e', tonal: '#e8def8' },
                                     options.colors ? options.colors() : {});
            }

            function timeTitle() {
                return options.timeTitle ? options.timeTitle() : 'Time';
            }

            function make(ctx, config) {
                return options.make ? options.make(ctx, config) : new Chart(ctx, config);
            }

            // The axes of a shared chart: the first keeps the usual id "y", the next ones y1, y2...
            function axisId(i) {
                return i ? 'y' + i : 'y';
            }

            function scales(group, last) {
                var c = colors();
                var result = {
                    x: {
                        type: 'linear',
                        min: 0,
                        afterBuildTicks: timeTicks,
                        grid: { color: c.grid },
                        ticks: { color: c.tick, maxRotation: 0, includeBounds: false, callback: function (v) { return clock(v); } },
                        title: { display: last, text: timeTitle(), color: c.title }
                    }
                };
                // The axis ends with the workout; a mark there only when that is a round time (timeTicks)
                if (payload && typeof payload.totalSeconds === 'number' && payload.totalSeconds > 0) {
                    result.x.max = payload.totalSeconds;
                }
                group.forEach(function (series, i) {
                    var shared = group.length > 1;
                    result[axisId(i)] = {
                        type: 'linear',
                        position: i % 2 ? 'right' : 'left',
                        beginAtZero: series.beginAtZero !== false && floorOf(series) >= 0,
                        grid: i ? { drawOnChartArea: false, color: c.grid } : { color: c.grid },
                        ticks: { color: shared ? series.color : c.tick },
                        title: { display: true, text: axisTitle(series), color: series.color }
                    };
                });
                return result;
            }

            function datasets(group) {
                var shared = group.length > 1;
                return group.map(function (series, i) {
                    var color = series.color || '#3b82f6';
                    var dataset = {
                        label: series.label,
                        unit: series.unit || '',
                        data: series.points,
                        yAxisID: axisId(i),
                        borderColor: color,
                        backgroundColor: color + (shared ? '00' : '22'),
                        fill: !shared,
                        borderWidth: 2,
                        stepped: !!series.stepped,
                        tension: 0,
                        pointRadius: 0,
                        spanGaps: false,
                        segment: { borderDash: openEndedDash }
                    };
                    if (!shared && series.zones && series.zones.length) {
                        // drawn by zonePainter; the point under the finger keeps the colour of the metric
                        dataset.zones = zoneColors(series.zones, colors());
                        dataset.fill = false;
                        dataset.borderWidth = 0;
                        dataset.pointBackgroundColor = color;
                        dataset.pointBorderColor = color;
                    }
                    return dataset;
                });
            }

            function config(group, last) {
                return {
                    type: 'line',
                    plugins: [zonePainter],
                    data: { datasets: datasets(group) },
                    options: {
                        responsive: true,
                        maintainAspectRatio: false,
                        // a new size can change the width of the scales; Chart.js calls onResize
                        // before it lays the chart out again, so the new chartArea is read after it
                        onResize: function () { setTimeout(align, 0); },
                        animation: false,
                        interaction: { mode: 'index', intersect: false },
                        plugins: {
                            legend: { display: false },
                            tooltip: {
                                backgroundColor: 'rgba(0, 0, 0, 0.8)',
                                titleColor: '#fff',
                                bodyColor: '#fff',
                                callbacks: {
                                    title: function (items) { return items.length ? clock(items[0].parsed.x) : ''; },
                                    label: function (item) {
                                        var ds = item.dataset;
                                        // The number as the axis writes it (Chart.js formats ticks
                                        // by the page locale): "9,7", not "9.7", where comma is the
                                        // decimal mark
                                        var value = Math.round(item.parsed.y * 10) / 10;
                                        var text = ds.label + ': ' + value.toLocaleString(item.chart.options.locale);
                                        if (ds.unit) {
                                            text += ' ' + ds.unit;
                                        }
                                        if (item.raw && item.raw.segmentLabel) {
                                            text += ' (' + item.raw.segmentLabel + ')';
                                        }
                                        return text;
                                    }
                                }
                            }
                        },
                        scales: scales(group, last)
                    }
                };
            }

            // The shared chart first (the ticked metrics, when two or more are drawn), then
            // each other metric alone
            function groups(seriesList, keys) {
                var ticked = seriesList.filter(function (s) { return keys.indexOf(s.key) >= 0; });
                var result = [];
                if (ticked.length > 1) {
                    result.push(ticked);
                }
                seriesList.forEach(function (s) {
                    if (ticked.length < 2 || ticked.indexOf(s) < 0) {
                        result.push([s]);
                    }
                });
                return result;
            }

            // The metrics drawn together: the chosen ones, or all of them while the charts of the
            // choice do not fit in fitHeight() and no chip has been tapped on that forced chart
            function shownTogether(seriesList) {
                var count = groups(seriesList, together).length;
                if (!options.fitHeight || touched || count < 2) {
                    return together;
                }
                var room = options.fitHeight() - (bar.offsetHeight || BAR_HEIGHT);
                if (count * BOX_MIN + (count - 1) * BOX_GAP <= room) {
                    return together;
                }
                return seriesList.map(function (s) { return s.key; });
            }

            var CHECK = '<svg class="qzmc-check" viewBox="0 0 24 24" aria-hidden="true">'
                + '<path fill="currentColor" d="M9 16.2 4.8 12l-1.4 1.4L9 19 21 7l-1.4-1.4z"/></svg>';

            // The chips in the bar, one for each metric: {key, button, dot, check}. While the metrics and
            // the words are the same they stay, and only their state and colours change: a chip made anew
            // takes the cursor of the screen reader off the one just pressed (VoiceOver went to the
            // caption before the chips)
            var chips = [];
            var chipsOf = '';
            // the keys the chips show as on: together, or every metric on the forced shared chart
            var shownKeys = together;

            function toggle(key) {
                var on = shownKeys.indexOf(key) >= 0;
                // a tap on the forced shared chart of a short view: from now on the
                // choice stands; it starts from what the chips show (every metric),
                // keeping the saved keys of metrics this workout does not have
                if (shownKeys !== together) {
                    touched = true;
                    together = together.concat(shownKeys.filter(function (k) {
                        return together.indexOf(k) < 0;
                    }));
                }
                together = together.filter(function (k) { return k !== key; });
                if (!on) {
                    together.push(key);
                }
                writeTogether(options.storageKey, together);
                draw(true);
            }

            function makeChip(series) {
                var button = document.createElement('button');
                button.type = 'button';
                button.className = 'qzmc-chip';
                // the name on the button, its text hidden from the screen reader: with a text inside
                // TalkBack reads it in place of the state, the same words for on and off
                button.setAttribute('aria-label', series.label);
                var dot = document.createElement('span');
                dot.className = 'qzmc-dot';
                var text = document.createElement('span');
                text.setAttribute('aria-hidden', 'true');
                text.textContent = series.label;
                button.appendChild(dot);
                button.insertAdjacentHTML('beforeend', CHECK);
                var check = button.lastChild;
                button.appendChild(text);
                button.addEventListener('click', function () { toggle(series.key); });
                bar.appendChild(button);
                return { key: series.key, button: button, dot: dot, check: check };
            }

            function drawBar(seriesList, shown) {
                shownKeys = shown;
                if (seriesList.length < 2) {
                    bar.innerHTML = '';
                    chips = [];
                    chipsOf = '';
                    return;
                }
                var c = colors();
                host.style.setProperty('--qzmc-outline', c.outline);
                host.style.setProperty('--qzmc-tonal', c.tonal);
                var words = options.caption ? options.caption() : 'On one chart:';
                var content = JSON.stringify([words, seriesList.map(function (s) { return [s.key, s.label]; })]);
                if (content !== chipsOf) {
                    chipsOf = content;
                    bar.innerHTML = '';
                    var caption = document.createElement('span');
                    caption.className = 'qzmc-caption';
                    caption.textContent = words;
                    bar.appendChild(caption);
                    chips = seriesList.map(makeChip);
                }
                chips.forEach(function (chip, i) {
                    chip.button.setAttribute('aria-pressed', shown.indexOf(chip.key) >= 0 ? 'true' : 'false');
                    chip.dot.style.backgroundColor = seriesList[i].color;
                    chip.check.style.color = seriesList[i].color;
                });
            }

            // The charts one under another share the time axis: their plot areas start and end
            // at the same x, whatever the width of their scales ("95" against "200", a shared
            // chart with a scale on the right)
            function align() {
                var areas = charts.map(function (c) {
                    var area = c.chart.chartArea;
                    return area ? { left: area.left - c.left, right: c.chart.width - area.right - c.right } : null;
                });
                if (charts.length < 2 || areas.indexOf(null) >= 0) {
                    return;
                }
                var left = Math.max.apply(null, areas.map(function (a) { return a.left; }));
                var right = Math.max.apply(null, areas.map(function (a) { return a.right; }));
                charts.forEach(function (c, i) {
                    var padLeft = left - areas[i].left;
                    var padRight = right - areas[i].right;
                    if (padLeft !== c.left || padRight !== c.right) {
                        c.left = padLeft;
                        c.right = padRight;
                        c.chart.config.options.layout = { padding: { left: padLeft, right: padRight } };
                        c.chart.update('none');
                    }
                });
            }

            function clear() {
                charts.forEach(function (c) { c.chart.destroy(); });
                charts = [];
                list.innerHTML = '';
            }

            // Same metrics in the same charts: the data and scales change in place (the editor
            // redraws on every keystroke); otherwise the charts are made anew
            // layoutOnly: a resize - Chart.js fits its canvases itself, only a new plan is drawn
            function draw(force, layoutOnly) {
                var seriesList = clean(payload ? payload.series : []);
                var shown = shownTogether(seriesList);
                var plan = groups(seriesList, shown);
                var key = plan.map(function (g) { return g.map(function (s) { return s.key; }).join('+'); }).join('|')
                          + '#' + seriesList.map(function (s) { return s.label + s.unit + s.color; }).join(',');
                host.classList.toggle('qzmc-single', plan.length === 1);
                if (force || key !== layout) {
                    layout = key;
                    clear();
                    drawBar(seriesList, shown);
                    plan.forEach(function (group, i) {
                        var box = document.createElement('div');
                        box.className = 'qzmc-box';
                        var canvas = document.createElement('canvas');
                        box.appendChild(canvas);
                        list.appendChild(box);
                        var chart = make(canvas.getContext('2d'), config(group, i === plan.length - 1));
                        charts.push({ chart: chart, left: 0, right: 0 });
                    });
                    align();
                    return;
                }
                if (layoutOnly) {
                    return;
                }
                plan.forEach(function (group, i) {
                    var chart = charts[i].chart;
                    var fresh = config(group, i === plan.length - 1);
                    chart.config.data.datasets = fresh.data.datasets;
                    chart.config.options.scales = fresh.options.scales;
                    if (options.restyle) {
                        options.restyle(chart, { options: chart.config.options, data: chart.config.data });
                    }
                    chart.update('none');
                });
                align();
            }

            // turning the phone changes the room: the shared chart of a short view comes and goes
            if (options.fitHeight) {
                window.addEventListener('resize', function () {
                    if (payload) {
                        draw(false, true);
                    }
                });
            }

            return {
                update: function (next) {
                    payload = next;
                    draw(false);
                },
                refresh: function () {
                    draw(true);
                }
            };
        }
    };
})();
