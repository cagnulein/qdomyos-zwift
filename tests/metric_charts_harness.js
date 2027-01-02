// Runs chartjs/qzmetriccharts.js in Node with a stub of the page and of the canvas and gives what it passes to
// Chart.js and what it draws itself. On the canvas x is the second and y the value, the bottom is 0.
// Stdin: {payload, colors, together, axes: [{min, max, width}]}; stdout: {charts: [...], marks: [[...], ...]}.
// For test_metric_chart_zones.py
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const input = JSON.parse(fs.readFileSync(0, 'utf8'));
const NAMES = { white: '#ffffff', limegreen: '#32cd32', gold: '#ffd700', orangered: '#ff4500' };

function element(tag) {
    let fill = '#000000';
    return {
        tagName: tag, id: '', className: '', innerHTML: '', textContent: '', offsetHeight: 40,
        style: { setProperty() {} },
        classList: { add() {}, toggle() {} },
        appendChild(child) { this.lastChild = child; return child; },
        insertAdjacentHTML() { this.lastChild = element('svg'); },
        setAttribute() {}, addEventListener() {},
        getContext() {
            return {
                // the canvas gives a colour back as "#rrggbb"
                get fillStyle() { return fill; },
                set fillStyle(value) {
                    fill = NAMES[value] || (value.length === 4 ? '#' + value.slice(1).split('').map((c) => c + c).join('') : value);
                }
            };
        }
    };
}

const window = { localStorage: { getItem: () => (input.together ? JSON.stringify(input.together) : null), setItem() {} }, addEventListener() {} };
const page = { createElement: element, getElementById: () => null, head: element('head') };
const context = vm.createContext({ window, document: page, setTimeout, console });
const script = path.join(__dirname, '../src/inner_templates/chartjs/qzmetriccharts.js');
vm.runInContext(fs.readFileSync(script, 'utf8'), context, { filename: script });

const configs = [];
const charts = window.QzMetricCharts.create(element('div'), {
    storageKey: 'test',
    colors: () => input.colors || {},
    make: (ctx, config) => {
        configs.push(config);
        return { config, chartArea: null, destroy() {}, update() {} };
    }
});
charts.update(input.payload);

// The fills and the strokes of the plugins: {style, dash, lines: [[[x, y], ...], ...]}, the empty ones left out
function drawn(config) {
    const done = { fills: [], strokes: [], calls: 0 };
    let lines = [], dash = [];
    const record = (list, style) => {
        done.calls++;
        if (lines.length)
            list.push({ style, dash, lines });
    };
    const ctx = {
        save() {}, restore() {}, clip() {}, rect() {}, closePath() {},
        beginPath() { lines = []; },
        moveTo(x, y) { lines.push([[x, y]]); },
        lineTo(x, y) { lines[lines.length - 1].push([x, y]); },
        setLineDash(value) { dash = value; },
        fill() { record(done.fills, this.fillStyle); },
        stroke() { record(done.strokes, this.strokeStyle); }
    };
    const scale = { getPixelForValue: (value) => value };
    const chart = { ctx, data: config.data, scales: { x: scale, y: scale }, chartArea: { left: 0, right: 1000, top: 1000, bottom: 0 } };
    (config.plugins || []).forEach((plugin) => plugin.beforeDatasetsDraw(chart));
    return done;
}

const result = configs.map((config) => ({
    datasets: config.data.datasets.map((d) => ({ label: d.label, line: d.borderColor, width: d.borderWidth, fill: d.fill })),
    drawn: drawn(config)
}));
const marks = (input.axes || []).map((axis) => {
    axis.ticks = 'own';
    configs[0].options.scales.x.afterBuildTicks(axis);
    return axis.ticks === 'own' ? null : axis.ticks.map((tick) => tick.value);
});
process.stdout.write(JSON.stringify({ charts: result, marks }));
