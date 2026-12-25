window.chartColors = {
    red: 'rgb(255, 29, 0)',
    redt: 'rgb(255, 29, 0, 0.25)',
    orange: 'rgb(255, 159, 64)',
    oranget: 'rgb(255, 159, 64, 0.25)',
    darkorange: 'rgb(255, 140, 0)',
    darkoranget: 'rgb(255, 140, 0, 0.25)',
    orangered: 'rgb(255, 69, 0)',
    orangeredt: 'rgb(255, 69, 0, 0.25)',
    yellow: 'rgb(255, 205, 86)',
    yellowt: 'rgb(255, 205, 86, 0.25)',
    green: 'rgb(75, 192, 192)',
    greent: 'rgb(75, 192, 192, 0.25)',
    blue: 'rgb(54, 162, 235)',
    purple: 'rgb(153, 102, 255)',
    grey: 'rgb(201, 203, 207)',
    greyt: 'rgb(201, 203, 207, 0.25)',
    white: 'rgb(255, 255, 255)',
    whitet: 'rgb(255, 255, 255, 0.25)',
    limegreen: 'rgb(50, 205, 50)',
    limegreent: 'rgb(50, 205, 50, 0.25)',
    gold: 'rgb(255, 215, 0)',
    goldt: 'rgb(255, 215, 0, 0.25)',
    black: 'rgb(0, 0, 0)',
    blackt: 'rgb(0, 0, 0, 0.25)',
    lightsteelblue: 'rgb(176,192,222)',
    lightsteelbluet: 'rgb(176,192,222, 0.25)',
};

// each chart gets a text for VoiceOver and TalkBack: its title and a summary (qzcharttheme.js)
window.qzChartLabels = true;
var ftp = 200;
var ftpZones = [];
var maxHeartRate = 190;
var heartZones = [];
var miles = 1;

function ensurePowerZones() {
    ftp = Number(ftp);
    if (!Number.isFinite(ftp) || ftp <= 0) {
        ftp = 200;
    }

    const zoneRatios = [0.55, 0.75, 0.90, 1.05, 1.20, 1.50];
    for (let i = 0; i < zoneRatios.length; i++) {
        ftpZones[i] = Number(ftpZones[i]);
        if (!Number.isFinite(ftpZones[i]) || ftpZones[i] <= 0) {
            ftpZones[i] = Math.round(ftp * zoneRatios[i]);
        }
    }
}

function ensureHeartZones() {
    maxHeartRate = Number(maxHeartRate);
    if (!Number.isFinite(maxHeartRate) || maxHeartRate <= 0) {
        maxHeartRate = 190;
    }

    const defaultZoneRatios = [0.70, 0.80, 0.90, 1.00];
    for (let i = 0; i < defaultZoneRatios.length; i++) {
        heartZones[i] = Number(heartZones[i]);
        if (!Number.isFinite(heartZones[i]) || heartZones[i] <= 0) {
            heartZones[i] = Math.round(maxHeartRate * defaultZoneRatios[i]);
        }
    }
}

function t(key, fallback) {
    return window.qzTranslate ? window.qzTranslate(key, fallback) : fallback;
}

// A text with a form for a screen reader (i18n.js, qzSetSpokenText): the screen shows text, VoiceOver
// and TalkBack read spoken - the abbreviations of a translation ("Сер.", "кДж") are not words to them
function setSpoken(selector, text, spoken) {
    // without i18n.js (a page that does not load it) – the text as before
    if (!window.qzSetSpokenText) {
        $(selector).text(text);
        return;
    }
    $(selector).each(function () {
        window.qzSetSpokenText(this, text, spoken);
    });
}

// the spoken form of a translated text, empty without one (not t(): with no translations it gives the key)
function spokenText(key, value) {
    var text = (window.QZ_TRANSLATIONS && window.QZ_TRANSLATIONS[key]) || '';
    return text.split('{value}').join(String(value));
}

// a value with its unit in words, in the plural form of the number (i18n.js, qzSpokenValue)
function spokenValue(value, key, one, other) {
    return window.qzSpokenValue ? window.qzSpokenValue(value, key, { one: one, other: other }) : '';
}

// The tooltip under a finger or the mouse: the time of the point (the x axis of the line charts
// counts seconds, and so do the values of the zone bars) instead of the raw number
function tooltipTime(seconds) {
    let s = Math.round(seconds), h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60);
    return (h > 0 ? h + ":" + m.toString().padStart(2, "0") : m) + ":" + (s % 60).toString().padStart(2, "0");
}

function tooltipTimeTitle(items) {
    return items.length ? tooltipTime(items[0].parsed.x) : "";
}

function tooltipTimeLabel(item) {
    return tooltipTime(item.parsed.y);
}

function zoneLabel(number) {
    return t('chart.zoneNumber', 'zone {number}').replace('{number}', number);
}

