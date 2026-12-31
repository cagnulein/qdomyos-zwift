window.chartColors = {
    red: 'rgb(255, 29, 0)',
    redt: 'rgb(255, 29, 0, 0.55)',
    orange: 'rgb(255, 159, 64)',
    oranget: 'rgb(255, 159, 64, 0.55)',
    darkorange: 'rgb(255, 140, 0)',
    darkoranget: 'rgb(255, 140, 0, 0.55)',
    orangered: 'rgb(255, 69, 0)',
    orangeredt: 'rgb(255, 69, 0, 0.55)',
    yellow: 'rgb(255, 205, 86)',
    yellowt: 'rgb(255, 205, 86, 0.55)',
    green: 'rgb(75, 192, 192)',
    greent: 'rgb(75, 192, 192, 0.55)',
    blue: 'rgb(54, 162, 235)',
    purple: 'rgb(153, 102, 255)',
    grey: 'rgb(201, 203, 207)',
    greyt: 'rgb(201, 203, 207, 0.55)',
    white: 'rgb(255, 255, 255)',
    whitet: 'rgb(255, 255, 255, 0.55)',
    limegreen: 'rgb(50, 205, 50)',
    limegreent: 'rgb(50, 205, 50, 0.55)',
    gold: 'rgb(255, 215, 0)',
    goldt: 'rgb(255, 215, 0, 0.55)',
    black: 'rgb(0, 0, 0)',
    blackt: 'rgb(0, 0, 0, 0.55)',
    lightsteelblue: 'rgb(176,192,222)',
    lightsteelbluet: 'rgb(176,192,222, 0.55)',
};

var ftp = 200;
var ftpZones = [];
var maxHeartRate = 190;
var heartZones = [];
var miles = 1;
var powerChart = null;
var watts_max = 0;
// the raw power points of the line; the line itself is them or their trailing average
// (Smooth Chart Lines, livesmooth.js), see pushPowerPoint
var rawWatts = [];
var smoothSeconds = 0;

function t(key, fallback) {
    return window.qzTranslate ? window.qzTranslate(key, fallback) : fallback;
}

function powerZoneLabel(number) {
    return t('chart.powerZoneShort', 'power z{number}').replace('{number}', number);
}

var firstElapsedTargetPower = 0;
var trainingProgramRows = [];
var trainingProgramDurations = [];

function isTrueSetting(value) {
    return value === true || value === 'true' || value === 1 || value === '1';
}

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

function openEndedSegmentStyle(ctx) {
    return (ctx.p0.raw && ctx.p0.raw.openEnded) ||
           (ctx.p1.raw && ctx.p1.raw.openEnded) ? [6, 5] : undefined;
}

function trainingProgramBaseDuration(row) {
    const duration = Number(row.duration_s);
    const visualDuration = Number(row.visual_duration_s);
    if (isTrueSetting(row.openEnded)) {
        const fallbackDuration = Number.isFinite(visualDuration) ? visualDuration :
                                 Number.isFinite(duration) ? duration : 1;
        return Math.max(1, fallbackDuration);
    }
    const fallbackDuration = Number.isFinite(duration) ? duration :
                             Number.isFinite(visualDuration) ? visualDuration : 0;
    return Math.max(0, fallbackDuration);
}

function latestPowerWorkoutElapsed() {
    if (!powerChart || !powerChart.data.datasets[0] || !powerChart.data.datasets[0].data.length) {
        return 0;
    }
    return powerChart.data.datasets[0].data[powerChart.data.datasets[0].data.length - 1].x;
}

