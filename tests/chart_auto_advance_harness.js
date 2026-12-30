// Runs the real chartjs/chartfullscreen.js in Node with a small stub of the page and a clock of its own,
// for tests/test_chart_auto_advance.py. stdin: {"charts": N, "saved": seconds or null, "growing": [i],
// "title": of every chart or null, "options": more options of every chart, "counterWidth": px on the screen, "late": true when the answer about the period waits for the step
// "answer", "steps": [...]}; stdout: the state after every step. Steps: "open", "counter", "exit", "down",
// "up", "cancel", "left", "right" (swipes), "grown" (no chart grows any more), "background", "foreground",
// "focus" (the exit button), "answer", "turn" (the screen), ["hide", i], ["wait", ms].
'use strict';
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const SCRIPT = path.join(__dirname, '../src/inner_templates/chartjs/chartfullscreen.js');
const input = JSON.parse(fs.readFileSync(0, 'utf8'));

// the clock: timers run only in ["wait", ms]
let now = 0;
let lastTimer = 0;
const timers = new Map();
function setTimer(run, ms) {
    timers.set(++lastTimer, { at: now + (ms || 0), run: run });
    return lastTimer;
}
function wait(ms) {
    const end = now + ms;
    for (;;) {
        let due = null;
        for (const [id, timer] of timers)
            if (timer.at <= end && (!due || timer.at < timers.get(due).at))
                due = id;
        if (!due)
            break;
        const timer = timers.get(due);
        timers.delete(due);
        now = timer.at;
        timer.run();
    }
    now = end;
}

function element(tag) {
    const classes = new Set();
    const attributes = {};
    const handlers = {};
    const el = {
        tagName: tag.toUpperCase(), style: {}, children: [], parentNode: null, offsetParent: {}, textContent: '',
        classList: { add: (c) => classes.add(c), remove: (c) => classes.delete(c), contains: (c) => classes.has(c) },
        setAttribute: (name, value) => { attributes[name] = String(value); },
        getAttribute: (name) => name in attributes ? attributes[name] : null,
        addEventListener: (type, run) => { (handlers[type] = handlers[type] || []).push(run); },
        dispatchEvent: () => true,
        focus: () => { context.document.activeElement = el; },
        click: () => (handlers.click || []).forEach((run) => run({ stopPropagation: () => {} })),
        appendChild: (child) => { child.parentNode = el; el.children.push(child); return child; },
        querySelector: (what) => el.children.find((child) => what === 'canvas' ? child.tagName === 'CANVAS'
            : child.className === what.slice(1)) || null,
        getContext: () => ({ measureText: (text) => ({ width: 8 * text.length }) })
    };
    // only the counter is measured, and only while it is on
    Object.defineProperty(el, 'offsetWidth', { get: () => classes.has('on') ? input.counterWidth || 90 : 0 });
    // the counter is filled as '<span></span><span></span>'; an icon in a span is not looked at
    Object.defineProperty(el, 'innerHTML', {
        set: (html) => {
            if (html === '<span></span><span></span>')
                el.children = [element('span'), element('span')];
        }
    });
    Object.defineProperty(el, 'firstChild', { get: () => el.children[0] || null });
    Object.defineProperty(el, 'lastChild', { get: () => el.children[el.children.length - 1] || null });
    return el;
}

const body = element('body');
const handlers = {};
const windowHandlers = {};
const charts = new Map();
const growing = new Set(input.growing || []);
const canvases = [];
for (let i = 0; i < input.charts; i++) {
    const canvas = element('canvas');
    body.appendChild(element('div')).appendChild(canvas);
    canvases.push(canvas);
    const options = JSON.parse(JSON.stringify(input.options || {}));
    if (input.title)
        options.plugins = { title: { display: true, text: input.title } };
    charts.set(canvas, { index: i, canvas: canvas, config: { options: options }, update: () => {}, resize: () => {} });
}