function process_arr(arr) {
    let watts = [];
    let reqpower = [];
    let reqcadence = [];
    let heart = [];
    let cadence = [];
    let speed = [];
    let inclination = [];
    let resistance = [];
    let reqresistance = [];
    let pelotonresistance = [];
    let pelotonreqresistance = [];
    let distributionPowerZones = [];
    let maxEl = 0;
    let saveScreenshot = [];
    let workoutName = '';
    let workoutStartDate = '';
    let workoutStartDateSpoken = '';
    let instructorName = '';
    let watts_avg = 0;
    let watts_max = 0;
    let heart_avg = 0;
    let heart_max = 0;
    let speed_avg = 0;
    let speed_max = 0;
    let cadence_avg = 0;
    let cadence_max = 0;
    saveScreenshot[0] = false;
    saveScreenshot[1] = false;
    saveScreenshot[2] = false;
    saveScreenshot[3] = false;
    saveScreenshot[4] = false;
    saveScreenshot[5] = false;
    saveScreenshot[6] = false;
    distributionPowerZones[0] = 0;
    distributionPowerZones[1] = 0;
    distributionPowerZones[2] = 0;
    distributionPowerZones[3] = 0;
    distributionPowerZones[4] = 0;
    distributionPowerZones[5] = 0;
    distributionPowerZones[6] = 0;
    let distributionHeartZones = [0, 0, 0, 0, 0];
    let wattsRow = [];
    let pace = [];
    let sport = '';
    let totalAscent = null;

    for (let el of arr) {
        let wattel = {};
        let reqpowerel = {};
        let reqcadenceel = {};
        let heartel = {};
        let cadenceel = {};
        let resistanceel = {};
        let reqresistanceel = {};
        let pelotonresistanceel = {};
        let pelotonreqresistanceel = {};
        let speedel = {};
        let inclinationel = {};
        let time = el.elapsed_s + el.elapsed_m * 60 + el.elapsed_h * 3600;
        workoutName = el.workoutName;
        workoutStartDate = el.workoutStartDate;
        workoutStartDateSpoken = el.workoutStartDateSpoken || '';
        instructorName = el.instructorName;
        watts_avg = el.watts_avg;
        watts_max = el.watts_max;
        heart_avg = el.heart_avg;
        heart_max = el.heart_max;
        speed_avg = el.speed_avg;
        speed_max = el.speed_max;
        cadence_avg = el.cadence_avg;
        cadence_max = el.cadence_max;
        maxEl = time;
        wattel.x = time;
        wattel.y = el.watts;
        watts.push(wattel);
        if(el.watts < ftpZones[0])
            distributionPowerZones[0]++;
        else if(el.watts < ftpZones[1])
            distributionPowerZones[1]++;
        else if(el.watts < ftpZones[2])
            distributionPowerZones[2]++;
        else if(el.watts < ftpZones[3])
            distributionPowerZones[3]++;
        else if(el.watts < ftpZones[4])
            distributionPowerZones[4]++;
        else if(el.watts < ftpZones[5])
            distributionPowerZones[5]++;
        else
            distributionPowerZones[6]++;
        reqpowerel.x = time;
        reqpowerel.y = el.req_power;
        reqpower.push(reqpowerel);
        reqcadenceel.x = time;
        reqcadenceel.y = el.req_cadence;
        reqcadence.push(reqcadenceel);
        heartel.x = time;
        heartel.y = el.heart;
        heart.push(heartel);
        cadenceel.x = time;
        cadenceel.y = el.cadence;
        cadence.push(cadenceel);
        resistanceel.x = time;
        resistanceel.y = el.resistance;
        resistance.push(resistanceel);
        reqresistanceel.x = time;
        reqresistanceel.y = el.req_resistance;
        reqresistance.push(reqresistanceel);

        pelotonresistanceel.x = time;
        pelotonresistanceel.y = el.peloton_resistance;
        pelotonresistance.push(pelotonresistanceel);
        pelotonreqresistanceel.x = time;
        pelotonreqresistanceel.y = el.peloton_req_resistance;
        pelotonreqresistance.push(pelotonreqresistanceel);

        speedel.x = time;
        speedel.y = el.speed * miles; // Convert to user's preferred unit (km/h or mph)
        speed.push(speedel);
        inclinationel.x = time;
        inclinationel.y = Number.isFinite(el.inclination) ? el.inclination : null;
        if (Number.isFinite(el.total_ascent))
            totalAscent = el.total_ascent;
        inclination.push(inclinationel);

        // rows without a heart rate (no sensor yet) stay out of the heart zones
        if (el.heart > 0) {
            let zone = 4;
            for (let z = 0; z < 4; z++) {
                if (el.heart < heartZones[z]) {
                    zone = z;
                    break;
                }
            }
            distributionHeartZones[zone]++;
        }
        wattsRow.push(Number(el.watts) || 0);
        // pace in minutes per km or mile; below 3 km/h (standing, slow walking) gives no point, in any unit
        let speedUnit = el.speed * miles;
        pace.push({x: time, y: el.speed >= 3 ? 60 / speedUnit : null});
        // the preview has no device type: the fields depend on the sport of the file
        if (el.strokescount !== undefined)
            sport = 'rowing';
        else if (el.stridelength !== undefined)
            sport = 'running';
        else if (el.cadence !== undefined && el.inclination === undefined)
            sport = 'cycling';
    }

    // With the animation off Chart.js 3.4.1 updates only the points up to the first one at the x
    // axis max (the time of the last point): when the session ends with points of one second, the
    // ones after the first kept their old place on a resize (full screen, a turn of the phone).
    // The lines keep the first point of that second
    let lines = [watts, reqpower, reqcadence, heart, cadence, resistance, reqresistance,
                 pelotonresistance, pelotonreqresistance, speed, inclination, pace];
    while (watts.length > 1 && watts[watts.length - 2].x === maxEl) {
        for (let line of lines)
            line.pop();
    }

    $('.workoutName').text(workoutName);
    // the date as the app writes it, "ср груд. 17 14:05:12 2026" in Qt 5: the reader gets it in words
    setSpoken('.workoutStartDate', workoutStartDate, workoutStartDateSpoken);
    $('.instructorName').text((instructorName));
    setSpoken('.watts_avg', t('chart.wattAvgValue', 'Watt AVG: {value}').replace('{value}', Math.floor(watts_avg)),
              spokenText('chart.wattAvgValueSpoken', Math.floor(watts_avg)));
    $('.watts_max').text(t('chart.wattMaxValue', 'Watt MAX: {value}').replace('{value}', watts_max));
    setSpoken('.heart_avg', t('chart.heartRateAvgValue', 'Heart Rate AVG: {value}').replace('{value}', Math.floor(heart_avg)),
              spokenText('chart.heartRateAvgValueSpoken', Math.floor(heart_avg)));
    $('.heart_max').text(t('chart.heartRateMaxValue', 'Heart Rate MAX: {value}').replace('{value}', heart_max));
    
    // Update summary table - simplified for performance
    var totalDistance = arr.length > 0 ? arr[arr.length - 1].distance : 0;
    var totalCalories = arr.length > 0 ? Math.round(arr[arr.length - 1].calories) : 0;
    
    // Use simple array calculations
    var cadenceSum = 0, resistanceSum = 0;
    var validCadence = 0, validResistance = 0;
    
    for (var i = 0; i < arr.length; i++) {
        if (arr[i].cadence > 0) {
            cadenceSum += arr[i].cadence;
            validCadence++;
        }
        if (arr[i].resistance > 0) {
            resistanceSum += arr[i].resistance;
            validResistance++;
        }
    }
    
    var avgCadence = validCadence > 0 ? Math.round(cadenceSum / validCadence) : 0;
    var avgResistance = validResistance > 0 ? Math.round(resistanceSum / validResistance) : 0;
    var totalJouls = watts_avg > 0 ? ((watts_avg * arr.length) / 1000).toFixed(1) : 0;
    
    $('.summary_watts_avg').text(Math.floor(watts_avg) + ' ' + t('unit.w', 'W'));
    $('.summary_watts_max').text(Math.floor(watts_max) + ' ' + t('unit.w', 'W'));
    setSpoken('.summary_jouls', totalJouls + ' ' + t('unit.kj', 'kJ'),
              spokenValue(totalJouls, 'unit.kjSpoken', '{value} kilojoule', '{value} kilojoules'));
    $('.summary_calories').text(totalCalories + ' ' + t('unit.kcal', 'kcal'));
    $('.summary_distance').text((totalDistance * miles).toFixed(2) + ' ' + (miles === 1 ? t('unit.km', 'km') : t('unit.mi', 'mi')));
    const stepSummary = arr.length ? arr[arr.length - 1] : null;
    const hasSteps = !!stepSummary && Number.isFinite(stepSummary.stepCount) && stepSummary.stepCount > 0;
    if (hasSteps) {
        $('.summary_steps_label').text(stepSummary.stepCountLabel || 'Step Count');
        $('.summary_steps').text(Math.floor(stepSummary.stepCount));
    }
    // Below the summary as its own block; the summary above loses its bottom corners in the modern look
    $('.summary_steps_table').css('display', hasSteps ? '' : 'none');
    if (hasSteps)
        $('table[background]').attr('data-has-steps', 'true');
    else
        $('table[background]').removeAttr('data-has-steps');
    $('.summary_cadence_avg').text(Math.floor(cadence_avg) + ' ' + t('unit.rpm', 'rpm'));
    $('.summary_cadence_max').text(Math.floor(cadence_max) + ' ' + t('unit.rpm', 'rpm'));
    setSpoken('.summary_resistance_avg', avgResistance + ' ' + t('unit.level', 'lvl'),
              spokenText('unit.levelSpoken', avgResistance));
    // No resistance samples (e.g. a treadmill workout): hide the cell instead of "0 lvl"
    $('.summary_resistance_avg, .summary_resistance_label').css('visibility', sport !== 'running' && validResistance > 0 ? '' : 'hidden');
    // Same for the resistance charts: hide a chart without a single value above zero.
    // The saved workout carries no Peloton resistance, so that chart was always empty here.
    var hasPelotonResistance = false;
    for (var r = 0; r < arr.length; r++) {
        if (arr[r].peloton_resistance > 0)
            hasPelotonResistance = true;
    }
    // Height 0, not display: none: a chart in a display: none box gets a zero size,
    // and its resize then loops until "Maximum call stack size exceeded"
    $('[data-history-chart="resistance"]').css({ height: validResistance > 0 ? '' : '0', overflow: 'hidden' });
    $('[data-history-chart="pelotonResistance"]').css({ height: hasPelotonResistance ? '' : '0', overflow: 'hidden' });
    // a box of height 0 is still in the tree of a screen reader, with the text of its chart
    $('[data-history-chart="resistance"]').attr('aria-hidden', validResistance > 0 ? null : 'true');
    $('[data-history-chart="pelotonResistance"]').attr('aria-hidden', hasPelotonResistance ? null : 'true');
    setSpoken('.summary_heart_avg', Math.floor(heart_avg) + ' ' + t('unit.bpm', 'bpm'),
              spokenValue(Math.floor(heart_avg), 'unit.bpmSpoken', '{value} beat per minute', '{value} beats per minute'));
    setSpoken('.summary_heart_max', Math.floor(heart_max) + ' ' + t('unit.bpm', 'bpm'),
              spokenValue(Math.floor(heart_max), 'unit.bpmSpoken', '{value} beat per minute', '{value} beats per minute'));
    $('.summary_speed_avg').text((speed_avg * miles).toFixed(1) + ' ' + (miles === 1 ? t('unit.kmh', 'km/h') : t('unit.mph', 'mph')));
    $('.summary_speed_max').text((speed_max * miles).toFixed(1) + ' ' + (miles === 1 ? t('unit.kmh', 'km/h') : t('unit.mph', 'mph')));
    const showAscent = sport === 'running';
    // Reuse the resistance slot directly below Distance, without adding table rows.
    $('.summary_resistance_avg, .summary_resistance_label').toggle(!showAscent);
    $('.summary_elevation_row').toggle(showAscent);
    $('.summary_elevation').text(showAscent ? (totalAscent === null ? '—' : Math.round(totalAscent * (miles === 1 ? 1 : 3.28084)) + ' ' + (miles === 1 ? 'm' : 'ft')) : '');
    const showGradeAxis = sport === 'running' && inclination.some(point => point.y !== null);

    // each value with its label for a screen reader (i18n.js): the values above replaced the labels
    if (window.qzPairReaderLabels)
        window.qzPairReaderLabels(document.querySelector('table[data-qz-reader-pairs]'));

    const backgroundFill = {
      id: 'custom_canvas_background_color',
      beforeDraw: (chart) => {
        const ctx = chart.canvas.getContext('2d');
        ctx.save();
        ctx.globalCompositeOperation = 'destination-over';
        ctx.fillStyle = qzChartTheme.background(chart);
        ctx.fillRect(0, 0, chart.width, chart.height);
        ctx.restore();
      }
    };

    let config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [{
                label: t('chart.watts', 'Watts'),
                qzAverage: Math.floor(watts_avg), // the summary for a screen reader, as the text under the chart
                qzMax: watts_max,
                backgroundColor: window.chartColors.red,
                borderColor: window.chartColors.red,
                cubicInterpolationMode: 'monotone',
                data: watts,
                fill: false,
                pointRadius: 0,
                borderWidth: 1,
                segment: {
                   borderColor: ctx => ctx.p0.parsed.y < ftpZones[0] && ctx.p1.parsed.y < ftpZones[0] ? window.chartColors.grey :
                                                                       ctx.p0.parsed.y < ftpZones[1] && ctx.p1.parsed.y < ftpZones[1] ? window.chartColors.limegreen :
                                                                       ctx.p0.parsed.y < ftpZones[2] && ctx.p1.parsed.y < ftpZones[2] ? window.chartColors.gold :
                                                                       ctx.p0.parsed.y < ftpZones[3] && ctx.p1.parsed.y < ftpZones[3] ? window.chartColors.orange :
                                                                       ctx.p0.parsed.y < ftpZones[4] && ctx.p1.parsed.y < ftpZones[4] ? window.chartColors.darkorange :
                                                                       ctx.p0.parsed.y < ftpZones[5] && ctx.p1.parsed.y < ftpZones[5] ? window.chartColors.orangered :
                                                                       window.chartColors.red,
                }
            }, {
                label: t('chart.requestedWatts', 'Req. Watts'),
                backgroundColor: window.chartColors.black,
                borderColor: window.chartColors.black,
                //cubicInterpolationMode: 'monotone',
                data: reqpower,
                fill: false,
                pointRadius: 0,
                borderWidth: 1,
            },
            ]
        },
        options: {
            // A finished workout has no live updates to animate, and Chart.js resolves the animation
            // of every point of every line (thousands on a long workout) before it draws: no
            // animation on any chart of the preview, so the page shows the charts at once
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('metric.watt', 'Watt')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                    },
                },
                legend: {
                    display: false
                },
                annotation: {
                        annotations: {
                            box1: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: 0,
                            yMax: ftpZones[0],
                            backgroundColor: "#d6d6d620"
                            },
                            box2: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[0],
                            yMax: ftpZones[1],
                            backgroundColor: window.chartColors.limegreent,
                            },
                            box3: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[1],
                            yMax: ftpZones[2],
                            backgroundColor: window.chartColors.goldt,
                            },
                            box4: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[2],
                            yMax: ftpZones[3],
                            backgroundColor: window.chartColors.oranget,
                            },
                            box5: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[3],
                            yMax: ftpZones[4],
                            backgroundColor: window.chartColors.darkoranget,
                            },
                            box6: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[4],
                            yMax: ftpZones[5],
                            backgroundColor: window.chartColors.orangeredt,
                            },
                            box7: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: ftpZones[5],
                            yMax: (watts_max > ftpZones[3] * 2 ? watts_max + 10 : ftpZones[3] * 2),
                            backgroundColor: window.chartColors.redt,
                            },
                        }
                      }
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                        text: 'Watt'
                    },
                    min: 0,
                    max: (watts_max > ftpZones[3] * 2 ? watts_max + 10 : ftpZones[3] * 2),
                    ticks: {
                        stepSize: 1,
                        autoSkip: false,
                        callback: value => [ftpZones[0] * 0.8, ftpZones[0], ftpZones[1], ftpZones[2], ftpZones[3], ftpZones[4], ftpZones[5]].includes(value) ?
                            value === ftpZones[0] * 0.8 ? zoneLabel(1) :
                            value === ftpZones[0] ? zoneLabel(2) :
                            value === ftpZones[1] ? zoneLabel(3) :
                            value === ftpZones[2] ? zoneLabel(4) :
                            value === ftpZones[3] ? zoneLabel(5) :
                            value === ftpZones[4] ? zoneLabel(6) :
                            value === ftpZones[5] ? zoneLabel(7) : undefined : undefined,
                        color: 'black',
                        padding: -50,
                        align: 'end',
                        z: 1,
                    }
                }
            }
        }
    };

    let ctx = document.getElementById('canvas').getContext('2d');
    var powerChart = qzChartTheme.create(ctx, config);

    const heartChartBottom = 50;
    const heartChartTop = Math.max(heartZones[3] + 10, maxHeartRate + 10, heart_max + 5, 200);
    const heartZoneLabelPositions = [
        Math.round((heartChartBottom + heartZones[0]) / 2),
        Math.round((heartZones[0] + heartZones[1]) / 2),
        Math.round((heartZones[1] + heartZones[2]) / 2),
        Math.round((heartZones[2] + heartZones[3]) / 2),
        Math.round((heartZones[3] + heartChartTop) / 2),
    ];
    config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [{
                label: t('metric.heart', 'Heart'),
                qzAverage: Math.floor(heart_avg), // the summary for a screen reader, as the text under the chart
                qzMax: heart_max,
                backgroundColor: window.chartColors.red,
                borderColor: window.chartColors.red,
                //cubicInterpolationMode: 'monotone',
                data: heart,
                fill: false,
                pointRadius: 0,
                borderWidth: 1,
                segment: {
                   borderColor: ctx => ctx.p0.parsed.y < heartZones[0] && ctx.p1.parsed.y < heartZones[0] ? window.chartColors.lightsteelblue :
                                                                       ctx.p0.parsed.y < heartZones[1] && ctx.p1.parsed.y < heartZones[1] ? window.chartColors.green :
                                                                       ctx.p0.parsed.y < heartZones[2] && ctx.p1.parsed.y < heartZones[2] ? window.chartColors.yellow :
                                                                       ctx.p0.parsed.y < heartZones[3] && ctx.p1.parsed.y < heartZones[3] ? window.chartColors.orange :
                                                                       window.chartColors.red,
                }
            }]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('chart.heartRate', 'Heart Rate')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                    },
                },
                legend: {
                    display: false
                },
                annotation: {
                        annotations: {
                            box1: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: heartChartBottom,
                            yMax: heartZones[0],
                            backgroundColor: window.chartColors.lightsteelbluet,
                            },
                            box2: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: heartZones[0],
                            yMax: heartZones[1],
                            backgroundColor: window.chartColors.greent,
                            },
                            box3: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: heartZones[1],
                            yMax: heartZones[2],
                            backgroundColor: window.chartColors.yellowt,
                            },
                            box4: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: heartZones[2],
                            yMax: heartZones[3],
                            backgroundColor: window.chartColors.oranget,
                            },
                            box5: {
                            // Indicates the type of annotation
                            type: 'box',
                            xMin: 0,
                            xMax: maxEl,
                            yMin: heartZones[3],
                            yMax: heartChartTop,
                            backgroundColor: window.chartColors.redt,
                            },
                    }
                },
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                        text: 'Heart rate'
                    },
                    min: heartChartBottom,
                    max: heartChartTop,
                    ticks: {
                        stepSize: 1,
                        autoSkip: false,
                        callback: value => heartZoneLabelPositions.includes(value) ?
                            value === heartZoneLabelPositions[0] ? zoneLabel(1) :
                            value === heartZoneLabelPositions[1] ? zoneLabel(2) :
                            value === heartZoneLabelPositions[2] ? zoneLabel(3) :
                            value === heartZoneLabelPositions[3] ? zoneLabel(4) :
                            value === heartZoneLabelPositions[4] ? zoneLabel(5) : undefined : undefined,
                        color: 'black',
                        padding: -50,
                        align: 'end',
                        z: 1,
                    }
                }
            }
        }
    };

    ctx = document.getElementById('canvasHeart').getContext('2d');
    var heartChart = qzChartTheme.create(ctx, config);

    config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [
                {
                    label: t('workoutEditor.resistance', 'Resistance'),
                    //cubicInterpolationMode: 'monotone',
                    data: resistance,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                    backgroundColor: window.chartColors.red,
                    borderColor: window.chartColors.red,
                },
                {
                    label: t('chart.targetResistanceShort', 'Target R.'),
                    //cubicInterpolationMode: 'monotone',
                    data: reqresistance,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                    backgroundColor: window.chartColors.black,
                    borderColor: window.chartColors.black,
                },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('chart.resistanceVsTarget', 'Resistance vs Target Resistance')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                    },
                },
                legend: {
                    display: false,
                    position: 'bottom',
                },
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                    },
                    min: 0,
                    ticks: {
                        stepSize: 10,
                        autoSkip: false,
                        color: 'black',
                        padding: -30,
                        align: 'end',
                        z: 1,
                        callback: function(value, index, values) {
                            return value !== 0 ? value  : "";
                        },
                    }
                }
            }
        }
    };

    ctx = document.getElementById('canvasResistance').getContext('2d');
    var resistanceChart = qzChartTheme.create(ctx, config);

    config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [
                {
                    label: t('workoutEditor.resistance', 'Resistance'),
                    //cubicInterpolationMode: 'monotone',
                    data: pelotonresistance,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                    backgroundColor: window.chartColors.red,
                    borderColor: window.chartColors.red,
                },
                {
                    label: t('chart.targetResistanceShort', 'Target R.'),
                    //cubicInterpolationMode: 'monotone',
                    data: pelotonreqresistance,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                    backgroundColor: window.chartColors.black,
                    borderColor: window.chartColors.black,
                },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('chart.pelotonResistanceVsTarget', 'Peloton Resistance vs Target Peloton Resistance')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                    },
                },
                legend: {
                    display: false,
                    position: 'bottom',
                },
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                    },
                    min: 0,
                    ticks: {
                        stepSize: 10,
                        autoSkip: false,
                        color: 'black',
                        padding: -30,
                        align: 'end',
                        z: 1,
                        callback: function(value, index, values) {
                            return value !== 0 ? value  : "";
                        },
                    }
                }
            }
        }
    };

    ctx = document.getElementById('canvasPelotonResistance').getContext('2d');
    var pelotonresistanceChart = qzChartTheme.create(ctx, config);

    config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [
                {
                    backgroundColor: window.chartColors.blue,
                    borderColor: window.chartColors.blue,
                    label: t('workoutEditor.cadence', 'Cadence'),
                    //cubicInterpolationMode: 'monotone',
                    data: cadence,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                },
                {
                    backgroundColor: window.chartColors.black,
                    borderColor: window.chartColors.black,
                    label: t('chart.targetCadenceShort', 'Target C.'),
                    //cubicInterpolationMode: 'monotone',
                    data: reqcadence,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('chart.cadenceVsTarget', 'Cadence vs Target Cadence')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                    },
                },
                legend: {
                    display: false,
                    position: 'bottom',
                },
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                    },
                    min: 0,
                    ticks: {
                        stepSize: 10,
                        autoSkip: false,
                        color: 'black',
                        padding: -30,
                        align: 'end',
                        z: 1,
                        callback: function(value, index, values) {
                            return value !== 0 ? value  : "";
                        },
                    }
                }
            }
        }
    };

    ctx = document.getElementById('canvasCadence').getContext('2d');
    var cadenceChart = qzChartTheme.create(ctx, config);

    config = {
        type: 'bar',
        plugins: [backgroundFill],
        data: {
            labels: [zoneLabel(1), zoneLabel(2), zoneLabel(3), zoneLabel(4), zoneLabel(5), zoneLabel(6), zoneLabel(7) ],
            datasets: [
                {
                    data: distributionPowerZones,
                    backgroundColor: [
                      window.chartColors.lightsteelbluet, window.chartColors.limegreent,window.chartColors.goldt,window.chartColors.oranget,window.chartColors.darkoranget,window.chartColors.orangeredt, window.chartColors.redt
                    ],
                },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            plugins: {
                title:{
                    display:true,
                    text:t('chart.powerDistribution', 'Power Distribution')
                },
                tooltip: {
                    callbacks: {
                        label: tooltipTimeLabel,
                    },
                },
                legend: {
                    display: false,
                    position: 'right',
                },
            },
            // Chart.js 3: the bar of the zone under the finger anywhere in its column, not only on the bar
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                y: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 60).toString().padStart(2, "0") + ":" + Math.floor(value % 60).toString().padStart(2, "0")  : "";
                        },
                        align: "end",
                    },
                },
            }
        }
    };

    ctx = document.getElementById('canvasPowerDistribution').getContext('2d');
    var powerDistributionChart = qzChartTheme.create(ctx, config);

    config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [
                {
                    backgroundColor: window.chartColors.blue,
                    borderColor: window.chartColors.blue,
                    label: miles === 1 ? t('workoutEditor.speedKmh', 'Speed (km/h)') : t('workoutEditor.speedMph', 'Speed (mph)'),
                    //cubicInterpolationMode: 'monotone',
                    yAxisID: 'y',
                    data: speed,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                },
                {
                    backgroundColor: window.chartColors.green,
                    borderColor: window.chartColors.green,
                    label: showGradeAxis ? t('chart.inclinationPercent', 'Inclination (%)') : t('metric.inclinationTitle', 'Inclination'),
                    yAxisID: showGradeAxis ? 'grade' : 'y',
                    //cubicInterpolationMode: 'monotone',
                    data: inclination,
                    fill: false,
                    pointRadius: 0,
                    borderWidth: 1,
                },
            ]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                title:{
                    display:true,
                    text:t('chart.speedAndInclination', 'Speed and Inclination')
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                        label: function(item) {
                            if (showGradeAxis && item.dataset.yAxisID === 'grade' && Number.isFinite(item.parsed.y))
                                return item.dataset.label + ': ' + item.parsed.y.toFixed(1) + '%';
                            return Chart.defaults.plugins.tooltip.callbacks.label.call(this, item);
                        },
                    },
                },
                legend: {
                    display: false,
                    position: 'bottom',
                },
            },
            // Chart.js 3: the values of all lines at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            hover: {
                mode: 'nearest',
                intersect: true
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: {
                        display: false,
                        text: 'Time'
                    },
                    ticks: {
                        // Include a dollar sign in the ticks
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0")  : "";
                        },
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    max: maxEl,
                },
                grade: {
                    type: 'linear',
                    position: 'right',
                    display: showGradeAxis,
                    grid: { drawOnChartArea: false },
                    ticks: { callback: value => Number(value).toFixed(1) + '%' }
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                    },
                    min: 0,
                    ticks: {
                        stepSize: 5,
                        autoSkip: false,
                        color: 'black',
                        padding: -30,
                        align: 'end',
                        z: 1,
                        callback: function(value, index, values) {
                            return value !== 0 ? value  : "";
                        },
                    }
                }
            }
        }
    };

    ctx = document.getElementById('canvasSpeedInclination').getContext('2d');
    var speedInclinationChart = qzChartTheme.create(ctx, config);

    drawHeartDistribution(distributionHeartZones, backgroundFill);
    // power curve only for bikes and rowers: elsewhere the watts are mostly estimated
    let anyWatts = wattsRow.some(function(w) { return w > 0; });
    drawPowerCurve((sport === 'cycling' || sport === 'rowing') && anyWatts ? wattsRow : [], backgroundFill);
    drawPace(sport === 'running' ? pace : [], maxEl, backgroundFill);
}

