package org.afferfree.protocol;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.StringJoiner;

/** An immutable snapshot. Wire integers are big-endian, including returned power targets. */
public final class BikeStatus {
    static final int HEADER = 0xdeadbeef, TRAILER = 0xccddeeff;
    private final ByteBuffer data;
    public final boolean formatV2, homingV2;
    public final int rpm, powerRaw, resistance, target, load, position, start, end;
    public final int calibration, angle, health, system, errorIndex, errors;
    public final boolean immersive;
    public final int baseline, powerMode, setPoint, powerState, rampUp, rampDown, maxResistance, minRpm;
    public final int motorDriverId, loadCellId;
    public final Integer targetWatts;
    public final float powerTargetResistance;
    /** Compatibility alias for powerTargetResistance. */
    public final float powerTarget;
    public final String firmware;

    public BikeStatus(byte[] frame, boolean formatV2, boolean homingV2) {
        this(frame, formatV2, homingV2, null);
    }

    public BikeStatus(byte[] frame, Titan platform) {
        this(frame, platform.supports(Titan.FORMAT_V2), platform.supports(Titan.HOMING_V2), platform);
    }

    private BikeStatus(byte[] frame, boolean formatV2, boolean homingV2, Titan platform) {
        if (frame.length != Titan.SIZE) throw new Titan.InvalidReply("status-length");
        data = ByteBuffer.wrap(frame.clone());
        if (data.getInt(0) != HEADER) throw new Titan.InvalidReply("status-header");
        if (data.getInt(252) != TRAILER) throw new Titan.InvalidReply("status-trailer");
        if (platform != null) platform.checkStatusVersion(data);
        motorDriverId = platform == null ? -1 : platform.motorDriverId;
        loadCellId = platform != null && platform.is511() ? u8(238) : -1;
        this.formatV2 = formatV2;
        this.homingV2 = homingV2;
        firmware = data.getShort(12) + "." + data.getShort(14);
        rpm = bounded(32, 250);
        resistance = bounded(36, 100);
        target = bounded(40, 100);
        load = data.getInt(44);
        position = data.getInt(48);
        start = formatV2 ? 0 : data.getInt(52);
        end = formatV2 ? 8000 : data.getInt(56);
        health = formatV2 && homingV2 ? u8(52) : 0;
        immersive = formatV2 && u8(58) != 0;
        baseline = formatV2 ? u8(59) : 0;
        calibration = data.getInt(60);
        angle = data.getInt(64);
        powerRaw = bounded(68, 250000);
        system = u8(73);
        errorIndex = formatV2 ? 1 : u8(74);
        errors = data.getInt(120);
        powerMode = u8(240);
        setPoint = (data.getShort(241) & 0xffff);
        targetWatts = powerMode == 1 ? setPoint : null;
        powerTargetResistance = data.getFloat(243);
        powerTarget = powerTargetResistance;
        powerState = u8(247);
        rampUp = u8(248);
        rampDown = u8(249);
        maxResistance = u8(250);
        minRpm = u8(251);
    }

    public String loadCellSupplier() {
        switch (loadCellId) {
            case 1: return "Charder";
            case 2: return "VPG";
            case 3: return "NMB";
            default: return "unknown";
        }
    }

    private int u8(int offset) { return (data.get(offset) & 255); }
    private int bounded(int offset, int limit) {
        return Math.min(limit, Math.max(0, data.getInt(offset)));
    }

    public double watts() { return powerRaw / 100.0; }
    public byte[] bytes() { return data.array().clone(); }

    public String packetTime() { return timestamp(4); }
    public int errorCode(int slot) { return u8(historyOffset(slot)); }
    public String errorTime(int slot) { return timestamp(historyOffset(slot) + 1); }

    private int historyOffset(int slot) {
        if (slot < 0 || slot >= 5) throw new IllegalArgumentException("History slot must be 0..4");
        return 75 + slot * 9;
    }

    private String timestamp(int offset) {
        return parts(offset, 6) + ":" + (data.getShort(offset + 6) & 0xffff);
    }

    private String parts(int offset, int length) {
        StringJoiner fields = new StringJoiner(":");
        for (int i = offset; i < offset + length; i++) fields.add(Integer.toString(u8(i)));
        return fields.toString();
    }

    public int[] errorMap() {
        int[] codes = new int[15];
        int next = 0;
        for (int i = 1; i <= 14; i++) if ((errors & (1 << i)) != 0) codes[next++] = i;
        return codes;
    }

    public int[] extendedErrors() {
        int[] codes = new int[5];
        if (homingV2) {
            int next = 0;
            for (int i = 15; i <= 18; i++) {
                if ((errors & (1 << i)) != 0) codes[next++] = i == 15 ? 255 : i;
            }
            if ((health & 4) != 0) codes[next] = 254;
        }
        return codes;
    }

    private String serial(int offset) {
        return new String(data.array(), offset, 16, StandardCharsets.ISO_8859_1);
    }

    public String frameSerial() { return serial(16); }
    public String qSerial() { return serial(165); }
    public String pSerial() { return serial(181); }
    public String loadSerial() { return Integer.toHexString(data.getInt(197)); }
    public int tableState() { return u8(72); }
    public float tableEntry(int index) {
        if (index < 0 || index >= 10) throw new IllegalArgumentException("Table index must be 0..9");
        return data.getFloat(124 + index * 4);
    }
    public int tableCrc() { return u8(164); }
    public float loadOffset() { return data.getFloat(201); }
    public int writeCycle() { return data.getInt(205); }
    public String writeDate() { return parts(209, 4); }
    public String writeTime() { return parts(213, 4); }
    public int zero() { return data.getShort(217); }
    public int span() { return data.getShort(219); }
    public int temperature() { return data.getShort(221); }
    public float resistanceOffset() { return data.getFloat(223); }
    public int positionOffset() { return data.getShort(227); }
    public float legacyResistance() { return data.getFloat(229); }
    public String loadVersion() { return String.format(Locale.ROOT, "%02X.%02X", u8(233), u8(234)); }
    public int appliedOffset() { return data.getShort(235); }
    public int stallThreshold() { return u8(237); }
    public boolean logAvailable() { return (u8(239) & 1) != 0; }
}