function rebuildTrainingProgramTarget(updateChart) {
    let powerWorkout = false;
    let elapsed = 0;
    let reqpower = [];

    for (let rowIndex = 0; rowIndex < trainingProgramRows.length; rowIndex++) {
        const el = trainingProgramRows[rowIndex];
        // if the power is ok or it was a power zone workout but this segment is a freeride tag...
        if(el.power !== -1 || powerWorkout) {
            powerWorkout = true;
            const duration = Math.max(0, Math.round(Number(trainingProgramDurations[rowIndex]) || 0));
            const openEnded = isTrueSetting(el.openEnded);
            for (let i=0; i<duration; i++) {
                reqpower.push({
                    x: elapsed++,
                    y: el.power,
                    openEnded: openEnded,
                    segmentLabel: el.segmentLabel || ''
                });
                if(watts_max < el.power)
                    watts_max = el.power;
            }
        }
    }

    powerChart.data.datasets[1].data = reqpower;
    setNormalXScale('power', undefined, Math.max(elapsed, latestPowerWorkoutElapsed()));
    if (!isZoomedPower) {
        powerChart.options.scales.x.min = undefined;
        powerChart.options.scales.x.max = normalXScales.power.max;
    }
    if (updateChart) {
        powerChart.update('none');
    }
}

function process_trainprogram(arr) {
    trainingProgramRows = arr.list || [];
    trainingProgramDurations = trainingProgramRows.map(trainingProgramBaseDuration);
    rebuildTrainingProgramTarget(true);
}

function syncTrainingProgramTimeline(arr, workoutElapsed) {
    if (!trainingProgramRows.length || !powerChart) {
        return;
    }

    const currentRowIndex = Number(arr.training_row_index);
    if (!Number.isFinite(currentRowIndex) || currentRowIndex < 0 || currentRowIndex >= trainingProgramRows.length) {
        return;
    }

    const currentRowElapsed = Math.max(0, Number(arr.training_row_elapsed) || 0);
    const currentRow = trainingProgramRows[currentRowIndex];
    let changed = false;

    const elapsedBeforeCurrent = Math.max(0, workoutElapsed - currentRowElapsed);
    let timelineBeforeCurrent = 0;
    let lastCompletedOpenEndedIndex = -1;
    for (let i = 0; i < currentRowIndex; i++) {
        timelineBeforeCurrent += Number(trainingProgramDurations[i]) || 0;
        if (isTrueSetting(trainingProgramRows[i].openEnded)) {
            lastCompletedOpenEndedIndex = i;
        }
    }

    if (lastCompletedOpenEndedIndex >= 0) {
        const delta = elapsedBeforeCurrent - timelineBeforeCurrent;
        if (Math.abs(delta) >= 1) {
            trainingProgramDurations[lastCompletedOpenEndedIndex] =
                    Math.max(1, (Number(trainingProgramDurations[lastCompletedOpenEndedIndex]) || 1) + delta);
            changed = true;
        }
    }

    if (isTrueSetting(currentRow.openEnded)) {
        const liveDuration = Math.max(1, currentRowElapsed);
        if (Math.abs((Number(trainingProgramDurations[currentRowIndex]) || 0) - liveDuration) >= 1) {
            trainingProgramDurations[currentRowIndex] = liveDuration;
            changed = true;
        }
    }

    if (changed) {
        rebuildTrainingProgramTarget(false);
    }
}