// time spent in each of the 5 heart rate zones; hidden while there is no heart rate at all
function drawHeartDistribution(distribution, backgroundFill) {
    let total = distribution.reduce(function(a, b) { return a + b; }, 0);
    if (total > 0) $('#heartDistributionBox').show(); else $('#heartDistributionBox').hide();
    if (total === 0)
        return;
    let labels = [
        [zoneLabel(1), '<' + heartZones[0]],
        [zoneLabel(2), heartZones[0] + '-' + heartZones[1]],
        [zoneLabel(3), heartZones[1] + '-' + heartZones[2]],
        [zoneLabel(4), heartZones[2] + '-' + heartZones[3]],
        [zoneLabel(5), '>' + heartZones[3]],
    ];
    let config = {
        type: 'bar',
        plugins: [backgroundFill],
        data: {
            labels: labels,
            datasets: [{
                data: distribution,
                backgroundColor: [
                    window.chartColors.lightsteelbluet, window.chartColors.limegreent, window.chartColors.goldt, window.chartColors.oranget, window.chartColors.redt
                ],
            }]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            // the top y label stands on the top edge of the plot area, half of it above: room for it
            // below the full screen button, which is in the title row (chartfullscreen.js)
            layout: {
                padding: {
                    top: 10,
                },
            },
            plugins: {
                title: {
                    display: true,
                    text: t('chart.heartDistribution', 'Heart Rate Distribution')
                },
                tooltip: {
                    callbacks: {
                        title: function(items) {
                            return items.length ? labels[items[0].dataIndex].join(' ') : '';
                        },
                        label: function(item) {
                            return tooltipTime(item.parsed.y) + ' (' + Math.round(100 * item.parsed.y / total) + '%)';
                        }
                    }
                },
                legend: {
                    display: false,
                },
            },
            // the bar of the zone under the finger anywhere in its column, as in the power distribution
            interaction: {
                mode: 'index',
                intersect: false,
            },
            scales: {
                y: {
                    type: 'linear',
                    display: true,
                    ticks: {
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 60).toString().padStart(2, "0") + ":" + Math.floor(value % 60).toString().padStart(2, "0") : "";
                        },
                    },
                },
            }
        }
    };
    qzChartTheme.create(document.getElementById('canvasHeartDistribution').getContext('2d'), config);
}

