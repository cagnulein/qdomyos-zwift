// Exercise the shipped support dialog's capability gate with a fake asynchronous backend.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const qml = fs.readFileSync(path.join(__dirname, '../src/SupportHelpButton.qml'), 'utf8');
function between(start, end) {
    const first = qml.indexOf(start);
    assert(first >= 0);
    const last = qml.indexOf(end, first + start.length);
    assert(last >= 0);
    return qml.slice(first + start.length, last);
}
const onShow = between('onAboutToShow: {', '\n        }\n        Connections');
const onAvailability = between('function onSupportAIAvailability(available) {', '\n            }\n        }');
const initial = between('property bool aiAvailable: ', '\n');
const visibility = between('id: askButton\n                    visible: ', '\n');

let calls = 0;
const dialog = { checkingAI: false };
const state = {
    Qt: {platform: {os: "android"}},
    supportDialog: dialog,
    window: {rootReady: true, popupOverNativeViewsShown() {}},
    rootItem: {checkSupportAIAvailability() { calls++; }}
};
const context = vm.createContext(state);
Object.defineProperties(state, {
    aiAvailable: {get() { return dialog.aiAvailable; }, set(value) {dialog.aiAvailable = value;}},
    checkingAI: {get() { return dialog.checkingAI; }, set(value) {dialog.checkingAI = value;}}
});
dialog.aiAvailable = vm.runInContext(initial, context);
const visible = () => vm.runInContext(visibility, context);
const open = () => vm.runInContext(onShow, context);
const resolve = available => {
    state.available = available;
    vm.runInContext(onAvailability, context);
};

assert(!visible());
open();
assert.equal(calls, 1);
assert(!visible());
open();
assert.equal(calls, 1); // coalesce requests while the backend checks availability
resolve(false);
assert(!visible());
open();
assert.equal(calls, 2);
resolve(true);
assert(visible());
open();
assert(!visible()); // never assume a previously available model is still ready
resolve(false);
assert(!visible());
state.Qt.platform.os = 'ios';
dialog.aiAvailable = vm.runInContext(initial, context);
assert(visible());
open();
assert.equal(calls, 3); // no Android probe on iOS
assert(visible());
assert(qml.includes('text: qsTr("Open email")'));
assert(qml.includes('rootItem.composeSupportEmail(issueDescription.text'));
console.log('PASS support AI availability');