function process_arr(arr) {    
    // Try to get the active canvas - check all possible canvas IDs
    let ctx, div;
    if (document.getElementById('canvas') && document.getElementById('canvas').offsetParent !== null) {
        ctx = document.getElementById('canvas').getContext('2d');
        div = document.getElementById('divcanvas');
    } else if (document.getElementById('canvasFull') && document.getElementById('canvasFull').offsetParent !== null) {
        ctx = document.getElementById('canvasFull').getContext('2d');
        div = document.getElementById('divcanvasFull');
    } else {
        // Fallback to the first available canvas
        ctx = (document.getElementById('canvas') || document.getElementById('canvasFull')).getContext('2d');
        div = document.getElementById('divcanvas') || document.getElementById('divcanvasFull');
    }

    let reqpower = [];
    let reqcadence = [];
    let heart = [];
    let cadence = [];
    let speed = [];
    let inclination = [];
    let resistance = [];
    let watts = [];
    let reqresistance = [];
    let pelotonresistance = [];
    let pelotonreqresistance = [];
    let distributionPowerZones = [];
    let maxEl = 0;
    let saveScreenshot = [];
    let workoutName = '';
    let workoutStartDate = '';
    let instructorName = '';
    let watts_avg = 0;    
    let heart_avg = 0;
    let heart_max = 0;
    let jouls = 0;
    let deviceType = 0;
    let cadence_avg = 0;
    let peloton_resistance_avg = 0;
    let calories = 0;
    let distance = 0;
    saveScreenshot[0] = false;
    saveScreenshot[1] = false;
    saveScreenshot[2] = false;
    saveScreenshot[3] = false;
    saveScreenshot[4] = false;
    saveScreenshot[5] = false;
    saveScreenshot[6] = false;
    saveScreenshot[7] = false;
    distributionPowerZones[0] = 0;
    distributionPowerZones[1] = 0;
    distributionPowerZones[2] = 0;
    distributionPowerZones[3] = 0;
    distributionPowerZones[4] = 0;
    distributionPowerZones[5] = 0;
    distributionPowerZones[6] = 0;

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
        instructorName = el.instructorName;
        watts_avg = el.watts_avg;
        if(watts_max < el.watts)
            watts_max = el.watts;
        heart_avg = el.heart_avg;
        heart_max = el.heart_max;
        jouls = el.jouls;
        deviceType = el.deviceType;
        peloton_resistance_avg = el.peloton_resistance_avg;
        cadence_avg = el.cadence_avg;
        distance = el.distance;
        calories = el.calories;
        maxEl = time;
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
        // they are added from the process_trainprogram()
        //reqpower.push(reqpowerel);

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
        inclinationel.y = el.inclination;
        inclination.push(inclinationel);

        if(el.target_power > 0) { // in order to add only metrics of the training program
            if(firstElapsedTargetPower === 0) {
                firstElapsedTargetPower = el.elapsed_s + (el.elapsed_m * 60) + (el.elapsed_h * 3600);
            }
            wattel.x = (el.elapsed_s + (el.elapsed_m * 60) + (el.elapsed_h * 3600)) - firstElapsedTargetPower;
            wattel.y = el.watts;
            watts.push(wattel);
        }
    }

    rawWatts = watts;
    const powerChartTop = (watts_max > ftpZones[3] * 2 ? watts_max + 10 : ftpZones[3] * 2);
    const powerZoneLabelPositions = [
        Math.round(ftpZones[0] / 2),
        Math.round((ftpZones[0] + ftpZones[1]) / 2),
        Math.round((ftpZones[1] + ftpZones[2]) / 2),
        Math.round((ftpZones[2] + ftpZones[3]) / 2),
        Math.round((ftpZones[3] + ftpZones[4]) / 2),
        Math.round((ftpZones[4] + ftpZones[5]) / 2),
        Math.round((ftpZones[5] + powerChartTop) / 2)
    ];

    const backgroundFill = {
      id: 'custom_canvas_background_color',
      beforeDraw: (chart) => {
        const ctx = chart.canvas.getContext('2d');
        ctx.save();
        ctx.globalCompositeOperation = 'destination-over';
        ctx.fillStyle = 'white';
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
                backgroundColor: window.chartColors.red,
                borderColor: window.chartColors.red,
                cubicInterpolationMode: 'monotone',
                data: smoothTrailing(watts, smoothSeconds),
                fill: false,
                pointRadius: 0,
                borderWidth: 2,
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
                borderWidth: 2,
                segment: {
                    borderDash: openEndedSegmentStyle
                },
            },
            ]
        },
        options: {           
            responsive: true,
            aspectRatio: div.width / div.height,
            grid: {
                zeroLineColor: 'rgba(0,255,0,1)'
            },
            plugins: {
                /*
                title:{
                    display:true,
                    backgroundColor: "#1d2330",
                    padding: {
                        top: 2,
                        bottom: 2
                    },
                    text:'Watt'
                },*/
                tooltip: {
                    enabled: false,
                },
                legend: {
                    display: false
                },
                annotation: {
                        annotations: {
                            box1: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: 0,
                            yMax: ftpZones[0],
                            backgroundColor: "#d6d6d620"
                            },
                            box2: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[0],
                            yMax: ftpZones[1],
                            backgroundColor: window.chartColors.limegreent,
                            },
                            box3: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[1],
                            yMax: ftpZones[2],
                            backgroundColor: window.chartColors.goldt,
                            },
                            box4: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[2],
                            yMax: ftpZones[3],
                            backgroundColor: window.chartColors.oranget,
                            },
                            box5: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[3],
                            yMax: ftpZones[4],
                            backgroundColor: window.chartColors.darkoranget,
                            },
                            box6: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[4],
                            yMax: ftpZones[5],
                            backgroundColor: window.chartColors.orangeredt,
                            },
                            box7: {
                            // Indicates the type of annotation
                            type: 'box',
                            adjustScaleRange: false,
                            yMin: ftpZones[5],
                            yMax: powerChartTop,
                            backgroundColor: window.chartColors.redt,
                            },
                        }
                      }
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
                    afterBuildTicks: timeAxisTicks, // globals.js
                    ticks: {
                        callback: function(value, index, values) {
                            return timeAxisLabel(value, this);
                        },
                        // a long label (hh:mm:ss of the zoom) is skipped, not turned and cut at the bottom
                        maxRotation: 0,
                        padding: -20,
                        //stepSize: 300,
                        align: "end",
                    },
                    //max: maxEl,
                },
                y: {
                    display: true,
                    title: {
                        display: false,
                        text: 'Watt'
                    },
                    min: 0,
                    suggestedMax: (watts_max > ftpZones[4] + 10 ? watts_max + 10 : ftpZones[4] + 10),
                    ticks: {
                        stepSize: 1,
                        autoSkip: false,
                        callback: value => powerZoneLabelPositions.includes(value) ?
                            value === powerZoneLabelPositions[0] ? powerZoneLabel(1) :
                            value === powerZoneLabelPositions[1] ? powerZoneLabel(2) :
                            value === powerZoneLabelPositions[2] ? powerZoneLabel(3) :
                            value === powerZoneLabelPositions[3] ? powerZoneLabel(4) :
                            value === powerZoneLabelPositions[4] ? powerZoneLabel(5) :
                            value === powerZoneLabelPositions[5] ? powerZoneLabel(6) :
                            value === powerZoneLabelPositions[6] ? powerZoneLabel(7) : undefined : undefined,
                        color: 'black',
                        padding: -70,
                        align: 'end',
                        z: 1,
                    }
                }
            }
        }
    };
    powerChart = new Chart(ctx, config);
    setNormalXScale('power', powerChart.options.scales.x.min, powerChart.options.scales.x.max);

    refresh();
}