// best average power over 5 s ... 60 min; the session array has one row per second
var POWER_CURVE_DURATIONS = [5, 15, 30, 60, 120, 300, 600, 1200, 2400, 3600];

function bestAverages(values, durations) {
    let best = [];
    for (let d of durations) {
        if (d > values.length)
            break;
        let sum = 0;
        let max = 0;
        for (let i = 0; i < values.length; i++) {
            sum += values[i];
            if (i >= d)
                sum -= values[i - d];
            if (i >= d - 1 && sum > max)
                max = sum;
        }
        best.push(Math.round(max / d));
    }
    return best;
}

function drawPowerCurve(wattsRow, backgroundFill) {
    let best = bestAverages(wattsRow, POWER_CURVE_DURATIONS);
    if (best.length > 0) $('#powerCurveBox').show(); else $('#powerCurveBox').hide();
    if (best.length === 0)
        return;
    let labels = POWER_CURVE_DURATIONS.slice(0, best.length).map(function(d) {
        return d < 60 ? t('chart.secondsValue', '{value} s').replace('{value}', d)
                      : t('chart.minutesValue', '{value} min').replace('{value}', d / 60);
    });
    let config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            labels: labels,
            datasets: [{
                label: t('chart.watts', 'Watts'),
                backgroundColor: window.chartColors.darkoranget,
                borderColor: window.chartColors.darkorange,
                data: best,
                fill: true,
                pointRadius: 3,
                borderWidth: 2,
                tension: 0.3,
            }, {
                label: 'FTP',
                borderColor: window.chartColors.grey,
                data: labels.map(function() { return ftp; }),
                fill: false,
                pointRadius: 0,
                borderWidth: 1,
                borderDash: [5, 4],
            }]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            // room for the top y label below the full screen button, as in the heart rate distribution
            layout: {
                padding: {
                    top: 10,
                },
            },
            plugins: {
                title: {
                    display: true,
                    text: t('chart.powerCurve', 'Power Curve')
                },
                tooltip: {
                    callbacks: {
                        label: function(item) {
                            return item.dataset.label + ': ' + item.parsed.y + ' ' + t('unit.w', 'W');
                        }
                    }
                },
                legend: {
                    display: false,
                },
            },
            // both values (best power and FTP) of the duration under the finger
            interaction: {
                mode: 'index',
                intersect: false,
            },
            scales: {
                y: {
                    display: true,
                    min: 0,
                },
            }
        }
    };
    qzChartTheme.create(document.getElementById('canvasPowerCurve').getContext('2d'), config);
}

