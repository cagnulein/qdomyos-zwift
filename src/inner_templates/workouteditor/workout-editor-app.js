(function () {
    const state = {
        miles: false,
        device: 'bike',
        intervals: [],
        programs: [],
        programFiles: {}, // Map of program name -> file object (with url, path, etc.)
        showAdvanced: false,
        lastSaved: '',
        sourceFit: false,
        loading: false,
        translations: {}
    };

    // The units the speed and distance of the intervals are in now (null before the first answer
    // of the app): a reopening converts from these, not from the units seen when it was asked -
    // two reopenings before the replies would convert twice (qzEditorReopened)
    let intervalsMiles = null;

    const selectors = {};
    const DEVICE_KEYS = ['bike', 'treadmill', 'elliptical', 'rower', 'jumprope', 'stairclimber'];

    function t(key, fallback) {
        if (window.qzTranslate) {
            return window.qzTranslate(key, fallback);
        }
        return fallback || key;
    }

    // A translated screen reader name with its {placeholders} filled in
    function tAria(key, fallback, values) {
        let text = t(key, fallback);
        Object.keys(values).forEach(name => {
            text = text.split(`{${name}}`).join(values[name]);
        });
        return text;
    }

    // Units are stored and compared in English ('W', '% FTP'); only the displayed text is translated
    const UNIT_KEYS = {
        'W': 'unit.w', 'rpm': 'unit.rpm', 'km': 'unit.km', 'mi': 'unit.mi', 'km/h': 'unit.kmh', 'mph': 'unit.mph',
        'min/km': 'unit.minPerKm', 'min/mi': 'unit.minPerMi', 'lvl': 'unit.level', 'spm': 'unit.spm'
    };

    function unitLabel(unit) {
        return UNIT_KEYS[unit] ? t(UNIT_KEYS[unit], unit) : unit;
    }

    const FIELD_DEFS = [
        { key: 'name', labelKey: 'workoutEditor.label', label: 'Label', type: 'text', group: 'basic', devices: 'all' },
        { key: 'duration', labelKey: 'workoutEditor.duration', label: 'Duration', type: 'duration', group: 'basic', devices: 'all' },
        { key: 'waitForLap', label: 'Wait for Lap', type: 'bool', group: 'advanced', devices: 'all', noToggle: true },
        { key: 'distance', labelKey: 'workoutEditor.distance', label: 'Distance', type: 'number', unitKey: 'distance', step: 0.1, min: 0, group: 'basic', devices: 'all', defaultValue: -1 },
        { key: 'speed', labelKey: 'workoutEditor.speed', label: 'Speed', type: 'number', unitKey: 'speed', step: 0.1, min: 0, group: 'basic', devices: ['treadmill'], defaultValue: () => state.miles ? 6.0 : 9.5 },
        { key: 'speedto', labelKey: 'workoutEditor.speed', label: 'Speed', type: 'number', unitKey: 'speed', step: 0.1, min: 0, group: 'basic', devices: ['treadmill'], rampOf: 'speed' },
        { key: 'pace', labelKey: 'workoutEditor.pace', label: 'Pace', type: 'pace', unitKey: 'pace', group: 'basic', devices: ['treadmill'], syncWith: 'speed' },
        { key: 'paceto', labelKey: 'workoutEditor.pace', label: 'Pace', type: 'pace', unitKey: 'pace', group: 'basic', devices: ['treadmill'], syncWith: 'speedto', rampOf: 'speed' },
        { key: 'inclination', labelKey: 'workoutEditor.incline', label: 'Incline', type: 'number', unitSuffix: '%', step: 0.5, min: -10, max: 40, group: 'basic', devices: ['treadmill', 'elliptical'], defaultValue: 1.0 },
        { key: 'inclinationto', labelKey: 'workoutEditor.incline', label: 'Incline', type: 'number', unitSuffix: '%', step: 0.5, min: -10, max: 40, group: 'basic', devices: ['treadmill', 'elliptical'], rampOf: 'inclination' },
        { key: 'resistance', labelKey: 'workoutEditor.resistance', label: 'Resistance', type: 'number', step: 1, min: 0, max: 100, group: 'basic', devices: ['bike', 'elliptical', 'rower'], defaultValue: 20 },
        { key: 'resistanceto', labelKey: 'workoutEditor.resistance', label: 'Resistance', type: 'number', step: 1, min: 0, max: 100, group: 'basic', devices: ['bike', 'elliptical', 'rower'], rampOf: 'resistance' },
        { key: 'cadence', labelKey: 'workoutEditor.cadence', label: 'Cadence', type: 'number', unitSuffix: 'rpm', min: 0, max: 300, group: 'basic', devices: ['bike', 'elliptical', 'rower', 'treadmill'], defaultValue: 80 },
        { key: 'cadenceto', labelKey: 'workoutEditor.cadence', label: 'Cadence', type: 'number', unitSuffix: 'rpm', min: 0, max: 300, group: 'basic', devices: ['bike', 'elliptical', 'rower'], rampOf: 'cadence' },
        { key: 'power', labelKey: 'workoutEditor.power', label: 'Power', type: 'number', unitSuffix: 'W', min: 0, max: 3000, group: 'basic', devices: ['bike', 'rower', 'treadmill'], defaultValue: 150 },
        { key: 'powerto', labelKey: 'workoutEditor.power', label: 'Power', type: 'number', unitSuffix: 'W', min: 0, max: 3000, group: 'basic', devices: ['bike', 'rower'], rampOf: 'power' },
        { key: 'powerrampunit', labelKey: 'workoutEditor.powerRampUnit', label: 'Ramp Unit', type: 'select', options: ['W', '% FTP'], group: 'basic', devices: ['bike', 'rower'], defaultValue: 'W', rampOf: 'power' },
        { key: 'lower_cadence', label: 'Cadence Min', type: 'number', unitSuffix: 'rpm', min: 0, max: 300, group: 'advanced', devices: 'all' },
        { key: 'upper_cadence', label: 'Cadence Max', type: 'number', unitSuffix: 'rpm', min: 0, max: 300, group: 'advanced', devices: 'all' },
        { key: 'forcespeed', labelKey: 'workoutEditor.forceSpeed', label: 'Force Speed', type: 'bool', group: 'basic', devices: ['treadmill'], linkedTo: 'speed' },
        { key: 'pidHRMode', labelKey: 'workoutEditor.pidHrMode', label: 'HR PID actuator', type: 'select', options: [
            { value: 'default', labelKey: 'workoutEditor.pidHrModeDefault', label: 'Default' },
            { value: 'speed', labelKey: 'workoutEditor.pidHrModeSpeed', label: 'Speed' },
            { value: 'inclination', labelKey: 'workoutEditor.pidHrModeInclination', label: 'Inclination' }
        ], group: 'advanced', devices: ['treadmill'], defaultValue: 'default', noToggle: true },
        { key: 'fanspeed', labelKey: 'workoutEditor.fan', label: 'Fan', type: 'number', min: 0, max: 8, group: 'advanced', devices: 'all', defaultValue: 0 },
        { key: 'requested_peloton_resistance', labelKey: 'workoutEditor.pelotonResistance', label: 'Peloton Res.', type: 'number', min: -1, max: 100, group: 'advanced', devices: ['bike'] },
        { key: 'loopTimeHR', labelKey: 'workoutEditor.hrLoop', label: 'HR Loop (s)', type: 'number', min: 1, max: 60, group: 'advanced', devices: 'all' },
        { key: 'zoneHR', labelKey: 'workoutEditor.hrZone', label: 'HR Zone', type: 'number', min: -1, max: 5, group: 'advanced', devices: 'all' },
        { key: 'HRmin', labelKey: 'workoutEditor.hrMin', label: 'HR Min', type: 'number', min: -1, max: 240, group: 'advanced', devices: 'all' },
        { key: 'HRmax', labelKey: 'workoutEditor.hrMax', label: 'HR Max', type: 'number', min: -1, max: 240, group: 'advanced', devices: 'all' },
        { key: 'minSpeed', labelKey: 'workoutEditor.minSpeed', label: 'Min Speed', type: 'number', unitKey: 'speed', group: 'advanced', devices: ['treadmill', 'bike'] },
        { key: 'maxSpeed', labelKey: 'workoutEditor.maxSpeed', label: 'Max Speed', type: 'number', unitKey: 'speed', group: 'advanced', devices: ['treadmill', 'bike'] },
        { key: 'maxInclination', labelKey: 'workoutEditor.maxInclination', label: 'Max Incline', type: 'number', unitSuffix: '%', step: 0.5, min: -10, max: 40, group: 'advanced', devices: ['treadmill'] },
        { key: 'maxResistance', labelKey: 'workoutEditor.maxResistance', label: 'Max Resistance', type: 'number', min: -1, max: 100, group: 'advanced', devices: ['bike', 'elliptical'] },
        { key: 'mets', label: 'METS', type: 'number', min: -1, max: 40, group: 'advanced', devices: 'all' }
    ];

    // The targets that can go gradually from one value to another over an interval: the target field holds the start,
    // the field with rampOf the end. rise - how far above the start the end is when the ramp is switched on
    const RAMPS = {
        speed: { to: 'speedto', rise: 2 },
        inclination: { to: 'inclinationto', rise: 4 },
        resistance: { to: 'resistanceto', rise: 10 },
        cadence: { to: 'cadenceto', rise: 10 },
        power: { to: 'powerto', rise: 80 }
    };

    function hasRamp(key) {
        return !!RAMPS[key] && isFieldValidForDevice(findField(RAMPS[key].to), state.device);
    }

    // A ramp needs the length of the interval in time
    function timed(row) {
        return row.__enabled_duration !== false && row.waitForLap !== true;
    }

    function canRamp(row, key) {
        return hasRamp(key) && row['__enabled_' + key] !== false && timed(row);
    }

    function rampOn(row, key) {
        return row['__ramp_' + key] === true && canRamp(row, key);
    }

    function findField(key) {
        return FIELD_DEFS.find(f => f.key === key);
    }

    function rampInFtp(row) {
        return rampOn(row, 'power') && row.powerrampunit === '% FTP';
    }

    function rampNeedsDuration() {
        return t('workoutEditor.rampNeedsDuration', 'Needs a duration: the value changes over time');
    }

    function toggleRamp(index, key) {
        const row = state.intervals[index];
        const ramp = RAMPS[key];
        if (!timed(row)) {
            document.getElementById(`field-error-${index}-${key}`).textContent =
                [fieldError(findField(key), row), rampNeedsDuration()].filter(Boolean).join('. ');
            return;
        }
        if (row['__enabled_' + key] === false) {
            // the same as its checkbox, which also fills in an empty value
            const box = selectors.intervalList.querySelector(`input[type="checkbox"][data-index="${index}"][data-key="${key}"]`);
            if (box) {
                box.click();
            }
            row['__ramp_' + key] = false;
        }
        if (rampOn(row, key)) {
            row['__ramp_' + key] = false;
            leaveFtpUnit(row);
        } else {
            row['__ramp_' + key] = true;
            if (row[ramp.to] === undefined) {
                const max = findField(ramp.to).max;
                const end = Math.round(((Number(row[key]) || 0) + ramp.rise) * 10) / 10;
                row[ramp.to] = max === undefined ? end : Math.min(max, end);
            }
        }
        renderIntervals();
        updateChart();
        const button = selectors.intervalList.querySelector(`button[data-index="${index}"][data-ramp="${key}"]`);
        if (button) {
            button.focus();
        }
    }

    // An interval without a power ramp (switched off, or the machine or the interval cannot have one now) has its power
    // in watts, and the ramp goes on in watts when it is back. watts: the start as the app counted it, for a workout
    // just loaded
    function leaveFtpUnit(row, watts) {
        if (row.powerrampunit !== '% FTP' || rampOn(row, 'power')) {
            return;
        }
        setPowerUnit(row, 'W');
        if (watts !== undefined) {
            row.power = watts;
        }
    }

    // Both ends of a power ramp in the other unit
    function setPowerUnit(row, unit) {
        if ((row.powerrampunit || 'W') === unit) {
            return;
        }
        ['power', 'powerto'].forEach(key => {
            if (row[key] !== undefined) {
                row[key] = Math.round(unit === 'W' ? ftpToWatts(row[key]) : Number(row[key]) * 100 / (state.ftp || 200));
            }
        });
        row.powerrampunit = unit;
    }

    function ftpToWatts(percent) {
        return Number(percent) / 100 * (state.ftp || 200);
    }

    // The points of a ramp on the chart
    function rampPoints(row, key, start, end) {
        const inFtp = key === 'power' && rampInFtp(row);
        const from = inFtp ? ftpToWatts(row[key]) : Number(row[key]);
        const to = inFtp ? ftpToWatts(row[RAMPS[key].to]) : Number(row[RAMPS[key].to]);
        if (key !== 'resistance') {
            return [{ x: start, y: from }, { x: end, y: to }];
        }
        // the resistance goes by whole levels
        const levels = Math.round(Math.abs(to - from)) + 1;
        const points = [];
        for (let i = 0; i < levels; i++) {
            const y = from < to ? from + i : from - i;
            points.push({ x: start + (end - start) * i / levels, y });
            points.push({ x: start + (end - start) * (i + 1) / levels, y });
        }
        return points;
    }

    const SERIES_DEFS = {
        treadmill: [
            { key: 'speed', label: () => t('workoutEditor.speed', 'Speed'), color: '#42a5f5', unit: () => state.miles ? 'mph' : 'km/h', axisLabel: () => state.miles ? t('workoutEditor.speedMph', 'Speed (mph)') : t('workoutEditor.speedKmh', 'Speed (km/h)') },
            { key: 'inclination', label: () => t('workoutEditor.incline', 'Incline'), color: '#26c6da', unit: () => '%', axisLabel: () => t('workoutEditor.inclinePercent', 'Incline (%)') }
        ],
        bike: [
            { key: 'resistance', label: () => t('workoutEditor.resistance', 'Resistance'), color: '#ab47bc', unit: () => 'lvl', axisLabel: () => t('workoutEditor.resistance', 'Resistance') },
            { key: 'cadence', label: () => t('workoutEditor.cadence', 'Cadence'), color: '#29b6f6', unit: () => 'rpm', axisLabel: () => t('workoutEditor.cadenceRpm', 'Cadence (rpm)') },
            { key: 'power', label: () => t('workoutEditor.power', 'Power'), color: '#ef6c00', unit: () => 'W', axisLabel: () => t('workoutEditor.powerW', 'Power (W)'), stepped: false }
        ],
        elliptical: [
            { key: 'resistance', label: () => t('workoutEditor.resistance', 'Resistance'), color: '#7e57c2', unit: () => 'lvl', axisLabel: () => t('workoutEditor.resistance', 'Resistance') },
            { key: 'inclination', label: () => t('workoutEditor.ramp', 'Ramp'), color: '#66bb6a', unit: () => '%', axisLabel: () => t('workoutEditor.rampPercent', 'Ramp (%)') }
        ],
        rower: [
            { key: 'resistance', label: () => t('workoutEditor.resistance', 'Resistance'), color: '#7e57c2', unit: () => 'lvl', axisLabel: () => t('workoutEditor.resistance', 'Resistance') },
            { key: 'power', label: () => t('workoutEditor.power', 'Power'), color: '#fb8c00', unit: () => 'W', axisLabel: () => t('workoutEditor.powerW', 'Power (W)'), stepped: false },
            { key: 'cadence', label: () => t('workoutEditor.strokeRate', 'Stroke Rate'), color: '#26a69a', unit: () => 'spm', axisLabel: () => t('workoutEditor.strokesPerMinute', 'Strokes/min') }
        ],
        jumprope: [],
        stairclimber: []
    };

    // Default values that indicate a field should not be enabled
    const DEFAULT_DISABLED_VALUES = {
        distance: -1,
        speed: -1,
        cadence: -1,
        lower_cadence: -1,
        upper_cadence: -1,
        resistance: -1,
        power: -1,
        inclination: -200,
        requested_peloton_resistance: -1,
        zoneHR: -1,
        HRmin: -1,
        HRmax: -1,
        minSpeed: -1,
        maxSpeed: -1,
        maxInclination: -1,
        maxResistance: -1,
        mets: -1,
        fanspeed: -1
    };

    // Custom dialog system for iOS WebView compatibility
    // iOS WebView doesn't properly support prompt() and confirm()
    const dialog = {
        elements: {},

        init() {
            this.elements.container = document.getElementById('customDialog');
            this.elements.title = document.getElementById('customDialogTitle');
            this.elements.message = document.getElementById('customDialogMessage');
            this.elements.input = document.getElementById('customDialogInput');
            this.elements.cancelBtn = document.getElementById('customDialogCancel');
            this.elements.confirmBtn = document.getElementById('customDialogConfirm');
        },

        show(title, message, options = {}) {
            return new Promise((resolve) => {
                console.log('[dialog.show] Title:', title, 'Message:', message, 'Options:', options);

                // Set content
                this.elements.title.textContent = title;
                this.elements.message.textContent = message;

                // Configure input field
                if (options.input) {
                    this.elements.input.classList.remove('hidden');
                    this.elements.input.value = options.defaultValue || '';
                    this.elements.input.placeholder = options.placeholder || '';
                } else {
                    this.elements.input.classList.add('hidden');
                }

                // Configure cancel button
                if (options.showCancel !== false) {
                    this.elements.cancelBtn.classList.remove('hidden');
                } else {
                    this.elements.cancelBtn.classList.add('hidden');
                }

                // Set button labels
                this.elements.cancelBtn.textContent = options.cancelLabel || t('common.cancel', 'Cancel');
                this.elements.confirmBtn.textContent = options.confirmLabel || t('common.ok', 'OK');

                // Show dialog
                this.elements.container.classList.remove('hidden');
                this.elements.container.setAttribute('aria-hidden', 'false');

                // Focus input if present; otherwise focus the confirm button for screen readers.
                setTimeout(() => {
                    if (options.input) {
                        this.elements.input.focus();
                    } else {
                        this.elements.confirmBtn.focus();
                    }
                }, 100);

                // Handle buttons
                const handleConfirm = () => {
                    cleanup();
                    const result = options.input ? this.elements.input.value : true;
                    console.log('[dialog.show] Confirmed with result:', result);
                    resolve(result);
                };

                const handleCancel = () => {
                    cleanup();
                    console.log('[dialog.show] Cancelled');
                    resolve(null);
                };

                const handleKeyPress = (e) => {
                    if (e.key === 'Enter') {
                        e.preventDefault();
                        handleConfirm();
                    } else if (e.key === 'Escape') {
                        e.preventDefault();
                        handleCancel();
                    }
                };

                const cleanup = () => {
                    this.elements.confirmBtn.removeEventListener('click', handleConfirm);
                    this.elements.cancelBtn.removeEventListener('click', handleCancel);
                    this.elements.input.removeEventListener('keypress', handleKeyPress);
                    this.elements.container.classList.add('hidden');
                    this.elements.container.setAttribute('aria-hidden', 'true');
                };

                this.elements.confirmBtn.addEventListener('click', handleConfirm);
                this.elements.cancelBtn.addEventListener('click', handleCancel);
                this.elements.input.addEventListener('keypress', handleKeyPress);
            });
        },

        confirm(message, title = t('common.confirm', 'Confirm')) {
            console.log('[dialog.confirm] Message:', message);
            return this.show(title, message, { showCancel: true });
        },

        prompt(message, defaultValue = '', title = t('common.input', 'Input')) {
            console.log('[dialog.prompt] Message:', message, 'Default:', defaultValue);
            return this.show(title, message, {
                input: true,
                defaultValue,
                showCancel: true
            });
        },

        alert(message, title = t('common.alert', 'Alert')) {
            console.log('[dialog.alert] Message:', message);
            return this.show(title, message, { showCancel: false });
        }
    };

    document.addEventListener('DOMContentLoaded', () => {
        cacheDom();
        bindEvents();
        // The interval fields and the chart labels are built in JavaScript, and the translations
        // usually arrive after the first render: rebuild them once they are here (updateStatus for
        // the screen reader name of the chart)
        document.addEventListener('qz-translations-updated', () => {
            renderIntervals();
            updateChart();
            updateStatus();
        });
        // The interval buttons are icons in the modern look and text in the classic one: build
        // them again when the app switches the look while the editor is open
        window.addEventListener('qzthemechange', renderIntervals);
        bootstrap();
        if (window.QZ_OFFLINE) {
            announce(t('workoutEditor.offlineLoadSaveStartDisabled', 'Offline mode: load/save/start disabled'), true);
            updateControls();
        }
    });

    function cacheDom() {
        selectors.name = document.getElementById('workoutName');
        selectors.device = document.getElementById('deviceSelect');
        selectors.advanced = document.getElementById('advancedToggle');
        selectors.intervalList = document.getElementById('intervalList');
        selectors.addInterval = document.getElementById('addInterval');
        selectors.repeatSelection = document.getElementById('repeatSelection');
        selectors.clearIntervals = document.getElementById('clearIntervals');
        selectors.newWorkout = document.getElementById('newWorkout');
        selectors.pasteClipboard = document.getElementById('pasteClipboard');
        selectors.saveWorkout = document.getElementById('saveWorkout');
        selectors.saveStartWorkout = document.getElementById('saveStartWorkout');
        selectors.programSelect = document.getElementById('programSelect');
        selectors.loadProgram = document.getElementById('loadProgram');
        selectors.deleteProgram = document.getElementById('deleteProgram');
        selectors.refreshPrograms = document.getElementById('refreshPrograms');
        selectors.statusDuration = document.getElementById('statusDuration');
        selectors.statusIntervals = document.getElementById('statusIntervals');
        selectors.statusMessage = document.getElementById('statusMessage');
        selectors.offlineBanner = document.getElementById('offlineBanner');
        selectors.workoutChart = document.getElementById('workoutChart');

        // Initialize custom dialog system for iOS WebView compatibility
        dialog.init();
    }

    function bindEvents() {
        // The chart card is titled with the workout name: follow it while it is typed
        selectors.name.addEventListener('input', updateChart);
        selectors.device.addEventListener('change', () => {
            if (window.QZ_OFFLINE) {
                state.device = selectors.device.value;
                renderIntervals();
                updateChart();
                return;
            }
            setDevice(selectors.device.value);
        });
        selectors.advanced.addEventListener('change', () => {
            state.showAdvanced = selectors.advanced.checked;
            renderIntervals();
            updateChart();
        });
        selectors.addInterval.addEventListener('click', () => {
            addInterval();
            announce(t('workoutEditor.intervalAdded', 'Interval added'));
        });
        selectors.repeatSelection.addEventListener('click', () => {
            console.log('[button] Repeat Selection button clicked');
            repeatSelection();
        });
        selectors.clearIntervals.addEventListener('click', async () => {
            if (state.intervals.length) {
                const confirmed = await dialog.confirm(t('workoutEditor.removeAllIntervals', 'Remove all intervals?'));
                if (!confirmed) {
                    return;
                }
            }
            state.intervals = [];
            addInterval();
            renderIntervals();
            updateChart();
            updateStatus();
            updateControls();
        });
        selectors.newWorkout.addEventListener('click', () => {
            state.lastSaved = '';
            state.sourceFit = false;
            selectors.name.value = '';
            state.intervals = [];
            addInterval();
            renderIntervals();
            updateChart();
            updateStatus();
            updateControls();
                announce(t('workoutEditor.newWorkoutReady', 'New workout ready'));
        });
        selectors.pasteClipboard.addEventListener('click', () => pasteXmlFromClipboard());
        selectors.saveWorkout.addEventListener('click', () => saveWorkflow(false));
        selectors.saveStartWorkout.addEventListener('click', () => saveWorkflow(true));
        selectors.loadProgram.addEventListener('click', () => {
            if (window.QZ_OFFLINE) {
                announce(t('workoutEditor.offlineCannotLoad', 'Offline: cannot load workouts'), true);
                return;
            }
            const name = selectors.programSelect.value;
            if (!name) {
                announce(t('workoutEditor.selectWorkoutLoad', 'Select a workout to load'), true);
                return;
            }
            loadProgram(name);
        });
        selectors.deleteProgram.addEventListener('click', () => {
            if (window.QZ_OFFLINE) {
                announce(t('workoutEditor.offlineCannotDelete', 'Offline: cannot delete workouts'), true);
                return;
            }
            const name = selectors.programSelect.value;
            if (!name) {
                announce(t('workoutEditor.selectWorkoutDelete', 'Select a workout to delete'), true);
                return;
            }
            deleteProgram(name);
        });
        selectors.refreshPrograms.addEventListener('click', () => {
            if (window.QZ_OFFLINE) {
                announce(t('workoutEditor.offlineCannotRefresh', 'Offline: cannot refresh list'), true);
                return;
            }
            refreshProgramList();
        });
    }

    function bootstrap() {
        // Always start with one interval
        if (!state.intervals.length) {
            state.intervals.push(createInterval(1));
        }
        // Render immediately to show the initial interval
        renderIntervals();
        updateChart();
        updateStatus();
        updateControls();

        // Then fetch environment and programs in background
        Promise.allSettled([fetchEnvironment(), refreshProgramList()]).then(() => {
            intervalsMiles = state.miles;
            // Re-render after fetching environment (in case device changed)
            renderIntervals();
            updateChart();
            updateStatus();
            updateControls();
        });
    }

    // The page shown again without a reload (the modern look keeps it between openings,
    // main.qml): ask again for what may have changed meanwhile - the connected machine, FTP, the
    // units, the saved workouts. The intervals stay as typed: speed and distance follow a change of
    // the units; the machine chosen in the list stays unless the connected one changed
    window.qzEditorReopened = function () {
        if (window.QZ_OFFLINE) {
            return;
        }
        const device = state.device;
        const envDevice = state.envDevice;
        Promise.allSettled([fetchEnvironment(), refreshProgramList()]).then(() => {
            if (state.envDevice === envDevice && state.device !== device) {
                state.device = device;
                selectors.device.value = device;
            }
            if (intervalsMiles !== null && state.miles !== intervalsMiles) {
                convertIntervalUnits(state.miles ? 1 / 1.60934 : 1.60934);
                intervalsMiles = state.miles;
            }
            renderIntervals();
            updateChart();
            updateStatus();
            updateControls();
        });
    };

    // Speed and distance of every interval in the other units (factor: new units per old one);
    // the "off" values (-1) stay
    function convertIntervalUnits(factor) {
        state.intervals.forEach(interval => {
            // a typed pace is per km or per mile; in the other units it is read from the speed again
            delete interval.__pace;
            delete interval.__paceto;
            FIELD_DEFS.forEach(def => {
                if (def.unitKey !== 'distance' && def.unitKey !== 'speed') {
                    return;
                }
                const value = interval[def.key];
                if (value === undefined || value === null || value === ''
                        || Number(value) === DEFAULT_DISABLED_VALUES[def.key] || isNaN(Number(value))) {
                    return;
                }
                const next = Number(value) * factor;
                interval[def.key] = def.unitKey === 'speed'
                    ? Math.round(next * 10) / 10 : Math.round(next * 100) / 100;
            });
        });
    }

    function fetchEnvironment() {
        if (window.QZ_OFFLINE) {
            return Promise.resolve();
        }
        return sendMessage('workouteditor_env', {}, 'R_workouteditor_env').then(content => {
            if (!content) {
                return;
            }
            state.miles = !!content.miles;
            if (content.ftp !== undefined) {
                state.ftp = Number(content.ftp);
            }
            state.translations = content.translations || {};
            if (window.qzSetTranslations) {
                window.qzSetTranslations(state.translations);
            }
            const envDevice = normalizeDevice(content.device);
            // the connected machine, apart from the one chosen in the list (qzEditorReopened)
            state.envDevice = envDevice;
            if (envDevice) {
                state.device = envDevice;
            }
            selectors.device.value = state.device;
        }).catch(err => {
            console.error(err);
            announce(t('workoutEditor.environmentNotAvailable', 'Environment not available'), true);
        });
    }

    function refreshProgramList() {
        if (window.QZ_OFFLINE) {
            state.programs = [];
            state.programFiles = {}; // Map of name -> file object
            renderProgramOptions();
            updateControls();
            return Promise.resolve();
        }
        return sendMessage('loadtrainingprograms', '', 'R_loadtrainingprograms').then(content => {
            // Backend returns content.files (array of objects with name, url, isFolder, etc.)
            const files = Array.isArray(content && content.files) ? content.files : [];
            // Filter out folders
            const workoutFiles = files.filter(f => !f.isFolder);
            // Store file names for dropdown
            state.programs = workoutFiles.map(f => f.name);
            // Store file objects for URL lookup
            state.programFiles = {};
            workoutFiles.forEach(f => {
                state.programFiles[f.name] = f;
            });
            renderProgramOptions();
            updateControls();
        }).catch(err => {
            console.error(err);
            announce(t('workoutEditor.cannotLoadProgramList', 'Cannot load program list'), true);
        });
    }

    function renderProgramOptions() {
        selectors.programSelect.innerHTML = '';
        const placeholder = document.createElement('option');
        placeholder.value = '';
        placeholder.textContent = state.programs.length ? t('workoutEditor.selectSavedWorkout', 'Select saved workout') : t('workoutEditor.noSavedWorkouts', 'No saved workouts');
        selectors.programSelect.appendChild(placeholder);
        state.programs.sort((a, b) => a.localeCompare(b));
        state.programs.forEach(name => {
            const opt = document.createElement('option');
            opt.value = name;
            opt.textContent = name;
            selectors.programSelect.appendChild(opt);
        });
        if (state.lastSaved && state.programs.includes(state.lastSaved)) {
            selectors.programSelect.value = state.lastSaved;
        }
    }

    function loadProgram(name) {
        setWorking(true);
        // Get file URL from stored program files
        const fileObj = state.programFiles[name];
        if (!fileObj || !fileObj.url) {
            announce(t('workoutEditor.cannotFindWorkoutFile', 'Cannot find workout file'), true);
            setWorking(false);
            return;
        }
        const fileUrl = fileObj.url;

        if (/\.fit$/i.test(name)) {
            sendMessage('gettrainingprogram', { url: fileUrl, editor: true }, 'R_gettrainingprogram_editor')
                .then(content => {
                    const rows = Array.isArray(content && content.list) ? content.list : [];
                    if (!rows.length) {
                        announce(t('workoutEditor.workoutEmptyCannotRead', 'Workout is empty or cannot be read'), true);
                        return;
                    }
                    applyLoadedRows(rows, name, t('workoutEditor.loadedName', 'Loaded {name}').replace('{name}', name), normalizeDevice(content.device));
                })
                .catch(err => {
                    console.error(err);
                    announce(t('workoutEditor.unableLoadWorkout', 'Unable to load workout'), true);
                })
                .finally(() => setWorking(false));
            return;
        }

        // Send message to open the training program file (no response expected)
        sendMessage('trainprogram_open_clicked', { url: fileUrl });

        // Wait a bit for the file to load, then get the program rows
        setTimeout(() => {
            sendMessage('gettrainingprogram', { editor: true }, 'R_gettrainingprogram_editor')
                .then(content => {
                    const rows = Array.isArray(content && content.list) ? content.list : [];
                    if (!rows.length) {
                        announce(t('workoutEditor.workoutEmptyCannotRead', 'Workout is empty or cannot be read'), true);
                        return;
                    }
                    applyLoadedRows(rows, name, t('workoutEditor.loadedName', 'Loaded {name}').replace('{name}', name), normalizeDevice(content.device));
                })
                .catch(err => {
                    console.error(err);
                    announce(t('workoutEditor.unableLoadWorkout', 'Unable to load workout'), true);
                })
                .finally(() => setWorking(false));
        }, 300); // Give backend time to load the file
    }

    function applyLoadedRows(rows, name, message, deviceHint) {
        state.intervals = rows.map((row, idx) => convertRow(row, idx));
        // convertRow took the units the app gave last
        if (intervalsMiles !== null) {
            intervalsMiles = state.miles;
        }
        state.device = deviceHint || detectDevice(state.intervals) || state.device;
        state.intervals.forEach((interval, idx) => leaveFtpUnit(interval, rows[idx].power));
        selectors.device.value = state.device;
        selectors.name.value = name;
        state.lastSaved = name;
        state.sourceFit = /\.fit$/i.test(name);
        // HR-only FIT workouts otherwise look empty because HR fields are advanced.
        if (rows.some(row => row.HRmin > 0 || row.HRmax > 0 || row.zoneHR > 0 ||
                             row.waitForLap || row.lower_cadence >= 0 || row.upper_cadence >= 0)) {
            state.showAdvanced = true;
            selectors.advanced.checked = true;
        }
        renderIntervals();
        updateChart();
        updateStatus();
        updateControls();
        announce(message || t('workoutEditor.loadedName', 'Loaded {name}').replace('{name}', name));
    }

    function pasteXmlFromClipboard() {
        if (window.QZ_OFFLINE) {
            announce(t('workoutEditor.offlineCannotReadClipboard', 'Offline: cannot read clipboard'), true);
            return;
        }

        const fallbackName = selectors.name.value.trim() || state.lastSaved || '';
        setWorking(true);
        sendMessage('pastetrainingprogramclipboard', { name: fallbackName }, 'R_pastetrainingprogramclipboard')
            .then(content => {
                if (!content || !content.ok) {
                    announce((content && content.message) || t('workoutEditor.unablePasteClipboard', 'Unable to paste XML from clipboard'), true);
                    return;
                }

                const rows = Array.isArray(content.list) ? content.list : [];
                if (!rows.length) {
                    announce(t('workoutEditor.clipboardXmlEmpty', 'Clipboard XML is empty or cannot be read'), true);
                    return;
                }

                applyLoadedRows(rows, content.name || fallbackName || 'Clipboard_Workout.xml', t('workoutEditor.workoutPastedClipboard', 'Workout pasted from clipboard'));
                refreshProgramList();
            })
            .catch(err => {
                console.error(err);
                announce(t('workoutEditor.unablePasteClipboard', 'Unable to paste XML from clipboard'), true);
            })
            .finally(() => setWorking(false));
    }

    async function deleteProgram(name) {
        const confirmed = await dialog.confirm(
            t('workoutEditor.deleteWorkoutConfirm', 'Are you sure you want to delete "{name}"? This cannot be undone.').replace('{name}', name),
            t('workoutEditor.deleteWorkoutTitle', 'Delete Workout')
        );
        if (!confirmed) {
            return;
        }
        setWorking(true);
        console.log('[deleteProgram] Deleting workout:', name);

        // Get file URL from stored program files
        const fileObj = state.programFiles[name];
        if (!fileObj || !fileObj.url) {
            announce(t('workoutEditor.cannotFindWorkoutFile', 'Cannot find workout file'), true);
            setWorking(false);
            return;
        }

        // Send delete message to backend
        sendMessage('deletetrainingprogram', { url: fileObj.url }, 'R_deletetrainingprogram')
            .then(content => {
                console.log('[deleteProgram] Delete response:', content);
                if (content && content.success) {
                    announce(t('workoutEditor.deletedName', 'Deleted {name}').replace('{name}', name));
                    // Clear the name field if it matches the deleted workout
                    if (state.lastSaved === name) {
                        state.lastSaved = '';
                        selectors.name.value = '';
                        updateChart();
                    }
                    // Refresh the program list
                    return refreshProgramList();
                } else {
                    announce(t('workoutEditor.failedDeleteWorkout', 'Failed to delete workout'), true);
                }
            })
            .catch(err => {
                console.error('[deleteProgram] Error:', err);
                announce(t('workoutEditor.unableDeleteWorkout', 'Unable to delete workout'), true);
            })
            .finally(() => setWorking(false));
    }

    function extractRowLabel(row) {
        if (row.name && row.name !== 'null') {
            return row.name;
        }
        const textEvents = Array.isArray(row.textEvents) ? row.textEvents : [];
        for (const event of textEvents) {
            if (!event || typeof event.message !== 'string') {
                continue;
            }
            const message = event.message.trim();
            if (message) {
                return message;
            }
        }
        return '';
    }

    function convertRow(row, idx) {
        const out = {};
        out.name = extractRowLabel(row) || `Interval ${idx + 1}`;
        if (!out.name || out.name === 'null') {
            out.name = `Interval ${idx + 1}`;
        }
        if (row.duration && typeof row.duration === 'string') {
            out.duration = row.duration;
        } else if (typeof row.duration_s === 'number') {
            out.duration = formatDuration(row.duration_s);
        } else {
            out.duration = '00:05:00';
        }
        FIELD_DEFS.forEach(def => {
            if (def.key === 'name' || def.key === 'duration') {
                return;
            }
            if (row[def.key] !== undefined && row[def.key] !== null) {
                let value;
                if (def.type === 'bool') {
                    value = row[def.key] === true || row[def.key] === 1;
                    out[def.key] = value;
                    out['__enabled_' + def.key] = true;
                } else if (def.type === 'number') {
                    value = Number(row[def.key]);

                    // Check if value is the default disabled value BEFORE conversion
                    const isDefaultValue = DEFAULT_DISABLED_VALUES[def.key] !== undefined &&
                                          value === DEFAULT_DISABLED_VALUES[def.key];

                    // Convert distance/speed from km to miles if needed (XML always stores in km)
                    // Only convert if NOT a disabled value
                    if ((def.unitKey === 'distance' || def.unitKey === 'speed') && state.miles && !isDefaultValue) {
                        value = value / 1.60934;
                    }

                    // Truncate speed values to 1 decimal place to avoid floating-point precision issues
                    if (def.unitKey === 'speed' && !isDefaultValue) {
                        value = Math.round(value * 10) / 10;
                    }

                    if (!isDefaultValue) {
                        out[def.key] = value;
                        // Mark field as enabled if it has a non-default value
                        out['__enabled_' + def.key] = true;
                        // Handle linked fields (like forcespeed)
                        if (def.key === 'speed') {
                            // Enable forcespeed when speed is enabled
                            out['__enabled_forcespeed'] = true;
                            // Set forcespeed value from row, or default to false
                            if (row.forcespeed !== undefined && row.forcespeed !== null) {
                                out['forcespeed'] = row.forcespeed === true || row.forcespeed === 1;
                            } else {
                                out['forcespeed'] = false;
                            }
                        }
                    } else {
                        // Value is default, mark as disabled
                        out['__enabled_' + def.key] = false;
                        // Disable linked fields too
                        if (def.key === 'speed') {
                            out['__enabled_forcespeed'] = false;
                        }
                    }
                } else {
                    out[def.key] = row[def.key];
                    out['__enabled_' + def.key] = true;
                }
            } else {
                // Field not present in saved workout, mark it disabled unless it is a non-toggle selector.
                if (def.key === 'pidHRMode') {
                    out[def.key] = def.defaultValue;
                    out['__enabled_' + def.key] = true;
                } else {
                    out['__enabled_' + def.key] = false;
                }
            }
        });
        Object.keys(RAMPS).forEach(key => {
            out['__ramp_' + key] = row[RAMPS[key].to] !== undefined;
        });
        // The start of a power ramp comes apart from the power, in the unit of the ramp
        if (row.powerzonefrom !== undefined) {
            out.power = Math.round(Number(row.powerzonefrom) * 100);
            out.powerto = Math.round(Number(row.powerzoneto) * 100);
            out.__ramp_power = true;
            out.__enabled_power = true;
        } else if (row.powerfrom !== undefined) {
            out.power = Number(row.powerfrom);
            out.__enabled_power = true;
        }
        out.__enabled_duration = out.__enabled_distance === true || out.waitForLap === true ? false : true;
        out.__selected = false;
        return out;
    }

    function detectDevice(rows) {
        // Helper to check if a field has a valid (non-default) value
        const hasValidValue = (row, key) => {
            if (row[key] === undefined || row[key] === null) return false;
            if (DEFAULT_DISABLED_VALUES[key] !== undefined) {
                return row[key] !== DEFAULT_DISABLED_VALUES[key];
            }
            return true;
        };

        // Check for elliptical before treadmill because elliptical rows also use inclination.
        for (const row of rows) {
            if ((hasValidValue(row, 'resistance') || hasValidValue(row, 'maxResistance')) &&
                hasValidValue(row, 'inclination')) {
                return 'elliptical';
            }
        }

        // Check for treadmill: has speed or inclination
        for (const row of rows) {
            if (hasValidValue(row, 'speed') || hasValidValue(row, 'inclination')) {
                return 'treadmill';
            }
        }

        // Check for bike: has resistance without treadmill-style incline
        for (const row of rows) {
            if (hasValidValue(row, 'resistance') || hasValidValue(row, 'maxResistance')) {
                return 'bike';
            }
        }

        // Check for rower/bike: has power
        for (const row of rows) {
            if (hasValidValue(row, 'power')) {
                if (hasValidValue(row, 'cadence') && !rows.some(r => hasValidValue(r, 'resistance'))) {
                    return 'rower';
                }
                return 'bike';
            }
        }

        return null;
    }

    function setDevice(key) {
        if (!normalizeDevice(key)) {
            return;
        }
        state.device = key;
        selectors.device.value = key;
        renderIntervals();
        updateChart();
    }

    function addInterval(afterIndex) {
        const interval = createInterval(state.intervals.length + 1);
        if (typeof afterIndex === 'number' && afterIndex >= 0) {
            state.intervals.splice(afterIndex + 1, 0, interval);
        } else {
            state.intervals.push(interval);
        }
        renderIntervals();
        updateChart();
        updateStatus();
    }

    function createInterval(count) {
        const base = {
            name: `Interval ${count}`,
            duration: '00:05:00'
        };

        // Initialize all fields as disabled by default
        FIELD_DEFS.forEach(def => {
            if (def.key !== 'name' && def.key !== 'duration') {
                base['__enabled_' + def.key] = false;
            }
        });

        switch (state.device) {
        case 'bike':
            base.resistance = 20;
            base.__enabled_resistance = true;
            base.cadence = 80;
            base.__enabled_cadence = true;
            base.power = 180;
            base.__enabled_power = false; // disabled by default, user chooses resistance OR power
            break;
        case 'elliptical':
            base.resistance = 12;
            base.__enabled_resistance = true;
            base.inclination = 5;
            base.__enabled_inclination = true;
            base.cadence = 60;
            base.__enabled_cadence = true;
            break;
        case 'rower':
            base.resistance = 1;
            base.__enabled_resistance = false;
            base.power = 180;
            base.__enabled_power = true;
            base.cadence = 28;
            base.__enabled_cadence = true;
            break;
        case 'treadmill':
            base.speed = state.miles ? 6.0 : 9.5;
            base.__enabled_speed = true;
            base.inclination = 1.0;
            base.__enabled_inclination = true;
            base.pidHRMode = 'default';
            base.__enabled_pidHRMode = true;
            base.__enabled_duration = true;
            base.__enabled_distance = false;
            break;
        case 'jumprope':
        case 'stairclimber':
        default:
            base.__enabled_duration = true;
            base.__enabled_distance = false;
            break;
        }
        base.__selected = false;
        return base;
    }

    function renderIntervals() {
        selectors.intervalList.innerHTML = '';
        if (!state.intervals.length) {
            return;
        }
        state.intervals.forEach((row, index) => {
            leaveFtpUnit(row);
            const card = document.createElement('div');
            card.className = 'interval-card';
            card.setAttribute('role', 'listitem');
            card.setAttribute('aria-labelledby', `interval-title-${index}`);
            if (row.__selected) {
                card.classList.add('selected');
            }

            if (row.__selected === undefined) {
                row.__selected = false;
            }

            const header = document.createElement('div');
            header.className = 'card-header';

            const headerLeft = document.createElement('div');
            headerLeft.className = 'card-header-left';

            const selectBox = document.createElement('input');
            selectBox.type = 'checkbox';
            selectBox.checked = !!row.__selected;
            selectBox.title = t('workoutEditor.selectInterval', 'Select interval');
            selectBox.setAttribute('aria-label', tAria('workoutEditor.selectIntervalLabel', 'Select interval {number}', { number: index + 1 }));
            selectBox.addEventListener('change', event => {
                row.__selected = event.target.checked;
                card.classList.toggle('selected', row.__selected);
                console.log('[checkbox] Interval', index, 'selected:', row.__selected);
                updateControls();
            });
            headerLeft.appendChild(selectBox);

            const title = document.createElement('div');
            title.className = 'card-header-name';
            title.id = `interval-title-${index}`;
            title.textContent = row.name ? `${row.name}` : t('workoutEditor.intervalNumber', 'Interval {number}').replace('{number}', index + 1);
            headerLeft.appendChild(title);

            header.appendChild(headerLeft);

            const actions = document.createElement('div');
            actions.className = 'card-actions';
            const intervalNumber = { number: index + 1 };
            actions.appendChild(actionButton('↑', () => moveInterval(index, -1), index === 0, 'keyboard_arrow_up', tAria('workoutEditor.moveIntervalUpLabel', 'Move interval {number} up', intervalNumber)));
            actions.appendChild(actionButton('↓', () => moveInterval(index, 1), index === state.intervals.length - 1, 'keyboard_arrow_down', tAria('workoutEditor.moveIntervalDownLabel', 'Move interval {number} down', intervalNumber)));
            actions.appendChild(actionButton(t('common.copy', 'Copy'), () => duplicateInterval(index), false, 'content_copy', tAria('workoutEditor.copyIntervalLabel', 'Copy interval {number}', intervalNumber)));
            actions.appendChild(actionButton(t('common.del', 'Del'), () => removeInterval(index), state.intervals.length === 1, 'delete', tAria('workoutEditor.deleteIntervalLabel', 'Delete interval {number}', intervalNumber)));
            header.appendChild(actions);
            card.appendChild(header);

            const grid = document.createElement('div');
            grid.className = 'field-grid';
            let rampPair = null;

            FIELD_DEFS.forEach(field => {
                if (!shouldRenderField(field)) {
                    return;
                }
                // Skip linked fields entirely from UI rendering
                if (field.linkedTo || (field.rampOf && !rampOn(row, field.rampOf))) {
                    return;
                }
                const value = row[field.key];
                // For pace field, use speed's enabled state; fields without a toggle are always enabled
                const isEnabled = field.noToggle || field.rampOf ? true : (field.syncWith ? (row['__enabled_' + field.syncWith] !== false) : (row['__enabled_' + field.key] !== false));
                const fieldWrap = document.createElement('div');
                fieldWrap.className = 'field';
                if (!isEnabled) {
                    fieldWrap.classList.add('disabled');
                }

                // Create label with enable/disable checkbox (except for name, linked fields, and synced fields like pace)
                // Duration can be disabled for treadmill (mutually exclusive with distance)
                const labelWrap = document.createElement('label');
                labelWrap.className = 'field-label';

                const allowToggle = field.key !== 'name' && !field.linkedTo && !field.syncWith && !field.noToggle && !field.rampOf;
                if (allowToggle) {
                    const enableCheckbox = document.createElement('input');
                    enableCheckbox.type = 'checkbox';
                    enableCheckbox.checked = isEnabled;
                    enableCheckbox.dataset.index = index;
                    enableCheckbox.dataset.key = field.key;
                    enableCheckbox.setAttribute('aria-label', tAria('workoutEditor.enableFieldLabel', 'Enable {field} for interval {number}', { field: resolveFieldLabel(field, row), number: index + 1 }));
                    enableCheckbox.addEventListener('change', (e) => {
                        const checked = e.target.checked;
                        row['__enabled_' + field.key] = checked;
                        if (checked) {
                            fieldWrap.classList.remove('disabled');
                            // Set default value if field is empty
                            if (row[field.key] === undefined || row[field.key] === null || row[field.key] === '') {
                                const defaultVal = typeof field.defaultValue === 'function' ? field.defaultValue() : field.defaultValue;
                                if (defaultVal !== undefined) {
                                    row[field.key] = defaultVal;
                                }
                            }
                            // Handle linked fields (like forcespeed)
                            if (field.key === 'speed') {
                                row['__enabled_forcespeed'] = true;
                                row['forcespeed'] = false; // default to false
                            }
                            // Duration and distance are mutually exclusive.
                            if (field.key === 'distance') {
                                row['__enabled_duration'] = false;
                                row.waitForLap = false;
                            } else if (field.key === 'duration') {
                                row['__enabled_distance'] = false;
                                row.waitForLap = false;
                            }
                        } else {
                            fieldWrap.classList.add('disabled');
                            // Disable linked fields
                            if (field.key === 'speed') {
                                row['__enabled_forcespeed'] = false;
                            }
                        }
                        // Re-render to update the UI
                        renderIntervals();
                        updateChart();
                        updateStatus();
                    });
                    labelWrap.appendChild(enableCheckbox);
                }

                const labelText = document.createElement('span');
                labelText.id = `interval-${index}-${field.key}-label`;
                labelText.textContent = resolveFieldLabel(field, row);
                labelWrap.appendChild(labelText);
                if (hasRamp(field.key)) {
                    const head = document.createElement('div');
                    head.className = 'field-head';
                    head.appendChild(labelWrap);
                    head.appendChild(rampButton(index, field));
                    fieldWrap.appendChild(head);
                } else {
                    fieldWrap.appendChild(labelWrap);
                }

                if (field.type === 'bool') {
                    const checkbox = document.createElement('input');
                    checkbox.type = 'checkbox';
                    checkbox.checked = !!value;
                    checkbox.dataset.index = index;
                    checkbox.dataset.key = field.key;
                    checkbox.dataset.type = field.type;
                    checkbox.setAttribute('aria-labelledby', `interval-${index}-${field.key}-label`);
                    checkbox.setAttribute('aria-label', tAria('workoutEditor.fieldLabel', '{field} for interval {number}', { field: resolveFieldLabel(field, row), number: index + 1 }));
                    checkbox.addEventListener('change', handleFieldChange);
                    fieldWrap.appendChild(checkbox);
                } else if (field.type === 'select') {
                    const sel = document.createElement('select');
                    sel.className = 'field-input field-select';
                    (field.options || []).forEach(opt => {
                        const option = document.createElement('option');
                        const optValue = typeof opt === 'object' ? opt.value : opt;
                        const optLabel = typeof opt === 'object' ? opt.label : opt;
                        option.value = optValue;
                        option.textContent = (typeof opt === 'object' && opt.labelKey) ? t(opt.labelKey, optLabel) : unitLabel(optLabel);
                        const currentVal = String(row[field.key] !== undefined ? row[field.key] : (field.defaultValue !== undefined ? field.defaultValue : ''));
                        if (currentVal === String(optValue)) {
                            option.selected = true;
                        }
                        sel.appendChild(option);
                    });
                    sel.addEventListener('change', () => {
                        if (field.key === 'powerrampunit') {
                            setPowerUnit(row, sel.value);
                        } else {
                            row[field.key] = sel.value;
                        }
                        row['__enabled_' + field.key] = true;
                        renderIntervals();
                        updateChart();
                    });
                    fieldWrap.appendChild(sel);
                    // the box of a list takes the taps for it (workout-editor.css)
                    fieldWrap.classList.add('field-has-select');
                } else {
                    const inputWrapper = document.createElement('div');
                    inputWrapper.className = 'field-with-buttons';

                    const input = document.createElement('input');
                    input.id = `interval-${index}-${field.key}`;
                    input.dataset.index = index;
                    input.dataset.key = field.key;
                    input.dataset.type = field.type;
                    input.setAttribute('aria-labelledby', `interval-${index}-${field.key}-label`);
                    input.setAttribute('aria-label', tAria('workoutEditor.fieldLabel', '{field} for interval {number}', { field: resolveFieldLabel(field, row), number: index + 1 }));
                    if (field.type === 'duration') {
                        input.type = 'text';
                        input.value = value !== undefined && value !== null ? value : '00:05:00';
                        input.placeholder = 'hh:mm:ss';
                    } else if (field.type === 'pace') {
                        input.type = 'text';
                        // Calculate pace from speed; keep text that failed the check so the user can fix it
                        const speedValue = field.syncWith ? row[field.syncWith] : null;
                        if (row['__bad_' + field.key] !== undefined) {
                            input.value = row['__bad_' + field.key];
                        } else {
                            input.value = speedValue ? shownPace(row, field.key, speedValue) : '';
                        }
                        input.placeholder = 'mm:ss';
                    } else if (field.type === 'text') {
                        input.type = 'text';
                        input.value = value || '';
                    } else {
                        input.type = 'number';
                        if (field.step !== undefined) input.step = field.step;
                        if (field.min !== undefined) input.min = field.min;
                        if (field.max !== undefined) input.max = field.max;
                        input.value = value !== undefined ? value : '';
                    }
                    if (field.rampOf) {
                        // its caption is only "to"
                        input.setAttribute('aria-label', `${fieldName(field)}, ${resolveFieldLabel(field, row)}`);
                    }
                    // Use 'change' event for duration, pace, and number fields to prevent keyboard from closing during typing
                    input.addEventListener(field.type === 'duration' || field.type === 'pace' || field.type === 'number' ? 'change' : 'input', handleFieldChange);
                    if (field.type === 'duration' || field.type === 'pace' || field.type === 'number') {
                        // Show the reason while typing; the value itself is taken on 'change'
                        input.addEventListener('input', handleFieldInput);
                    }
                    if (field.type === 'number') {
                        // Text a number field cannot parse (e.g. "14,5") leaves value empty and may not fire 'change'
                        input.addEventListener('blur', handleNumberBlur);
                    }

                    // Add +/- buttons for duration, number, and pace fields
                    if (field.type === 'duration' || field.type === 'number' || field.type === 'pace') {
                        const decreaseBtn = document.createElement('button');
                        // Modern look: a real minus sign, as wide as the plus
                        decreaseBtn.textContent = isModernLook() ? '\u2212' : '-';
                        decreaseBtn.type = 'button';
                        decreaseBtn.title = t('common.decrease', 'Decrease');
                        decreaseBtn.setAttribute('aria-label', tAria('workoutEditor.decreaseFieldLabel', 'Decrease {field} for interval {number}', { field: resolveFieldLabel(field, row), number: index + 1 }));
                        decreaseBtn.addEventListener('click', () => handleIncrement(input, field, -1));

                        const increaseBtn = document.createElement('button');
                        increaseBtn.textContent = '+';
                        increaseBtn.type = 'button';
                        increaseBtn.title = t('common.increase', 'Increase');
                        increaseBtn.setAttribute('aria-label', tAria('workoutEditor.increaseFieldLabel', 'Increase {field} for interval {number}', { field: resolveFieldLabel(field, row), number: index + 1 }));
                        increaseBtn.addEventListener('click', () => handleIncrement(input, field, 1));

                        inputWrapper.appendChild(decreaseBtn);
                        inputWrapper.appendChild(input);
                        inputWrapper.appendChild(increaseBtn);
                        fieldWrap.appendChild(inputWrapper);
                    } else {
                        fieldWrap.appendChild(input);
                    }

                    const errorText = document.createElement('div');
                    errorText.className = 'field-error';
                    errorText.id = `field-error-${index}-${field.key}`;
                    errorText.setAttribute('aria-live', 'polite');
                    fieldWrap.appendChild(errorText);
                    input.setAttribute('aria-describedby', errorText.id);
                    showFieldError(input, isEnabled ? fieldError(field, row) : '');
                }

                // Both ends of a ramp in one cell, the end under the start
                const rampKey = field.rampOf || (RAMPS[field.syncWith] ? field.syncWith : field.key);
                if (rampOn(row, rampKey)) {
                    if (!field.rampOf) {
                        rampPair = document.createElement('div');
                        rampPair.className = 'ramp-pair';
                        grid.appendChild(rampPair);
                    }
                    rampPair.appendChild(fieldWrap);
                } else {
                    grid.appendChild(fieldWrap);
                }
            });

            card.appendChild(grid);
            selectors.intervalList.appendChild(card);
        });
        updateControls();
    }

    function shouldRenderField(field) {
        // Linked fields are shown conditionally in the render loop
        if (field.group === 'advanced' && !state.showAdvanced) {
            return false;
        }
        if (field.key === 'waitForLap' && !state.sourceFit && !state.intervals.some(row => row.waitForLap === true)) {
            return false;
        }
        if (field.devices === 'all') {
            return true;
        }
        return Array.isArray(field.devices) && field.devices.indexOf(state.device) >= 0;
    }

    // Slope: the target changes gradually over the interval
    function rampButton(index, field) {
        const row = state.intervals[index];
        const on = rampOn(row, field.key);
        const text = `${fieldName(field)}: ${t('workoutEditor.rampToggle', 'change gradually')}` +
            (timed(row) ? '' : `. ${rampNeedsDuration()}`);
        const btn = document.createElement('button');
        btn.type = 'button';
        btn.className = timed(row) ? 'ramp-toggle' : 'ramp-toggle off';
        btn.dataset.index = index;
        btn.dataset.ramp = field.key;
        btn.title = text;
        btn.setAttribute('aria-label', text);
        btn.setAttribute('aria-pressed', String(on));
        btn.innerHTML = '<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M3 18h4L17 7h4"/></svg>';
        btn.addEventListener('click', () => toggleRamp(index, field.key));
        return btn;
    }

    function fieldName(field) {
        return field.labelKey ? t(field.labelKey, field.label) : field.label;
    }

    function resolveFieldLabel(field, interval) {
        if (typeof field.label === 'function') {
            return field.label();
        }
        let label = fieldName(field);
        const rampKey = RAMPS[field.syncWith] ? field.syncWith : field.key;
        if (interval && !field.rampOf && rampOn(interval, rampKey)) {
            // the unit is in the caption of the other end
            return t('workoutEditor.rampFrom', '{name}, from').replace('{name}', label);
        }
        if (field.rampOf && field.type !== 'select') {
            label = t('workoutEditor.rampTo', 'to');
        }
        if (field.unitKey === 'distance') {
            return `${label} (${unitLabel(state.miles ? 'mi' : 'km')})`;
        }
        if (field.unitKey === 'speed') {
            return `${label} (${unitLabel(state.miles ? 'mph' : 'km/h')})`;
        }
        if (field.unitKey === 'pace') {
            return `${label} (${unitLabel(state.miles ? 'min/mi' : 'min/km')})`;
        }
        if (field.key === 'powerto' && interval) {
            const unit = interval.powerrampunit || 'W';
            return `${label} (${unitLabel(unit)})`;
        }
        if (field.unitSuffix) {
            return `${label} (${unitLabel(field.unitSuffix)})`;
        }
        return label;
    }

    // Material Symbols Rounded (the same set as the app's UiIcons.js) for the modern look
    const MODERN_ICONS = {
        keyboard_arrow_up: 'M480-528 324-372q-11 11-28 11t-28-11q-11-11-11-28t11-28l184-184q12-12 28-12t28 12l184 184q11 11 11 28t-11 28q-11 11-28 11t-28-11L480-528Z',
        keyboard_arrow_down: 'M480-361q-8 0-15-2.5t-13-8.5L268-556q-11-11-11-28t11-28q11-11 28-11t28 11l156 156 156-156q11-11 28-11t28 11q11 11 11 28t-11 28L508-372q-6 6-13 8.5t-15 2.5Z',
        content_copy: 'M360-240q-33 0-56.5-23.5T280-320v-480q0-33 23.5-56.5T360-880h360q33 0 56.5 23.5T800-800v480q0 33-23.5 56.5T720-240H360Zm0-80h360v-480H360v480ZM200-80q-33 0-56.5-23.5T120-160v-520q0-17 11.5-28.5T160-720q17 0 28.5 11.5T200-680v520h400q17 0 28.5 11.5T640-120q0 17-11.5 28.5T600-80H200Zm160-240v-480 480Z',
        delete: 'M280-120q-33 0-56.5-23.5T200-200v-520q-17 0-28.5-11.5T160-760q0-17 11.5-28.5T200-800h160q0-17 11.5-28.5T400-840h160q17 0 28.5 11.5T600-800h160q17 0 28.5 11.5T800-760q0 17-11.5 28.5T760-720v520q0 33-23.5 56.5T680-120H280Zm400-600H280v520h400v-520ZM400-280q17 0 28.5-11.5T440-320v-280q0-17-11.5-28.5T400-640q-17 0-28.5 11.5T360-600v280q0 17 11.5 28.5T400-280Zm160 0q17 0 28.5-11.5T600-320v-280q0-17-11.5-28.5T560-640q-17 0-28.5 11.5T520-600v280q0 17 11.5 28.5T560-280ZM280-720v520-520Z'
    };

    function isModernLook() {
        return document.documentElement.classList.contains('modern');
    }

    // Modern look: an icon button with the text as its tooltip; classic look: the text button,
    // as before. The screen reader name is ariaLabel (it says which interval), or the text
    function actionButton(text, handler, disabled, iconName, ariaLabel) {
        const btn = document.createElement('button');
        btn.className = 'small';
        btn.type = 'button';
        if (ariaLabel) {
            btn.setAttribute('aria-label', ariaLabel);
        }
        if (iconName && MODERN_ICONS[iconName] && isModernLook()) {
            btn.classList.add('icon-button');
            btn.title = text;
            btn.setAttribute('aria-label', ariaLabel || text);
            btn.innerHTML = '<svg viewBox="0 -960 960 960" width="20" height="20" fill="currentColor" aria-hidden="true"><path d="'
                + MODERN_ICONS[iconName] + '"/></svg>';
            if (iconName === 'delete') {
                btn.classList.add('icon-danger');
            }
            if (iconName.indexOf('keyboard_arrow_') === 0) {
                btn.classList.add('icon-move');
            }
        } else {
            btn.textContent = text;
        }
        if (disabled) {
            btn.disabled = true;
        }
        btn.addEventListener('click', handler);
        return btn;
    }

    function handleFieldChange(event) {
        const target = event.target;
        const index = Number(target.dataset.index);
        const key = target.dataset.key;
        const type = target.dataset.type;
        if (Number.isNaN(index) || !state.intervals[index]) {
            return;
        }
        if (type === 'bool') {
            state.intervals[index][key] = target.checked;
            if (key === 'waitForLap') {
                const interval = state.intervals[index];
                interval.__enabled_duration = !target.checked;
                interval.__enabled_distance = false;
                if (!target.checked && !parseDuration(interval.duration)) interval.duration = '00:05:00';
                renderIntervals();
            }
        } else if (type === 'duration') {
            const seconds = parseDuration(target.value);
            if (seconds) {
                const normalized = formatDuration(seconds);
                state.intervals[index][key] = normalized;
                target.value = normalized;
            } else {
                // Keep what the user typed: it is shown with the reason and blocks saving
                state.intervals[index][key] = target.value.trim();
            }
            showFieldError(target, fieldError(findField(key), state.intervals[index]));
        } else if (type === 'pace') {
            const raw = target.value;
            // Format pace input as mm:ss
            const formatted = formatPaceInput(raw);
            if (!isValidPace(raw, formatted)) {
                // Keep the typed text and the current speed until the pace is fixed
                state.intervals[index]['__bad_' + key] = raw;
                showFieldError(target, fieldError(findField(key), state.intervals[index]));
                return;
            }
            delete state.intervals[index]['__bad_' + key];
            target.value = formatted;
            // Convert pace to speed and update speed field
            const speed = paceToSpeed(formatted);
            state.intervals[index]['__' + key] = formatted;
            if (speed > 0) {
                // Find the syncWith field (should be 'speed')
                const field = findField(key);
                if (field && field.syncWith) {
                    state.intervals[index][field.syncWith] = speed;
                }
            }
            // Re-render to update speed field (pace uses 'change' event so keyboard is already closed)
            renderIntervals();
            updateChart();
            updateStatus();
            return;
        } else if (type === 'number') {
            const raw = target.value;
            state.intervals[index][key] = raw === '' ? undefined : Number(raw);
            // The browser reports unparsable text (e.g. "14,5") as an empty value
            if (target.validity && target.validity.badInput) {
                state.intervals[index]['__bad_' + key] = true;
            } else {
                delete state.intervals[index]['__bad_' + key];
            }
            // If this is a speed field, re-render to update pace (uses 'change' event so keyboard is already closed)
            const paceField = FIELD_DEFS.find(f => f.syncWith === key);
            if (paceField) {
                delete state.intervals[index]['__bad_' + paceField.key];
                renderIntervals();
            } else {
                showFieldError(target, fieldError(findField(key), state.intervals[index]));
            }
        } else {
            const raw = target.value;
            state.intervals[index][key] = raw;
        }
        if (key === 'name') {
            const label = target.closest('.interval-card').querySelector('.card-header-name');
            if (label) {
                label.textContent = state.intervals[index][key] || t('workoutEditor.intervalNumber', 'Interval {number}').replace('{number}', index + 1);
            }
        }
        updateChart();
        updateStatus();
    }

    function handleIncrement(input, field, direction) {
        const index = Number(input.dataset.index);
        const key = input.dataset.key;
        const type = input.dataset.type;

        if (Number.isNaN(index) || !state.intervals[index]) {
            return;
        }

        if (type === 'duration') {
            // Increment/decrement duration by 5 seconds
            const currentSeconds = parseDuration(input.value || '00:05:00');
            const newSeconds = Math.max(0, currentSeconds + (direction * 5));
            const normalized = formatDuration(newSeconds);
            state.intervals[index][key] = normalized;
            input.value = normalized;
            showFieldError(input, fieldError(field, state.intervals[index]));
        } else if (type === 'pace') {
            // Increment/decrement pace by 5 seconds
            // Note: increasing pace value means slower (more time per distance unit)
            const currentPace = input.value || '6:00';
            const parts = currentPace.split(':').map(p => parseInt(p, 10) || 0);
            const currentSeconds = (parts[0] || 0) * 60 + (parts[1] || 0);
            const newSeconds = Math.max(60, currentSeconds + (direction * 5)); // minimum 1:00
            const minutes = Math.floor(newSeconds / 60);
            const seconds = newSeconds % 60;
            const newPace = minutes + ':' + seconds.toString().padStart(2, '0');
            input.value = newPace;
            delete state.intervals[index]['__bad_' + key];
            state.intervals[index]['__' + key] = newPace;

            // Convert to speed and update
            const speed = paceToSpeed(newPace);
            if (speed > 0 && field.syncWith) {
                state.intervals[index][field.syncWith] = speed;
            }
            // Re-render to update speed field
            renderIntervals();
        } else if (type === 'number') {
            // Increment/decrement number by step or 1
            const step = field.step !== undefined ? field.step : 1;
            const currentValue = input.value !== '' ? Number(input.value) : 0;
            let newValue = currentValue + (direction * step);

            // Apply min/max constraints
            if (field.min !== undefined) {
                newValue = Math.max(field.min, newValue);
            }
            if (field.max !== undefined) {
                newValue = Math.min(field.max, newValue);
            }

            // Round to proper decimal places based on step
            if (step < 1) {
                const decimals = step.toString().split('.')[1]?.length || 1;
                newValue = Number(newValue.toFixed(decimals));
            }

            state.intervals[index][key] = newValue;
            input.value = newValue;
            delete state.intervals[index]['__bad_' + key];

            // If this is speed, re-render to update pace
            const paceField = FIELD_DEFS.find(f => f.syncWith === key);
            if (paceField) {
                delete state.intervals[index]['__bad_' + paceField.key];
                renderIntervals();
            } else {
                showFieldError(input, fieldError(field, state.intervals[index]));
            }
        }

        updateChart();
        updateStatus();
    }

    function handleFieldInput(event) {
        const target = event.target;
        const row = state.intervals[Number(target.dataset.index)];
        const field = FIELD_DEFS.find(f => f.key === target.dataset.key);
        if (!row || !field) {
            return;
        }
        // Check the text as typed against a copy, without touching the interval or re-rendering
        const typed = Object.assign({}, row);
        if (field.type === 'number') {
            typed[field.key] = target.value === '' ? undefined : Number(target.value);
            typed['__bad_' + field.key] = !!(target.validity && target.validity.badInput);
        } else if (field.type === 'duration') {
            typed[field.key] = target.value.trim();
        } else if (field.type === 'pace') {
            typed['__bad_' + field.key] = isValidPace(target.value, formatPaceInput(target.value)) ? undefined : target.value;
        }
        showFieldError(target, fieldError(field, typed));
    }

    function handleNumberBlur(event) {
        const target = event.target;
        const index = Number(target.dataset.index);
        const key = target.dataset.key;
        const row = state.intervals[index];
        if (!row || !target.validity) {
            return;
        }
        const bad = target.validity.badInput;
        if (bad === !!row['__bad_' + key]) {
            return;
        }
        // Text the browser could not parse, or such text cleared (value stays "" so 'change' does not fire)
        row[key] = undefined;
        if (bad) {
            row['__bad_' + key] = true;
        } else {
            delete row['__bad_' + key];
        }
        showFieldError(target, fieldError(findField(key), row));
        updateChart();
    }

    // Input checks: the message shown under a field, or '' when the value is fine.
    // Out-of-range values are kept as typed (and values loaded from a file are shown as they are), never reset.
    function fieldError(field, row) {
        if (!field) {
            return '';
        }
        if (field.type === 'number') {
            if (row['__bad_' + field.key]) {
                return t('workoutEditor.enterNumber', 'Enter a number');
            }
            const value = row[field.key];
            if (value === undefined || value === null || value === '') {
                // a ramp needs both its ends
                return field.rampOf || rampOn(row, field.key) ? t('workoutEditor.enterNumber', 'Enter a number') : '';
            }
            const hasMin = field.min !== undefined;
            const hasMax = field.max !== undefined;
            if ((hasMin && value < field.min) || (hasMax && value > field.max)) {
                if (hasMin && hasMax) {
                    return t('workoutEditor.allowedRange', 'Allowed range: {min} to {max}').replace('{min}', field.min).replace('{max}', field.max);
                }
                return hasMin
                    ? t('workoutEditor.minimum', 'Minimum: {min}').replace('{min}', field.min)
                    : t('workoutEditor.maximum', 'Maximum: {max}').replace('{max}', field.max);
            }
            return '';
        }
        if (field.type === 'duration') {
            const text = row[field.key];
            if (!isDurationText(text)) {
                return t('workoutEditor.durationFormat', 'Enter the duration as hh:mm:ss');
            }
            if (!parseDuration(text)) {
                return t('workoutEditor.durationZero', 'The duration must be longer than 0');
            }
            return '';
        }
        if (field.type === 'pace' && row['__bad_' + field.key] !== undefined) {
            return t('workoutEditor.paceFormat', 'Enter the pace as mm:ss, at least 1:00');
        }
        return '';
    }

    function showFieldError(input, message) {
        // Look up within the field: during rendering the card is not in the document yet
        const fieldWrap = input.closest('.field');
        const errorText = fieldWrap && fieldWrap.querySelector('.field-error');
        if (errorText) {
            errorText.textContent = message;
        }
        input.classList.toggle('invalid', !!message);
        if (message) {
            input.setAttribute('aria-invalid', 'true');
        } else {
            input.removeAttribute('aria-invalid');
        }
    }

    // Fields of an interval that go into the saved file, with their check message.
    function intervalErrors(row) {
        const errors = [];
        const durationEnabled = row.__enabled_duration !== false;
        FIELD_DEFS.forEach(field => {
            if (field.linkedTo || !isFieldValidForDevice(field, state.device)) {
                return;
            }
            if (field.rampOf && !rampOn(row, field.rampOf)) {
                return;
            }
            const enabled = field.noToggle || field.rampOf ? true
                : (field.syncWith ? row['__enabled_' + field.syncWith] !== false : row['__enabled_' + field.key] !== false);
            if (!enabled) {
                return;
            }
            if ((field.key === 'duration' && !durationEnabled) || (field.key === 'distance' && durationEnabled)) {
                return;
            }
            const message = fieldError(field, row);
            if (message) {
                errors.push({ field, message });
            }
        });
        return errors;
    }

    function moveInterval(index, delta) {
        const target = index + delta;
        if (target < 0 || target >= state.intervals.length) {
            return;
        }
        const swap = state.intervals[target];
        state.intervals[target] = state.intervals[index];
        state.intervals[index] = swap;
        renderIntervals();
        updateChart();
        updateStatus();
    }

    function duplicateInterval(index) {
        const original = state.intervals[index];
        const copy = cloneInterval(original);
        copy.name = `${original.name || t('workoutEditor.intervalNumber', 'Interval {number}').replace('{number}', index + 1)} ${t('common.copyLower', 'copy')}`;
        state.intervals.splice(index + 1, 0, copy);
        renderIntervals();
        updateChart();
        updateStatus();
    }

    function removeInterval(index) {
        if (state.intervals.length === 1) {
            announce(t('workoutEditor.cannotRemoveOnlyInterval', 'Cannot remove the only interval'), true);
            return;
        }
        state.intervals.splice(index, 1);
        renderIntervals();
        updateChart();
        updateStatus();
    }

    function saveWorkflow(startAfter) {
        console.log('[saveWorkflow] Called with startAfter:', startAfter);
        if (window.QZ_OFFLINE) {
            announce(t('workoutEditor.offlineCannotSave', 'Offline: cannot save workouts'), true);
            return;
        }
        const payload = buildPayload();
        if (!payload) {
            console.error('[saveWorkflow] No payload generated');
            return;
        }
        console.log('[saveWorkflow] Payload name:', payload.name);
        setWorking(true);
        sendMessage('savetrainingprogram', payload, 'R_savetrainingprogram').then(content => {
            console.log('[saveWorkflow] Save response:', content);
            if (!content || (payload.sourceFit && !content.list)) {
                announce(t('workoutEditor.saveFailed', 'Save failed'), true);
                return;
            }
            if (payload.sourceFit) {
                payload.name = content.name || payload.name;
                state.sourceFit = false;
            }
            state.lastSaved = payload.sourceFit ? payload.name + '.xml' : payload.name;
            selectors.name.value = payload.name;
            updateChart();
            announce(t('workoutEditor.savedName', 'Saved {name}').replace('{name}', payload.name));

            console.log('[saveWorkflow] Refreshing program list...');
            return refreshProgramList().then(() => {
                console.log('[saveWorkflow] Program list refreshed. programFiles:', Object.keys(state.programFiles));
                selectors.programSelect.value = state.lastSaved;
                if (startAfter) {
                    console.log('[saveWorkflow] startAfter is true, checking for file:', payload.name);

                    // Try to find file with exact name or with common extensions
                    let foundFileName = null;
                    if (state.programFiles[payload.name]) {
                        foundFileName = payload.name;
                    } else if (state.programFiles[payload.name + '.xml']) {
                        foundFileName = payload.name + '.xml';
                    } else if (state.programFiles[payload.name + '.zwo']) {
                        foundFileName = payload.name + '.zwo';
                    }

                    // Verify file exists in program files map before starting
                    if (foundFileName) {
                        console.log('[saveWorkflow] File verified in list as:', foundFileName);
                        return startProgram(foundFileName);
                    } else {
                        // If not found immediately, wait a bit and try again
                        console.log('[saveWorkflow] File not immediately available, retrying...');
                        return new Promise(resolve => setTimeout(resolve, 300)).then(() => {
                            console.log('[saveWorkflow] Retry: refreshing program list again...');
                            return refreshProgramList();
                        }).then(() => {
                            console.log('[saveWorkflow] Retry: programFiles:', Object.keys(state.programFiles));

                            // Try again with extensions
                            let retryFileName = null;
                            if (state.programFiles[payload.name]) {
                                retryFileName = payload.name;
                            } else if (state.programFiles[payload.name + '.xml']) {
                                retryFileName = payload.name + '.xml';
                            } else if (state.programFiles[payload.name + '.zwo']) {
                                retryFileName = payload.name + '.zwo';
                            }

                            if (retryFileName) {
                                console.log('[saveWorkflow] File found after retry as:', retryFileName);
                                return startProgram(retryFileName);
                            } else {
                                announce(t('workoutEditor.workoutFileNotReady', 'Workout file not ready, please try again'), true);
                                console.error('[saveWorkflow] File not found in programs list after save and retry');
                                console.error('[saveWorkflow] Available files:', Object.keys(state.programFiles));
                                console.error('[saveWorkflow] Looking for:', payload.name, 'or', payload.name + '.xml', 'or', payload.name + '.zwo');
                            }
                        });
                    }
                } else {
                    console.log('[saveWorkflow] startAfter is false, not starting workout');
                }
            });
        }).catch(err => {
            console.error('[saveWorkflow] Error:', err);
            announce(t('workoutEditor.unableSaveWorkout', 'Unable to save workout'), true);
        }).finally(() => setWorking(false));
    }

    function startProgram(name) {
        console.log('[startProgram] Called with name:', name);
        if (window.QZ_OFFLINE) {
            announce(t('workoutEditor.offlineCannotStart', 'Offline: cannot start workouts'), true);
            return Promise.resolve();
        }

        // Get the file object for the saved workout
        const fileObj = state.programFiles[name];
        console.log('[startProgram] fileObj:', fileObj);
        if (!fileObj || !fileObj.url) {
            console.error('[startProgram] Cannot find workout file for:', name);
            announce(t('workoutEditor.cannotFindWorkoutFile', 'Cannot find workout file'), true);
            return Promise.resolve();
        }

        // Use the same pattern as training browser: open then autostart
        console.log('[startProgram] Sending trainprogram_open_clicked with url:', fileObj.url);
        sendMessage('trainprogram_open_clicked', { url: fileObj.url });

        setTimeout(() => {
            console.log('[startProgram] Sending trainprogram_autostart_requested');
            sendMessage('trainprogram_autostart_requested', {});
            announce(t('workoutEditor.workoutStarted', 'Workout started'));
        }, 100);

        return Promise.resolve();
    }

    function buildPayload() {
        const nameInput = selectors.name.value.trim();
        const sanitized = sanitizeName(nameInput || state.lastSaved || 'Workout');
        if (!state.intervals.length) {
            announce(t('workoutEditor.addAtLeastOneInterval', 'Add at least one interval'), true);
            return null;
        }
        for (let i = 0; i < state.intervals.length; i++) {
            const errors = intervalErrors(state.intervals[i]);
            if (!errors.length) {
                continue;
            }
            const { field, message } = errors[0];
            if (field.group === 'advanced' && !state.showAdvanced) {
                // The field would be saved but is hidden: show it so it can be fixed
                state.showAdvanced = true;
                selectors.advanced.checked = true;
                renderIntervals();
            }
            const input = selectors.intervalList.querySelector(`input[data-index="${i}"][data-key="${field.key}"]:not([type="checkbox"])`);
            if (input && input.scrollIntoView) {
                input.scrollIntoView({ block: 'center' });
            }
            announce(t('workoutEditor.fixField', 'Interval {number}, {field}: {error}')
                .replace('{number}', i + 1)
                .replace('{field}', (field.rampOf ? `${fieldName(field)}, ` : '') + resolveFieldLabel(field, state.intervals[i]))
                .replace('{error}', message), true);
            return null;
        }
        const list = [];
        for (const interval of state.intervals) {
            const durationEnabled = interval.__enabled_duration !== false;
            const distanceEnabled = interval.__enabled_distance !== false;
            const row = {};
            if (interval.waitForLap === true) {
                row.duration = '00:00:00';
                row.waitForLap = true;
            } else if (durationEnabled) {
                const durationSec = parseDuration(interval.duration);
                if (!durationSec) {
                    announce(t('workoutEditor.invalidDuration', 'Invalid duration in intervals'), true);
                    return null;
                }
                row.duration = formatDuration(durationSec);
            } else {
                const distance = Number(interval.distance);
                if (!distanceEnabled || !isFinite(distance) || distance <= 0) {
                    announce(t('workoutEditor.enableDurationOrDistance', 'Enable duration or enter a valid distance'), true);
                    return null;
                }
            }
            // Add interval name/label as textEvent with timeoffset=0 if present
            if (interval.name && interval.name.trim() !== '') {
                row.textEvents = [{
                    timeoffset: 0,
                    message: interval.name.trim()
                }];
            }
            FIELD_DEFS.forEach(field => {
                if (field.key === 'name' || field.key === 'duration' || field.key === 'waitForLap') {
                    return;
                }

                // The power ramp is handled separately after this loop
                if (field.rampOf && (field.rampOf === 'power' || !rampOn(interval, field.rampOf))) {
                    return;
                }

                // Check if field is valid for current device type
                if (!isFieldValidForDevice(field, state.device)) {
                    return;
                }

                // Skip synced fields (like pace) - don't save them, only save the primary field (speed)
                if (field.syncWith) {
                    return;
                }

                // Handle linked fields: forcespeed is automatically 1 if speed is enabled
                if (field.linkedTo) {
                    const parentEnabled = interval['__enabled_' + field.linkedTo] !== false;
                    if (field.key === 'forcespeed' && field.linkedTo === 'speed') {
                        // Always include forcespeed: 1 if speed is enabled, 0 otherwise
                        row[field.key] = parentEnabled ? 1 : 0;
                    }
                    return;
                }

                // Non-toggle selectors such as PID HR mode are always saved.
                const isEnabled = field.noToggle || field.rampOf || interval['__enabled_' + field.key] !== false;
                if (!isEnabled) {
                    return;
                }
                if (field.key === 'distance' && (durationEnabled || interval.waitForLap === true)) {
                    return;
                }
                const value = interval[field.key];
                if (value !== undefined && value !== null && value !== '') {
                    let finalValue = field.type === 'number' ? Number(value) : value;

                    // Convert distance/speed from miles to km if needed (XML always stores in km)
                    if (field.type === 'number' && (field.unitKey === 'distance' || field.unitKey === 'speed') && state.miles) {
                        finalValue = finalValue * 1.60934;
                    }

                    row[field.key] = finalValue;
                }
            });

            // Power ramp
            if (rampOn(interval, 'power')) {
                delete row.power;
                if (rampInFtp(interval)) {
                    row.powerzonefrom = Number(interval.power) / 100;
                    row.powerzoneto = Number(interval.powerto) / 100;
                } else {
                    row.powerfrom = Number(interval.power);
                    row.powerto = Number(interval.powerto);
                }
            }
            list.push(row);
        }
        return {
            name: sanitized,
            device: state.device,
            sourceFit: state.sourceFit,
            list: list
        };
    }

    function sanitizeName(name) {
        // Remove common file extensions before sanitizing to prevent duplicate files
        let baseName = name;
        if (baseName.toLowerCase().endsWith('.xml')) {
            baseName = baseName.slice(0, -4);
        } else if (baseName.toLowerCase().endsWith('.zwo') || baseName.toLowerCase().endsWith('.fit')) {
            baseName = baseName.slice(0, -4);
        }
        // Keep any letters (Cyrillic, accents, CJK...): only replace characters a file name cannot hold
        return baseName.trim().replace(/\s+/g, '_').replace(/[\\/:*?"<>|\u0000-\u001F]/g, '_').slice(0, 100).replace(/^\.+|\.+$/g, '') || 'Workout';
    }

    function normalizeDevice(key) {
        return DEVICE_KEYS.indexOf(key) >= 0 ? key : null;
    }

    function isFieldValidForDevice(field, deviceType) {
        // Always allow name and duration
        if (field.key === 'name' || field.key === 'duration') {
            return true;
        }
        // Check if field is valid for all devices
        if (field.devices === 'all') {
            return true;
        }
        // Check if field is valid for the current device
        if (Array.isArray(field.devices)) {
            return field.devices.includes(deviceType);
        }
        return false;
    }

    function updateChart() {
        const payload = buildChartPayload();
        WorkoutEditorApp.update(payload);
    }

    function buildChartPayload() {
        let cursor = 0;
        const rows = [];
        const seriesDefs = (SERIES_DEFS[state.device] || []).slice();
        // Show actual HR targets, including after explicitly saving a FIT as XML.
        if (state.intervals.some(row => (row.__enabled_HRmin !== false && row.HRmin > 0) ||
                                        (row.__enabled_HRmax !== false && row.HRmax > 0))) {
            seriesDefs.push(
                { key: 'HRmin', label: () => t('workoutEditor.hrMin', 'HR Min'), color: '#e57373', unit: () => 'bpm', axisLabel: () => 'bpm' },
                { key: 'HRmax', label: () => t('workoutEditor.hrMax', 'HR Max'), color: '#c62828', unit: () => 'bpm', axisLabel: () => 'bpm' }
            );
        }
        if (state.device === 'treadmill' && state.intervals.some(row => row.__enabled_power !== false && row.power >= 0))
            seriesDefs.push({ key: 'power', label: () => t('workoutEditor.power', 'Power'), color: '#ef6c00', unit: () => 'W', axisLabel: () => 'W' });
        const series = seriesDefs.map(def => ({
            key: def.key,
            label: def.label(),
            color: def.color,
            unit: unitLabel(typeof def.unit === 'function' ? def.unit() : def.unit),
            axisLabel: typeof def.axisLabel === 'function' ? def.axisLabel() : def.axisLabel,
            stepped: def.stepped !== false && !state.intervals.some(row => rampOn(row, def.key)),
            points: []
        }));

        state.intervals.forEach(interval => {
            // For treadmill: if distance is used instead of duration, calculate duration from speed
            let duration;
            const hasDistance = interval.__enabled_distance !== false && interval.distance > 0;
            const hasSpeed = interval.__enabled_speed !== false && interval.speed > 0;

            if (state.device === 'treadmill' && hasDistance && hasSpeed) {
                // Calculate duration from distance and speed: duration (sec) = distance (km) / speed (km/h) * 3600
                duration = (parseFloat(interval.distance) / parseFloat(interval.speed)) * 3600;
            } else {
                // Use duration field
                duration = parseDuration(interval.duration);
            }

            if (interval.waitForLap === true) {
                duration = 60; // visual placeholder, never saved as a timed step
            }
            if (!duration) {
                return;
            }
            const start = cursor;
            const end = cursor + duration;
            const intervalCopy = Object.assign({}, interval);
            delete intervalCopy.__selected;
            // Remove all __enabled_ properties from the copy
            Object.keys(intervalCopy).forEach(key => {
                if (key.startsWith('__enabled_')) {
                    delete intervalCopy[key];
                }
            });
            rows.push(Object.assign({ start, durationSeconds: duration }, intervalCopy));
            series.forEach(serie => {
                if (rampOn(interval, serie.key)) {
                    serie.points.push(...rampPoints(interval, serie.key, start, end));
                    return;
                }
                // Skip disabled fields in the chart
                const isEnabled = interval['__enabled_' + serie.key] !== false;
                if (!isEnabled) {
                    return;
                }
                const value = interval[serie.key];
                if (value !== undefined && value !== null && value !== '') {
                    serie.points.push({ x: start, y: Number(value) });
                    serie.points.push({ x: end, y: Number(value) });
                }
            });
            cursor = end;
        });

        return {
            title: selectors.name.value.trim() || t('workoutEditor.untitledWorkout', 'Untitled Workout'),
            subtitle: devicePrettyName(state.device),
            totalSeconds: cursor,
            series: series.filter(s => s.points.length),
            rows: rows
        };
    }

    function updateStatus() {
        const totalSeconds = state.intervals.reduce((acc, interval) => acc + parseDuration(interval.duration), 0);
        const formattedDuration = formatDuration(totalSeconds);
        selectors.statusDuration.textContent = formattedDuration;
        selectors.statusIntervals.textContent = String(state.intervals.length);
        if (selectors.workoutChart) {
            selectors.workoutChart.setAttribute('aria-label', tAria('workoutEditor.chartDescription', '{name} preview chart. {count} intervals. Total duration {duration}.', {
                name: selectors.name.value.trim() || t('workoutEditor.untitledWorkout', 'Untitled Workout'),
                count: state.intervals.length,
                duration: formattedDuration
            }));
        }
    }

    function formatDuration(totalSeconds) {
        totalSeconds = Math.max(0, Math.floor(totalSeconds || 0));
        const hours = Math.floor(totalSeconds / 3600);
        const minutes = Math.floor((totalSeconds % 3600) / 60);
        const seconds = totalSeconds % 60;
        const hh = hours.toString().padStart(2, '0');
        const mm = minutes.toString().padStart(2, '0');
        const ss = seconds.toString().padStart(2, '0');
        return `${hh}:${mm}:${ss}`;
    }

    function isDigits(text) {
        if (!text) {
            return false;
        }
        for (const ch of text) {
            if (ch < '0' || ch > '9') {
                return false;
            }
        }
        return true;
    }

    // Seconds, mm:ss or hh:mm:ss; anything else ("1.5", "5m", "1:2:3:4") is not a duration
    function isDurationText(text) {
        const parts = String(text || '').split(':').map(part => part.trim());
        return parts.length <= 3 && parts.every(isDigits);
    }

    function parseDuration(text) {
        if (!text || !isDurationText(text)) {
            return 0;
        }
        const parts = text.split(':').map(part => parseInt(part, 10));
        if (parts.some(num => isNaN(num))) {
            return 0;
        }
        if (parts.length === 3) {
            return parts[0] * 3600 + parts[1] * 60 + parts[2];
        }
        if (parts.length === 2) {
            return parts[0] * 60 + parts[1];
        }
        if (parts.length === 1) {
            return parts[0];
        }
        return 0;
    }

    // Pace conversion functions
    function speedToPace(speed) {
        // speed in km/h or mph -> pace in min/km or min/mi
        if (!speed || speed <= 0) {
            return '';
        }
        // whole seconds first: rounding the seconds apart from the minutes turned 12.01 km/h
        // (4.9958 min) into "4:60" instead of "5:00"
        const totalSeconds = Math.round(3600 / speed); // seconds per km or mile
        const minutes = Math.floor(totalSeconds / 60);
        const seconds = totalSeconds % 60;
        return minutes + ':' + seconds.toString().padStart(2, '0');
    }

    // The pace the user typed or stepped to, while the speed is still the one made from it:
    // the speed keeps one decimal, so the pace read back from it moved ("7:00" became "6:59",
    // and +/- went by 3 or 4 seconds instead of 5)
    function shownPace(row, key, speed) {
        const typed = row['__' + key];
        if (typed !== undefined && paceToSpeed(typed) === Number(speed)) {
            return typed;
        }
        return speedToPace(speed);
    }

    function paceToSpeed(paceStr) {
        // pace in mm:ss format -> speed in km/h or mph
        if (!paceStr) {
            return 0;
        }
        const parts = paceStr.split(':').map(p => parseInt(p, 10));
        if (parts.length !== 2 || parts.some(num => isNaN(num))) {
            return 0;
        }
        const totalMinutes = parts[0] + parts[1] / 60;
        if (totalMinutes <= 0) {
            return 0;
        }
        const speed = 60 / totalMinutes;
        return Math.round(speed * 10) / 10; // round to 1 decimal
    }

    // Pace as typed: minutes with an optional separator and seconds ("6:30", "6,30", "630");
    // seconds up to 59 and at least 1:00 – the same floor as the -/+ buttons
    function isValidPace(raw, formatted) {
        const text = String(raw || '').trim();
        let separator = -1;
        for (let i = 0; i < text.length; i++) {
            if (':.,'.indexOf(text[i]) >= 0) {
                if (separator >= 0) {
                    return false;
                }
                separator = i;
            }
        }
        const minutesText = separator >= 0 ? text.slice(0, separator) : text;
        if (!isDigits(minutesText) || (separator >= 0 && !isDigits(text.slice(separator + 1)))) {
            return false;
        }
        const parts = String(formatted || '').split(':');
        if (parts.length !== 2 || parts[1].length !== 2) {
            return false;
        }
        return Number(parts[1]) <= 59 && Number(parts[0]) >= 1;
    }

    function formatPaceInput(text) {
        // Force mm:ss format as user types
        if (!text) {
            return '';
        }
        // Remove all non-digits
        const digits = text.replace(/\D/g, '');
        if (!digits) {
            return '';
        }
        // Format as mm:ss
        if (digits.length <= 2) {
            return digits;
        }
        const minutes = digits.slice(0, -2);
        const seconds = digits.slice(-2);
        return minutes + ':' + seconds;
    }

    function devicePrettyName(key) {
        switch (key) {
        case 'bike':
            return t('device.bike', 'Bike');
        case 'elliptical':
            return t('device.elliptical', 'Elliptical');
        case 'rower':
            return t('device.rower', 'Rower');
        case 'jumprope':
            return t('device.jumprope', 'Jump Rope');
        case 'stairclimber':
            return t('device.stairclimber', 'Stair Climber');
        default:
            return t('device.treadmill', 'Treadmill');
        }
    }

    function announce(message, error) {
        selectors.statusMessage.textContent = message || '';
        selectors.statusMessage.classList.toggle('error', !!error);
        if (message) {
            clearTimeout(announce.timer);
            announce.timer = setTimeout(() => {
                selectors.statusMessage.textContent = '';
                selectors.statusMessage.classList.remove('error');
            }, 5000);
        }
    }

    function setWorking(active) {
        state.loading = active;
        [selectors.saveWorkout, selectors.saveStartWorkout, selectors.loadProgram, selectors.deleteProgram, selectors.refreshPrograms, selectors.addInterval, selectors.clearIntervals, selectors.pasteClipboard]
            .forEach(btn => btn && (btn.disabled = active));
        updateControls();
    }

    function sendMessage(msg, content, replyMsg) {
        if (window.QZ_OFFLINE) {
            return Promise.resolve(null);
        }
        if (!replyMsg) {
            // Nothing answers these (open a workout, start it): one try. With 3 the queue sent
            // the message again 15 and 30 s later, waiting for a reply that never comes, so the
            // action itself repeated - with the editor page kept, Save & Start started the workout
            // again and closed the editor on its next opening. The queue drops the element 15 s
            // after its one try; nobody waits for it (enqueue() is not called)
            main_ws_enqueue(new MainWSQueueElement({ msg, content }, function () { return null; }, 15000, 1));
            return Promise.resolve(null);
        }
        const el = new MainWSQueueElement({ msg, content }, function (response) {
            if (response.msg === replyMsg) {
                return response.content;
            }
            return null;
        }, 15000, 3);
        return el.enqueue();
    }

    async function repeatSelection() {
        try {
            console.log('[repeatSelection] Starting repeat selection');
            const selected = [];
            state.intervals.forEach((row, idx) => {
                if (row.__selected) {
                    selected.push(idx);
                }
            });
            console.log('[repeatSelection] Selected indices:', selected);

            if (!selected.length) {
            announce(t('workoutEditor.selectConsecutiveFirst', 'Select one or more consecutive intervals first'), true);
                console.log('[repeatSelection] No intervals selected');
                return;
            }

            selected.sort((a, b) => a - b);
            for (let i = 1; i < selected.length; i++) {
                if (selected[i] !== selected[i - 1] + 1) {
                    announce(t('workoutEditor.selectionMustBeConsecutive', 'Selection must be consecutive'), true);
                    console.log('[repeatSelection] Selection not consecutive');
                    return;
                }
            }

            console.log('[repeatSelection] Prompting for repeat count');
            const promptValue = await dialog.prompt(
                t('workoutEditor.repeatBlockPrompt', 'Repeat block how many times (total cycles)?'),
                '2',
                t('workoutEditor.repeatSelection', 'Repeat Selection')
            );
            console.log('[repeatSelection] Prompt returned:', promptValue);

            if (promptValue === null || promptValue === '') {
                announce(t('workoutEditor.repeatCancelled', 'Repeat cancelled'), false);
                console.log('[repeatSelection] User cancelled or empty input');
                return;
            }

            const times = parseInt(promptValue, 10);
            console.log('[repeatSelection] Parsed times:', times);

            if (Number.isNaN(times) || times < 2) {
                announce(t('workoutEditor.enterNumberGreaterThanOne', 'Enter a number greater than 1'), true);
                console.log('[repeatSelection] Invalid repeat count:', times);
                return;
            }

            const start = selected[0];
            const end = selected[selected.length - 1];
            console.log('[repeatSelection] Repeating intervals from', start, 'to', end, 'for', times, 'total cycles');

            const block = state.intervals.slice(start, end + 1).map(cloneInterval);
            console.log('[repeatSelection] Created block with', block.length, 'intervals');

            let insertAt = end + 1;
            for (let t = 1; t < times; t++) {
                const clones = block.map(cloneInterval);
                console.log('[repeatSelection] Iteration', t, '- Inserting', clones.length, 'clones at position', insertAt);
                state.intervals.splice(insertAt, 0, ...clones);
                insertAt += clones.length;
            }

            console.log('[repeatSelection] After repeat, total intervals:', state.intervals.length);

            state.intervals.forEach(row => { row.__selected = false; });
            renderIntervals();
            updateChart();
            updateStatus();
            updateControls();

            const message = t('workoutEditor.blockRepeatedTimes', 'Block repeated {times} times').replace('{times}', times);
            announce(message);
            console.log('[repeatSelection]', message);
        } catch (error) {
            console.error('[repeatSelection] Error:', error);
            announce(t('workoutEditor.errorRepeatingSelection', 'Error repeating selection: {message}').replace('{message}', error.message), true);
        }
    }

    function hasSelection() {
        const result = state.intervals.some(row => row.__selected);
        console.log('[hasSelection] Result:', result, 'Total intervals:', state.intervals.length);
        return result;
    }

    function updateControls() {
        const offline = window.QZ_OFFLINE;
        if (selectors.saveWorkout) {
            selectors.saveWorkout.disabled = state.loading || offline;
        }
        if (selectors.saveStartWorkout) {
            selectors.saveStartWorkout.disabled = state.loading || offline;
        }
        if (selectors.loadProgram) {
            selectors.loadProgram.disabled = state.loading || offline || !state.programs.length;
        }
        if (selectors.deleteProgram) {
            selectors.deleteProgram.disabled = state.loading || offline || !state.programs.length;
        }
        if (selectors.refreshPrograms) {
            selectors.refreshPrograms.disabled = state.loading || offline;
        }
        if (selectors.pasteClipboard) {
            selectors.pasteClipboard.disabled = state.loading || offline;
        }
        if (selectors.programSelect) {
            selectors.programSelect.disabled = offline || state.loading || !state.programs.length;
        }
        if (selectors.repeatSelection) {
            const shouldDisable = state.loading || !hasSelection();
            selectors.repeatSelection.disabled = shouldDisable;
            console.log('[updateControls] Repeat selection button disabled:', shouldDisable);
        }
        if (selectors.offlineBanner) {
            selectors.offlineBanner.classList.toggle('hidden', !offline);
        }
    }

    function cloneInterval(interval) {
        const clone = JSON.parse(JSON.stringify(interval));
        delete clone.__selected;
        return clone;
    }

})();