// Global variables for zoom functionality
var isZoomedPower = false;
var isZoomedHeart = false;
var currentTime = 0;
var zoomUpdateIntervalPower = null;
var zoomUpdateIntervalHeart = null;
var normalXScales = {
    power: {min: undefined, max: undefined},
    heart: {min: undefined, max: undefined}
};

function setNormalXScale(chartType, min, max) {
    normalXScales[chartType] = {min: min, max: max};
}

function restoreNormalXScale(chart, chartType) {
    const normalScale = normalXScales[chartType] || {};
    chart.options.scales.x.min = normalScale.min;
    chart.options.scales.x.max = normalScale.max;
    chart.options.scales.x.ticks.stepSize = undefined;
    chart.options.scales.x.ticks.maxTicksLimit = undefined;
}

// Function to toggle zoom mode
window.toggleChartZoom = function(chartType, enabled) {
    if (chartType === 'power' && powerChart) {
        isZoomedPower = enabled;
        
        if (enabled) {
            startZoomMode('power');
        } else {
            stopZoomMode('power');
        }
    } else if (chartType === 'heart' && window.heartChart) {
        isZoomedHeart = enabled;
        
        if (enabled) {
            startZoomMode('heart');
        } else {
            stopZoomMode('heart');
        }
    }
};