// treadmill pace, minutes per km or mile; the axis is reversed so faster is higher
function drawPace(pace, maxEl, backgroundFill) {
    let any = pace.some(function(p) { return p.y !== null; });
    if (any) $('#paceBox').show(); else $('#paceBox').hide();
    if (!any)
        return;
    let unit = miles === 1 ? t('unit.minPerKm', 'min/km') : t('unit.minPerMi', 'min/mi');
    let config = {
        type: 'line',
        plugins: [backgroundFill],
        data: {
            datasets: [{
                label: unit,
                backgroundColor: window.chartColors.blue,
                borderColor: window.chartColors.blue,
                data: pace,
                fill: false,
                pointRadius: 0,
                borderWidth: 2,
                spanGaps: false,
            }]
        },
        options: {
            animation: false,
            responsive: true,
            aspectRatio: 1.5,
            // room for the top y label below the full screen button, as in the heart rate distribution
            layout: {
                padding: {
                    top: 10,
                },
            },
            plugins: {
                title: {
                    display: true,
                    text: t('chart.pace', 'Pace') + ' (' + unit + ')'
                },
                tooltip: {
                    callbacks: {
                        title: tooltipTimeTitle,
                        label: function(item) {
                            return tooltipTime(item.parsed.y * 60) + ' ' + unit;
                        }
                    }
                },
                legend: {
                    display: false,
                },
            },
            // the pace at the time under the finger, not only on a point
            interaction: {
                mode: 'index',
                intersect: false,
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    ticks: {
                        callback: function(value, index, values) {
                            return value !== 0 ? Math.floor(value / 3600).toString().padStart(2, "0") + ":" + Math.floor((value / 60) - (Math.floor(value / 3600) * 60)).toString().padStart(2, "0") : "";
                        },
                        align: "end",
                    },
                    max: maxEl,
                },
                y: {
                    display: true,
                    reverse: true,
                    ticks: {
                        callback: function(value, index, values) {
                            // whole seconds first: 4.1 * 60 is 245.99..., a floor of it lost a second
                            var s = Math.round(value * 60);
                            return Math.floor(s / 60).toString() + ":" + (s % 60).toString().padStart(2, "0");
                        },
                    }
                }
            }
        }
    };
    qzChartTheme.create(document.getElementById('canvasPace').getContext('2d'), config);
}

