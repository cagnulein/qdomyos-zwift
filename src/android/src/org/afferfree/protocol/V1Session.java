// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree 66b0abb7d085b314b5cc0fd7ebd0e280eb37c746; see assets/licenses/AfferFree.txt.
package org.afferfree.protocol;

import java.io.IOException;

/** Polls the original Bike in complete rounds. Never reuse a partial round after an I/O failure. */
public final class V1Session {
    private V1Session() {}

    /** Read a complete frame for a fixed sensor query, over serial or Android SensorData. */
    @FunctionalInterface
    public interface Reader {
        byte[] query(V1.Query query) throws IOException;
    }

    /** Complete transport reply rejected by framing, checksum or sensor range validation. */
    public static final class RejectedFrameException extends IOException {
        public RejectedFrameException(String message, Throwable cause) { super(message, cause); }
    }

    public static V1Status readRound(Reader reader) throws IOException {
        try {
            byte[] rpm = reader.query(V1.Query.RPM);
            if (rpm.length > 0 && (rpm[0] & 255) == 0xe1) return V1.combined(rpm);
            V1.Query.RPM.decode(rpm);
            byte[] power = reader.query(V1.Query.POWER);
            V1.Query.POWER.decode(power);
            byte[] adc = reader.query(V1.Query.ADC);
            V1.Query.ADC.decode(adc);
            return V1.sample(rpm, power, adc, reader.query(V1.Query.RESISTANCE));
        } catch (IllegalArgumentException e) {
            throw new RejectedFrameException(e.getMessage(), e);
        }
    }

}
