const host_url = (!location.host || location.host.length == 0)?'192.168.25.24:7666':location.host;

function get_template_name() {
    let splits = location.pathname.split('/');
    if (splits.length>=2)
        return splits[splits.length - 2];
    else
        return '';
}

// Time axis of the live charts (chartlive.htm, treadmillchartlive.htm), x in seconds.
// Without a step Chart.js takes a decimal one (100 s), and hh:mm labels showed it as
// 00:01 00:03 00:05 on a 5 min workout. Here: a round step of time, at most 6 steps on
// the axis (up to 6 h, then a step of an hour);
// labels m:ss in the first hour, hh:mm later, hh:mm:ss when the step is under a minute
// (the zoom of the live charts shows 2.5 min).
function timeAxisStep(range) {
    const steps = [10, 15, 30, 60, 120, 300, 600, 900, 1200, 1800, 3600];
    for (let i = 0; i < steps.length; i++)
        if (range / steps[i] <= 6)
            return steps[i];
    return 3600;
}

// afterBuildTicks of the x axis: the ticks for the range the axis has now (the max grows
// with the workout, the zoom moves the min)
function timeAxisTicks(scale) {
    if (!Number.isFinite(scale.min) || !Number.isFinite(scale.max) || scale.max <= scale.min)
        return;
    const step = timeAxisStep(scale.max - scale.min);
    const ticks = [];
    for (let v = Math.ceil(scale.min / step) * step; v <= scale.max; v += step)
        ticks.push({value: v});
    scale.ticks = ticks;
}

// ticks.callback of the x axis: call it with the scale as this
function timeAxisLabel(value, scale) {
    if (value === 0)
        return "";
    const h = Math.floor(value / 3600), m = Math.floor(value % 3600 / 60), s = Math.floor(value % 60);
    const mm = m.toString().padStart(2, "0"), ss = s.toString().padStart(2, "0");
    let label;
    if (scale.max < 3600)
        label = m + ":" + ss;
    else if (timeAxisStep(scale.max - scale.min) < 60)
        label = h.toString().padStart(2, "0") + ":" + mm + ":" + ss;
    else
        label = h.toString().padStart(2, "0") + ":" + mm;
    return timeAxisLabelFits(label, value, scale) ? label : "";
}

// The pages draw a label to the left of its tick (align "end"). The zoom starts anywhere,
// so its first tick can be a few seconds from the left edge, and the label was cut there
// (":00" for 3:00): a tick nearer to the left edge than its label is wide gets no label.
// scale.width is the length Chart.js gave the axis before it asks for the labels.
function timeAxisLabelFits(label, value, scale) {
    if (!scale.ctx || !(scale.width > 0) || scale.max <= scale.min)
        return true;
    scale.ctx.save();
    scale.ctx.font = Chart.helpers.toFont(scale.options.ticks.font).string;
    const width = scale.ctx.measureText(label).width;
    scale.ctx.restore();
    return (value - scale.min) / (scale.max - scale.min) * scale.width >= width;
}