function dochart_init() {
    onSettingsOK = true;
    keys_arr = ['ftp', 'miles_unit', 'age', 'heart_rate_zone1', 'heart_rate_zone2', 'heart_rate_zone3', 'heart_rate_zone4', 'heart_max_override_enable', 'heart_max_override_value']
    let el = new MainWSQueueElement({
            msg: 'getsettings',
            content: {
                keys: keys_arr
            }
        }, function(msg) {
            if (msg.msg === 'R_getsettings') {
                var heart_max_override_enable = false;
                var heart_max_override_value = 195;
                var heart_rate_zone1 = 0;
                var heart_rate_zone2 = 0;
                var heart_rate_zone3 = 0;
                var heart_rate_zone4 = 0;

                for (let key of keys_arr) {
                    if (msg.content[key] === undefined)
                        return null;
                    if (key === 'ftp') {
                        ftp = msg.content[key];
                        ftpZones[0] = Math.round(ftp * 0.55);
                        ftpZones[1] = Math.round(ftp * 0.75);
                        ftpZones[2] = Math.round(ftp * 0.90);
                        ftpZones[3] = Math.round(ftp * 1.05);
                        ftpZones[4] = Math.round(ftp * 1.20);
                        ftpZones[5] = Math.round(ftp * 1.50);
                    } else if (key === 'age') {
                        age = msg.content[key];
                        maxHeartRate = 220 - age;
                    } else if (key === 'heart_max_override_enable') {
                        heart_max_override_enable = (msg.content[key] === true || msg.content[key] === 'true');
                    } else if (key === 'heart_max_override_value') {
                        heart_max_override_value = msg.content[key];
                    } else if (key === 'heart_rate_zone1') {
                        heart_rate_zone1 = msg.content[key];
                        heartZones[0] = Math.round(maxHeartRate * (msg.content[key] / 100));
                    } else if (key === 'heart_rate_zone2') {
                        heart_rate_zone2 = msg.content[key];
                        heartZones[1] = Math.round(maxHeartRate * (msg.content[key] / 100));
                    } else if (key === 'heart_rate_zone3') {
                        heart_rate_zone3 = msg.content[key];
                        heartZones[2] = Math.round(maxHeartRate * (msg.content[key] / 100));
                    } else if (key === 'heart_rate_zone4') {
                        heart_rate_zone4 = msg.content[key];
                        heartZones[3] = Math.round(maxHeartRate * (msg.content[key] / 100));
                    } else if (key === 'miles_unit') {
                        if(msg.content[key] === true || msg.content[key] === 'true')
                            miles = 0.621371;
                    }
                }
                if(heart_max_override_enable) {
                    maxHeartRate = heart_max_override_value;
                    heartZones[0] = Math.round(maxHeartRate * (heart_rate_zone1 / 100));
                    heartZones[1] = Math.round(maxHeartRate * (heart_rate_zone2 / 100));
                    heartZones[2] = Math.round(maxHeartRate * (heart_rate_zone3 / 100));
                    heartZones[3] = Math.round(maxHeartRate * (heart_rate_zone4 / 100));
                }
                return msg.content;
            }
            return null;
        }, 5000, 3);
    // The workout is loaded only after the settings: the zones and the units are needed to draw
    // it, and with both requests sent at once a workout that arrived first was drawn without
    // zones (all the time in the last power zone and in the last heart rate zone)
    function load_workout_data() {
        let el = new MainWSQueueElement({
            msg: 'getpreviewsessionarray'
        }, function(msg) {
            if (msg.msg === 'R_getpreviewsessionarray') {
                return msg.content;
            }
            return null;
        }, 15000, 3);
        el.enqueue().then(process_arr).catch(function(err) {
            console.error('Error is ' + err);
        }).then(function() {
            // The summary and the charts show now, with their numbers (chart.htm, qz-loading).
            // After a request that failed or timed out, or a failed drawing, too
            document.documentElement.classList.remove('qz-loading');
        });
    }

    el.enqueue().then(function() {
        ensurePowerZones();
        ensureHeartZones();
        load_workout_data();
    }).catch(function(err) {
        console.error('Error is ' + err);
        // without the settings the default zones still split the workout
        ensurePowerZones();
        ensureHeartZones();
        load_workout_data();
    });
}


