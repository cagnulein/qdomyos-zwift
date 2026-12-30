// Runs chartjs/qzmetriccharts.js in Node with a stub of the page and gives the config it makes for Chart.js.
// Stdin: {payload, colors, axes: [{min, max, width}]}; stdout: {charts: [...], marks: [[...], ...]}.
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

const window = { localStorage: { getItem: () => null, setItem() {} }, addEventListener() {} };
const page = { createElement: element, getElementById: () => null, head: element('head') };
const context = vm.createContext({ window, document: page, setTimeout, console });
const script = path.join(__dirname, '../src/inner_templates/chartjs/qzmetriccharts.js');
vm.runInContext(fs.readFileSync(script, 'utf8'), context, { filename: script });

const configs = [];
const charts = window.QzMetricCharts.create(element('div'), {
    colors: () => input.colors || {},
    make: (ctx, config) => {
        configs.push(config);
        return { config, chartArea: null, destroy() {}, update() {} };
    }
});
charts.update(input.payload);

const result = configs.map((config) => ({
    datasets: config.data.datasets.map((dataset) => {
        const points = dataset.data.map((p) => ({ parsed: { x: p.x, y: p.y }, raw: p }));
        const styles = [];
        for (let i = 1; i < points.length; i++) {
            const of = { p0: points[i - 1], p1: points[i] };
            styles.push({
                fill: dataset.segment.backgroundColor ? dataset.segment.backgroundColor(of) : null,
                edge: dataset.segment.borderColor ? dataset.segment.borderColor(of) : null,
                dash: dataset.segment.borderDash(of) || null
            });
        }
        return { label: dataset.label, line: dataset.borderColor, width: dataset.borderWidth, styles };
    })
}));
const marks = (input.axes || []).map((axis) => {
    axis.ticks = 'own';
    configs[0].options.scales.x.afterBuildTicks(axis);
    return axis.ticks === 'own' ? null : axis.ticks.map((tick) => tick.value);
});
process.stdout.write(JSON.stringify({ charts: result, marks }));
