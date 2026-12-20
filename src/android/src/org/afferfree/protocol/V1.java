// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a; see assets/licenses/AfferFree.txt.
package org.afferfree.protocol;

import java.util.Arrays;

/** Original Bike sensor requests and replies. There is no resistance actuator on this interface. */
public final class V1 {
    public static final int BAUD = 19200, TIMEOUT_MS = 200, INTERVAL_MS = 50;
    private V1() {}

    public enum Query {
        RPM(0x41, 3), POWER(0x44, 5), RESISTANCE(0x49, 3), ADC(0x4a, 4);

        final int id, digits;

        Query(int id, int digits) {
            this.id = id;
            this.digits = digits;
        }

        public byte[] request() {
            return new byte[]{(byte) 0xf5, (byte) id, (byte) (0xf5 + id), (byte) 0xf6};
        }

        public int decode(byte[] frame) {
            if (frame.length < 5 || (frame[0] & 255) != 0xf1 || frame[1] != id
                    || !(frame[2] == digits || this == RESISTANCE && frame[2] == 4)) {
                throw new IllegalArgumentException("Unexpected Bike reply for " + name());
            }
            return decimal(frame);
        }
    }

    static int decimal(byte[] frame) {
        validate(frame);
        int value = 0;
        for (int i = frame.length - 3; i >= 3; i--) {
            int digit = frame[i] - '0';
            if (digit < 0 || digit > 9) throw new IllegalArgumentException("Non-decimal Bike reading");
            value = value * 10 + digit;
        }
        return value;
    }

    static void validate(byte[] frame) {
        int n = frame.length;
        if (n < 5 || n != (frame[2] & 255) + 5 || (frame[n - 1] & 255) != 0xf6) {
            throw new IllegalArgumentException("Bad Bike frame length or terminator");
        }
        boolean binary = (frame[0] & 255) == 0xe1;
        int check = 0;
        for (int i = 0; i < n - 2; i++) check = binary ? check ^ frame[i] : check + frame[i];
        if ((byte) check != frame[n - 2]) throw new IllegalArgumentException("Bad Bike checksum");
    }

    static V1Status combined(byte[] frame) {
        if (frame.length != 11 || (frame[0] & 255) != 0xe1 || frame[1] != Query.RPM.id) {
            throw new IllegalArgumentException("Unexpected combined Bike reply");
        }
        validate(frame);
        int rpm = frame[3] & 255, resistance = frame[4] & 255;
        int watts = (frame[5] & 255) * 256 + (frame[6] & 255);
        if (resistance == 254) {
            // The sensor uses 0xfe to report the emergency brake.
            rpm = watts = 0;
            resistance = 100;
        }
        return new V1Status(rpm, watts * 100, resistance, -1, "", frame);
    }

    static V1Status sample(byte[] rpm, byte[] power, byte[] adc, byte[] resistance) {
        int rpmValue = Query.RPM.decode(rpm);
        int centiwatts = Query.POWER.decode(power) * 10;
        int level = Query.RESISTANCE.decode(resistance);
        int rawAdc = adc == null ? -1 : Query.ADC.decode(adc);
        int offset = rpm.length + power.length + (adc == null ? 0 : adc.length);
        byte[] frames = Arrays.copyOf(rpm, offset + resistance.length);
        System.arraycopy(power, 0, frames, rpm.length, power.length);
        if (adc != null) System.arraycopy(adc, 0, frames, rpm.length + power.length, adc.length);
        System.arraycopy(resistance, 0, frames, offset, resistance.length);
        return new V1Status(rpmValue, centiwatts, level, rawAdc, "", frames);
    }
}
