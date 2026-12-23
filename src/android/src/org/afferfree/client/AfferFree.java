// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree 66b0abb7d085b314b5cc0fd7ebd0e280eb37c746; see assets/licenses/AfferFree.txt.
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
    public static final String MACHINE = "machine"; // String
    public static final String BIKE = "bike", BIKE_PLUS = "bike_plus", TREAD = "tread";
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
    public static final String MOTOR_POSITION = "motorPosition"; // int, Bike+
    public static final String ADC = "adc"; // int, original Bike when available
    public static final String SPEED_MPH = "speedMph"; // double
    public static final String GRADE_PERCENT = "gradePercent"; // double
    public static final String TARGET_SPEED_MPH = "targetSpeedMph"; // double
    public static final String TARGET_GRADE_PERCENT = "targetGradePercent"; // double
    public static final String MAX_SPEED_MPH = "maxSpeedMph"; // double
    public static final String MAX_GRADE_PERCENT = "maxGradePercent"; // double
    public static final String SAFETY_KEY = "safetyKey"; // int, 0 removed, 1 present
    public static final String TREAD_LOCKED = "treadLocked"; // boolean, absent when unknown
    public static final String PERSON_PRESENT = "personPresent"; // int, controller value
    public static final String MOTOR_RPM = "motorRpm"; // int, Tread

    public static long maxAgeMs(String source) {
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