function startZoomMode(chartType) {
    if (chartType === 'power' && powerChart) {
        // Update zoom range every 1 second to follow "now"
        zoomUpdateIntervalPower = setInterval(function() {
            updateZoomRange('power');
        }, 1000);
        
        // Initial zoom setup
        updateZoomRange('power');
    } else if (chartType === 'heart' && window.heartChart) {
        // Update zoom range every 1 second to follow "now"
        zoomUpdateIntervalHeart = setInterval(function() {
            updateZoomRange('heart');
        }, 1000);
        
        // Initial zoom setup
        updateZoomRange('heart');
    }
}

function stopZoomMode(chartType) {
    if (chartType === 'power' && powerChart) {
        // Clear the interval
        if (zoomUpdateIntervalPower) {
            clearInterval(zoomUpdateIntervalPower);
            zoomUpdateIntervalPower = null;
        }
        
        // Reset to show all data and restore the normal training-program range.
        restoreNormalXScale(powerChart, 'power');
        powerChart.update('none');
    } else if (chartType === 'heart' && window.heartChart) {
        // Clear the interval
        if (zoomUpdateIntervalHeart) {
            clearInterval(zoomUpdateIntervalHeart);
            zoomUpdateIntervalHeart = null;
        }
        
        // Reset to show all data and restore the normal training-program range.
        restoreNormalXScale(window.heartChart, 'heart');
        window.heartChart.update('none');
    }
}

function updateZoomRange(chartType) {
    if (chartType === 'power' && powerChart && powerChart.data.datasets[0] && powerChart.data.datasets[0].data) {
        // Get the latest data point time (current time)
        let latestDataPoint = powerChart.data.datasets[0].data[powerChart.data.datasets[0].data.length - 1];
        if (!latestDataPoint) return;
        
        currentTime = latestDataPoint.x;
        
        // Set zoom range: -30s to +2min from current time
        let zoomStart = Math.max(0, currentTime - 30);  // -30 seconds, but not below 0
        let zoomEnd = currentTime + 120;  // +2 minutes
        
        // Update chart scale with proper tick configuration for zoom
        powerChart.options.scales.x.min = zoomStart;
        powerChart.options.scales.x.max = zoomEnd;
        // the ticks: timeAxisTicks of globals.js (30 s on this range); no maxTicksLimit, so that
        // Chart.js can skip labels that do not fit (hh:mm:ss after an hour)
        powerChart.update('none');
    } else if (chartType === 'heart' && window.heartChart && window.heartChart.data.datasets[0] && window.heartChart.data.datasets[0].data) {
        // Get the latest data point time (current time)
        let latestDataPoint = window.heartChart.data.datasets[0].data[window.heartChart.data.datasets[0].data.length - 1];
        if (!latestDataPoint) return;
        
        currentTime = latestDataPoint.x;
        
        // Set zoom range: -30s to +2min from current time
        let zoomStart = Math.max(0, currentTime - 30);  // -30 seconds, but not below 0
        let zoomEnd = currentTime + 120;  // +2 minutes
        
        // Update chart scale with proper tick configuration for zoom
        window.heartChart.options.scales.x.min = zoomStart;
        window.heartChart.options.scales.x.max = zoomEnd;
        // the ticks: timeAxisTicks of globals.js, as for the power chart above
        window.heartChart.update('none');
    }
}

function refresh() {
    el = new MainWSQueueElement({
        msg: null
    }, function(msg) {
        if (msg.msg === 'workout') {
            return msg.content;
        }
        return null;
    }, 2000, 1);
    el.enqueue().then(process_workout).catch(function(err) {
        console.error('Error is ' + err);
        refresh();
    });    
}

