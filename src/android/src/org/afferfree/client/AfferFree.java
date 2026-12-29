package org.afferfree.client;

import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;

/** Binding intent and primitive Bundle keys. The client has no dependency on USB or vendor code. */
public final class AfferFree {
    private AfferFree() {}

    /** Equipment clients can receive direct USB, SensorData or read-only Bike metrics. */
    public static final String ACTION_EQUIPMENT = "org.afferfree.client.EQUIPMENT";
    public static final String ACTION_USB = "org.afferfree.client.USB";

    public static Intent intent() {
        return new Intent(ACTION_EQUIPMENT).setPackage("org.afferfree");
    }

    /** Retain the direct USB-only contract advertised since 0.2.1. */
    public static Intent usbIntent() {
        return new Intent(ACTION_USB).setPackage("org.afferfree");
    }

    /** SensorData reads several fields in sequence. Workout metrics arrive about once a second. */
    public static final long MAX_AGE_MS = 500L;
    public static final long SENSOR_DATA_MAX_AGE_MS = 1000L;
    public static final long METRICS_MAX_AGE_MS = 2500L;
    public static final long AURORA_MAX_AGE_MS = 2500L;
    public static final String TREAD_PLUS = "tread_plus";
    // Tread+ Workout Services values are doubles. Empty strings mean that units were absent.
    public static final String METRICS_SPEED = "metricsSpeed";
    public static final String METRICS_INCLINE = "metricsIncline";
    public static final String METRICS_SPEED_UNIT = "metricsSpeedUnit";
    public static final String METRICS_INCLINE_UNIT = "metricsInclineUnit";
    public static final String METRICS_UPDATES = "metricsUpdates"; // long, within this subscription
    public static final String AURORA_STOCK = "aurora_stock";
    public static final String AURORA_USB = "aurora_usb";
    // Read-only controller observations. No stock unit flag, unlock state or control capability is implied.
    public static final String AURORA_SC = "auroraSc";
    public static final String AURORA_MCB = "auroraMcb";
    public static final String AURORA_STATE = "auroraState";
    public static final String AURORA_COUNT = "auroraCount";
    public static final String AURORA_KEY_RAW = "auroraKeyRaw";
    public static final String AURORA_STOP_RAW = "auroraStopRaw";
    public static final String AURORA_WATCHDOG = "auroraWatchdog";
    public static final String AURORA_WARNING = "auroraWarning";
    public static final String AURORA_FAULTS = "auroraFaults";
    public static final String STOCK_VERSION = "stockVersion"; // int
    public static final String CONTROLLER_TIME = "controllerTime"; // long, source clock, never wall time
    public static final String SPEED_UNIT_RAW = "speedUnitRaw"; // int, zero may be unset
    public static final String SPEED_UNIT_CONFIRMED = "speedUnitConfirmed"; // boolean
    public static final String SPEED_RAW = "speedRaw"; // int
    public static final String GRADE_RAW = "gradeRaw"; // int
    public static final String TARGET_SPEED_RAW = "targetSpeedRaw"; // int
    public static final String TARGET_GRADE_RAW = "targetGradeRaw"; // int
    public static final String MACHINE = "machine"; // String
    public static final String BIKE = "bike", BIKE_PLUS = "bike_plus", TREAD = "tread";
    public static final String FLATIRON = "flatiron";
    public static final String SOURCE = "source"; // String
    public static final String USB = "usb";
    public static final String SENSOR_DATA = "sensor_data";
    public static final String METRICS_SERVICE = "metrics_service";
    public static final String RECEIVED_MS = "receivedElapsedRealtimeMs"; // long
    public static final String SEQUENCE = "sequence"; // long, increasing for this service lifetime
    public static final String RPM = "rpm"; // int, crank
    public static final String WATTS = "watts"; // double
    public static final String RESISTANCE = "resistance"; // int, percent
    public static final String TARGET_RESISTANCE = "targetResistance"; // int, Bike+
    public static final String TARGET_WATTS = "targetWatts"; // int, Bike+ when active
    public static final String POWER_MODE = "powerMode"; // int, Titan 5.11
    public static final String POWER_TARGET_RESISTANCE = "powerTargetResistance"; // float, active follow
    public static final String MOTOR_DRIVER_ID = "motorDriverId"; // int, raw ID
    public static final String LOAD_CELL_ID = "loadCellId"; // int, raw supplier ID
    public static final String MOTOR_POSITION = "motorPosition"; // int, Bike+
    public static final String BRAKE_POSITION = "brakePosition"; // int, FlatIron
    public static final String SYSTEM_STATE = "systemState"; // int, FlatIron
    public static final String ADC = "adc"; // int, original Bike when available
    public static final String SPEED_MPH = "speedMph"; // double
    public static final String GRADE_PERCENT = "gradePercent"; // double
    public static final String TARGET_SPEED_MPH = "targetSpeedMph"; // double
    public static final String TARGET_GRADE_PERCENT = "targetGradePercent"; // double
    public static final String MAX_SPEED_MPH = "maxSpeedMph"; // double
    public static final String MAX_GRADE_PERCENT = "maxGradePercent"; // double
    public static final String SAFETY_KEY = "safetyKey"; // int, 0 removed, 1 present
    // Optional, read-only controller diagnostics. Missing fields have no confirmed layout.
    public static final String TREAD_HEALTH = "treadHealth"; // int bit mask
    public static final String TREAD_EVENT_COUNT = "treadEventCount"; // int
    public static final String TREAD_LOG_FLAGS = "treadLogFlags"; // int bit mask
    public static final String TREAD_LOG_AVAILABLE = "treadLogAvailable"; // boolean
    public static final String TREAD_STOP_EVENT = "treadStopEvent"; // boolean
    public static final String WATCHDOG_MAX_IDLE = "watchdogMaxIdle"; // int, controller units
    public static final String WATCHDOG_RESETS = "watchdogResets"; // int
    public static final String TREAD_LOCKED = "treadLocked"; // boolean, absent when unknown
    public static final String PERSON_PRESENT = "personPresent"; // int, controller value
    public static final String MOTOR_RPM = "motorRpm"; // int, Tread

    public static long maxAgeMs(String source) {
        if (AURORA_USB.equals(source)) return 750L;
        if (AURORA_STOCK.equals(source)) return AURORA_MAX_AGE_MS;
        if (METRICS_SERVICE.equals(source)) return METRICS_MAX_AGE_MS;
        return SENSOR_DATA.equals(source) ? SENSOR_DATA_MAX_AGE_MS : MAX_AGE_MS;
    }

    /** Also check age on receipt. One-way callbacks may wait in a busy consumer's Binder queue. */
    public static boolean isFresh(Bundle sample) {
        if (sample == null || !sample.containsKey(RECEIVED_MS)) return false;
        long age = SystemClock.elapsedRealtime() - sample.getLong(RECEIVED_MS);
        return age >= 0 && age <= maxAgeMs(sample.getString(SOURCE));
    }
}