$(window).on('load', function () {
    dochart_init(); return;

    // DEBUG
    ftpZones[0] = Math.round(ftp * 0.55);
    ftpZones[1] = Math.round(ftp * 0.75);
    ftpZones[2] = Math.round(ftp * 0.90);
    ftpZones[3] = Math.round(ftp * 1.05);
    ftpZones[4] = Math.round(ftp * 1.20);
    ftpZones[5] = Math.round(ftp * 1.50);

    heartZones[0] = 110;
    heartZones[1] = 130;
    heartZones[2] = 150;
    heartZones[3] = 170;

    arr = [{'watts': 50, 'req_power': 150, 'elapsed_s':0,'elapsed_m':0,'elapsed_h':0, 'heart':90, 'resistance': 10, 'req_resistance': 15, 'cadence': 80, 'req_cadence': 90, 'speed': 10, 'inclination': 1, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 60, 'req_power': 150, 'elapsed_s':1,'elapsed_m':1,'elapsed_h':0, 'heart':92, 'resistance': 11, 'req_resistance': 30, 'cadence': 90, 'req_cadence': 100, 'speed': 8, 'inclination': 2, 'peloton_resistance': 20, 'peloton_req_resistance': 25},
           {'watts': 70, 'req_power': 170, 'elapsed_s':2,'elapsed_m':2,'elapsed_h':0, 'heart':110, 'resistance': 12, 'req_resistance': 40, 'cadence': 100, 'req_cadence': 90, 'speed': 9, 'inclination': 2.5, 'peloton_resistance': 30, 'peloton_req_resistance': 35},
           {'watts': 140, 'req_power': 170, 'elapsed_s':3,'elapsed_m':3,'elapsed_h':0, 'heart':115, 'resistance': 16, 'req_resistance': 41, 'cadence': 90, 'req_cadence': 95, 'speed': 11, 'inclination': 1, 'peloton_resistance': 40, 'peloton_req_resistance': 45},
           {'watts': 130, 'req_power': 170, 'elapsed_s':4,'elapsed_m':4,'elapsed_h':0, 'heart':130, 'resistance': 18, 'req_resistance': 43, 'cadence': 95, 'req_cadence': 95, 'speed': 10, 'inclination': 4, 'peloton_resistance': 50, 'peloton_req_resistance': 55},
           {'watts': 160, 'req_power': 170, 'elapsed_s':5,'elapsed_m':5,'elapsed_h':0, 'heart':135, 'resistance': 22, 'req_resistance': 43, 'cadence': 95, 'req_cadence': 95, 'speed': 12, 'inclination': 1, 'peloton_resistance': 60, 'peloton_req_resistance': 15},
           {'watts': 180, 'req_power': 130, 'elapsed_s':6,'elapsed_m':6,'elapsed_h':0, 'heart':140, 'resistance': 31, 'req_resistance': 43, 'cadence': 95, 'req_cadence': 90, 'speed': 10, 'inclination': 3, 'peloton_resistance': 70, 'peloton_req_resistance': 15},
           {'watts': 120, 'req_power': 130, 'elapsed_s':7,'elapsed_m':7,'elapsed_h':0, 'heart':150, 'resistance': 18, 'req_resistance': 35, 'cadence': 95, 'req_cadence': 80, 'speed': 10, 'inclination': 4, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 190, 'req_power': 150, 'elapsed_s':1,'elapsed_m':8,'elapsed_h':0, 'heart':155, 'resistance': 17, 'req_resistance': 35, 'cadence': 95, 'req_cadence': 80, 'speed': 13, 'inclination': 1, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 195, 'req_power': 170, 'elapsed_s':2,'elapsed_m':9,'elapsed_h':0, 'heart':165, 'resistance': 19, 'req_resistance': 30, 'cadence': 80, 'req_cadence': 80, 'speed': 12, 'inclination': 3, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 200, 'req_power': 170, 'elapsed_s':3,'elapsed_m':10,'elapsed_h':0, 'heart':153, 'resistance': 20, 'req_resistance': 25, 'cadence': 90, 'req_cadence': 90, 'speed': 10, 'inclination': 2, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 206, 'req_power': 170, 'elapsed_s':4,'elapsed_m':11,'elapsed_h':0, 'heart':152, 'resistance': 21, 'req_resistance': 35, 'cadence': 90, 'req_cadence': 90, 'speed': 12, 'inclination': 7, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 211, 'req_power': 170, 'elapsed_s':5,'elapsed_m':12,'elapsed_h':0, 'heart':180, 'resistance': 25, 'req_resistance': 35, 'cadence': 90, 'req_cadence': 70, 'speed': 10, 'inclination': 10, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 222, 'req_power': 130, 'elapsed_s':6,'elapsed_m':13,'elapsed_h':0, 'heart':182, 'resistance': 31, 'req_resistance': 35, 'cadence': 80, 'req_cadence': 70, 'speed': 7, 'inclination': 12, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 237, 'req_power': 130, 'elapsed_s':7,'elapsed_m':14,'elapsed_h':0, 'heart':160, 'resistance': 20, 'req_resistance': 50, 'cadence': 90, 'req_cadence': 70, 'speed': 6, 'inclination': 1, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 250, 'req_power': 170, 'elapsed_s':3,'elapsed_m':15,'elapsed_h':0, 'heart':115, 'resistance': 20, 'req_resistance': 50, 'cadence': 90, 'req_cadence': 90, 'speed': 10, 'inclination': 14, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 266, 'req_power': 170, 'elapsed_s':4,'elapsed_m':16,'elapsed_h':0, 'heart':120, 'resistance': 11, 'req_resistance': 35, 'cadence': 80, 'req_cadence': 60, 'speed': 10, 'inclination': 10, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 351, 'req_power': 170, 'elapsed_s':5,'elapsed_m':17,'elapsed_h':0, 'heart':112, 'resistance': 22, 'req_resistance': 23, 'cadence': 80, 'req_cadence': 60, 'speed': 5, 'inclination': 9, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 322, 'req_power': 130, 'elapsed_s':6,'elapsed_m':18,'elapsed_h':0, 'heart':90, 'resistance': 25, 'req_resistance': 23, 'cadence': 80, 'req_cadence': 96, 'speed': 10, 'inclination': 5, 'peloton_resistance': 10, 'peloton_req_resistance': 15},
           {'watts': 257, 'req_power': 130, 'elapsed_s':7,'elapsed_m':19,'elapsed_h':0, 'heart':120, 'resistance': 10, 'req_resistance': 23, 'cadence': 80, 'req_cadence': 97, 'speed': 10, 'inclination': 1, 'workoutName': '45min Power Zone Ride', 'workoutStartDate': '20/12/2021', 'instructorName': "Roberto Viola", 'watts_avg': 200, 'watts_max' : 250, 'heart_avg': 120, 'heart_max' : 150},
            ]
    process_arr(arr);
});