// A new power point: to rawWatts, and to the line as it is (the line is rawWatts itself when the
// smoothing is off) or as the trailing average with the points before it
function pushPowerPoint(point) {
    rawWatts.push(point);
    if (powerChart.data.datasets[0].data !== rawWatts)
        powerChart.data.datasets[0].data.push({x: point.x, y: trailingAverage(rawWatts, rawWatts.length - 1, smoothSeconds)});
}

function process_workout(arr) {    
    let elapsed = arr.elapsed_s + (arr.elapsed_m * 60) + (arr.elapsed_h * 3600);
    if(arr.target_power > 0) { // in order to add only metrics of the training program
        if(firstElapsedTargetPower === 0) {
            firstElapsedTargetPower = elapsed;
            rawWatts = [];
            powerChart.data.datasets[0].data = smoothTrailing(rawWatts, smoothSeconds);
        }
    }

    const workoutElapsed = elapsed - firstElapsedTargetPower;
    if (arr.target_power > 0) {
        syncTrainingProgramTimeline(arr, workoutElapsed);
    }
    // the connection to the equipment is lost: these are the last watts received
    const watts = arr.watts_not_recorded ? 0 : arr.watts;
    pushPowerPoint({x: workoutElapsed, y: watts});
    if (normalXScales.power.max !== undefined && workoutElapsed > normalXScales.power.max) {
        setNormalXScale('power', normalXScales.power.min, workoutElapsed);
        if (!isZoomedPower) {
            powerChart.options.scales.x.max = workoutElapsed;
        }
    }
    if(watts_max < watts)
        watts_max = watts;
    powerChart.update();
    refresh();
}

function dochart_init() {
    // own list: dochartliveheart.js on the same page sets a global keys_arr of its own before the
    // answer comes, and chart_smooth_lines is not in it
    const keys_arr = ['ftp', 'miles_unit', 'age', 'heart_rate_zone1', 'heart_rate_zone2', 'heart_rate_zone3', 'heart_rate_zone4', 'heart_max_override_enable', 'heart_max_override_value', 'chart_smooth_lines']

    function load_training_program() {
        let el = new MainWSQueueElement({
            msg: 'gettrainingprogram'
        }, function(msg) {
            if (msg.msg === 'R_gettrainingprogram') {
                return msg.content;
            }
            return null;
        }, 15000, 3);
        el.enqueue().then(process_trainprogram).catch(function(err) {
            console.error('Error is ' + err);
        });
    }

    function load_workout_data() {
        let el = new MainWSQueueElement({
            msg: 'getsessionarray'
        }, function(msg) {
            if (msg.msg === 'R_getsessionarray') {
                return msg.content;
            }
            return null;
        }, 15000, 3);
        el.enqueue().then(function(arr) {
            process_arr(arr);
            load_training_program();
        }).catch(function(err) {
            console.error('Error is ' + err);
        });
    }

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
                        heart_max_override_enable = isTrueSetting(msg.content[key]);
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
                    } else if (key === 'chart_smooth_lines') {
                        smoothSeconds = liveSmoothWindow(msg.content[key]);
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
    el.enqueue().then(function() {
        ensurePowerZones();
        load_workout_data();
    }).catch(function(err) {
        console.error('Error is ' + err);
        ensurePowerZones();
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
           {'watts': 257, 'req_power': 130, 'elapsed_s':7,'elapsed_m':19,'elapsed_h':0, 'heart':120, 'resistance': 10, 'req_resistance': 23, 'cadence': 80, 'req_cadence': 97, 'speed': 10, 'inclination': 1, 'workoutName': '45min Power Zone Ride', 'workoutStartDate': '20/12/2021', 'instructorName': "Robin Arzon", 'watts_avg': 200, 'watts_max' : 351, 'heart_avg': 120, 'heart_max' : 150, 'jouls': 138000, 'calories': 950, 'distance': 11, 'cadence_avg': 65, 'peloton_resistance_avg': 22, 'deviceType': 1},
            ]
    process_arr(arr);
});

$(document).ready(function () {
    $('#loading').hide();
});