const asked = [];
const answers = [];
let pendingDrawn = 0;
const context = {
    console: console,
    Date: { now: () => now },
    setTimeout: setTimer,
    clearTimeout: (id) => timers.delete(id),
    innerWidth: 411,
    innerHeight: 800,
    addEventListener: (type, run) => { (windowHandlers[type] = windowHandlers[type] || []).push(run); },
    getComputedStyle: () => ({ order: 0 }),
    MouseEvent: function () {},
    Chart: {
        defaults: {},
        getChart: (canvas) => charts.get(canvas),
        animator: { running: (chart) => growing.has(chart.index) }
    },
    drawPendingLive: () => { pendingDrawn++; },
    // the answer comes at once, as from QZ: null for a setting that was never saved. The answer to
    // another request comes first and has to be refused
    MainWSQueueElement: function (message, inner) {
        this.enqueue = () => {
            if (message.msg !== 'getsettings')
                return new Promise(() => {});
            asked.push(message.content.keys);
            const content = {};
            message.content.keys.forEach((key) => { content[key] = input.saved; });
            if (inner({ msg: 'R_getsettings', content: { ftp: 200 } }))
                throw new Error('took the answer to another request');
            const answer = inner({ msg: 'R_getsettings', content: content });
            return input.late ? new Promise((resolve) => answers.push(() => resolve(answer))) : Promise.resolve(answer);
        };
    },
    document: {
        body: body,
        hidden: false,
        activeElement: body,
        documentElement: element('html'),
        createElement: element,
        getElementById: (id) => body.children.find((child) => child.id === id) || null,
        querySelectorAll: () => canvases,
        addEventListener: (type, run) => { (handlers[type] = handlers[type] || []).push(run); }
    }
};
context.window = context;
vm.runInNewContext(fs.readFileSync(SCRIPT, 'utf8'), context, { filename: SCRIPT });
context.qzChartFullscreen.chartChanged();

function touch(type, x, down) {
    const point = { clientX: x, clientY: 300 };
    (handlers[type] || []).forEach((run) => run({ touches: down ? [point] : [], changedTouches: [point] }));
}
function swipe(from, to) {
    touch('touchstart', from, true);
    touch('touchend', to, false);
}

function background(hidden) {
    context.document.hidden = hidden;
    (handlers.visibilitychange || []).forEach((run) => run({}));
}

const actions = {
    open: () => canvases[0].parentNode.querySelector('.qz-fs-button').click(),
    counter: () => context.document.getElementById('qz_fs_counter').click(),
    exit: () => context.qzChartFullscreen.exit(),
    down: () => touch('touchstart', 200, true),
    up: () => touch('touchend', 200, false),
    cancel: () => touch('touchcancel', 200, false),
    left: () => swipe(300, 100),
    right: () => swipe(100, 300),
    grown: () => growing.clear(),
    background: () => background(true),
    foreground: () => background(false),
    focus: () => canvases[0].parentNode.querySelector('.qz-fs-button').focus(),
    answer: () => answers.splice(0).forEach((send) => send()),
    turn: () => {
        [context.innerWidth, context.innerHeight] = [context.innerHeight, context.innerWidth];
        (windowHandlers.resize || []).forEach((run) => run({}));
    },
    hide: (i) => {
        canvases[i].parentNode.style.display = 'none';
        context.qzChartFullscreen.chartChanged(); // as a refresh of the page does
    },
    wait: wait
};

(async function () {
    const states = [];
    for (const step of input.steps) {
        const [name, value] = Array.isArray(step) ? step : [step];
        actions[name](value);
        await new Promise((resolve) => setImmediate(resolve)); // the answer about the period
        const counter = context.document.getElementById('qz_fs_counter');
        const spread = canvases.findIndex((canvas) => canvas.parentNode.classList.contains('qz-fs-on'));
        const title = spread >= 0 && input.title ? charts.get(canvases[spread]).config.options.plugins.title : null;
        states.push({
            chart: spread,
            focus: canvases.findIndex((canvas) =>
                canvas.parentNode.querySelector('.qz-fs-button') === context.document.activeElement),
            title: title && { text: title.text, top: title.padding.top, bottom: title.padding.bottom,
                              size: title.font.size },
            options: JSON.parse(JSON.stringify(charts.get(canvases[0]).config.options)),
            pendingDrawn: pendingDrawn,
            place: counter.lastChild.textContent,
            icon: counter.getAttribute('data-icon'),
            label: counter.getAttribute('aria-label'),
            button: counter.classList.contains('on')
        });
    }
    process.stdout.write(JSON.stringify({ states: states, asked: asked }));
})();
