// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a; see assets/licenses/AfferFree.txt.
package org.afferfree.protocol;

/** One coherent original Bike sample. Power uses BikeData hundredths of a watt. */
public final class V1Status {
    public final int rpm, powerRaw, resistance, adc;
    public final String firmware;
    private final byte[] packet;

    public V1Status(int rpm, int powerRaw, int resistance, int adc, String firmware, byte[] packet) {
        if (rpm < 0 || rpm > 199 || powerRaw < 0 || powerRaw > 200_000
                || resistance < 0 || resistance > 100) {
            throw new IllegalArgumentException("Original Bike reading outside sensor range");
        }
        this.rpm = rpm;
        this.powerRaw = powerRaw;
        this.resistance = resistance;
        this.adc = adc;
        this.firmware = firmware == null ? "" : firmware;
        this.packet = packet == null ? new byte[0] : packet.clone();
    }

    public byte[] bytes() { return packet.clone(); }
    public double watts() { return powerRaw / 100.0; }
}
