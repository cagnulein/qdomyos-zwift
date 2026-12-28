package org.afferfree.protocol;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Identification reply for a Bike+ in application mode. */
public final class Titan {
    public static final int VENDOR = 0x317e, PRODUCT = 0xa005, BAUD = 115200;
    public static final int SIZE = 256, INTERVAL_MS = 33, TIMEOUT_MS = 100;
    // Give a newly opened controller extra time to answer the first request only.
    public static final int IDENTIFY_TIMEOUT_MS = 500;
    public static final int LOGS = 0, POWER_FOLLOW = 1, CRASH_LOG = 2, IMMERSIVE = 3,
            FORMAT_V2 = 4, HOMING_V2 = 5, INPUT_64 = 7;

    private final byte[] features;
    public final String serial;
    public final int major, minor, bootMajor, bootMinor;
    /** Raw driver identifier, or -1 when the layout is unknown. */
    public final int motorDriverId;

    /** Identifies a rejected marker without exposing any of the controller's bytes. */
    public static final class InvalidReply extends IllegalArgumentException {
        public final String field;

        InvalidReply(String field) {
            super("Invalid Titan " + field);
            this.field = field;
        }
    }

    public Titan(byte[] response) {
        ByteBuffer b = ByteBuffer.wrap(response);
        if (response.length != SIZE) throw new InvalidReply("platform-length");
        if (b.getInt(0) != 0xdeadfeed) throw new InvalidReply("platform-header");
        if (b.getInt(4) != 0xdeadbeef) throw new InvalidReply("platform-family");
        if (b.getInt(50) == 0xf1fff0f3) throw new InvalidReply("alternate-platform");
        serial = new String(response, 8, 16, StandardCharsets.ISO_8859_1).trim();
        major = b.getShort(24);
        minor = b.getShort(26);
        bootMajor = b.getShort(28);
        bootMinor = b.getShort(30);
        if (is511()) {
            if (b.getInt(252) != 0xfeeddead) throw new InvalidReply("platform-trailer");
            int sum = 0;
            for (int i = 0; i < 251; i++) sum += response[i] & 255;
            if ((byte) sum != response[251]) throw new InvalidReply("platform-checksum");
        }
        motorDriverId = is511() ? response[48] & 255 : -1;
        features = major > 5 || (major == 5 && minor >= 5)
                ? Arrays.copyOfRange(response, 32, 48) : new byte[16];
    }

    public boolean is511() { return major == 5 && minor == 11; }

    // Never pair a checked identity with a different status layout (or vice versa).
    void checkStatusVersion(ByteBuffer status) {
        boolean status511 = status.getShort(12) == 5 && status.getShort(14) == 11;
        if (is511() != status511) throw new InvalidReply("status-version");
    }

    public String motorDriver() {
        switch (motorDriverId) {
            case 0: return "L6470";
            case 1: return "L9942";
            default: return "unknown";
        }
    }

    public boolean supports(int bit) {
        return bit >= 0 && bit < 128 && (features[bit / 8] & (1 << (bit % 8))) != 0;
    }

    public static byte[] identify() { return packet(0x0026); }
    public static byte[] poll() { return packet(0x5259); }

    // The two middle bytes are an ordered pair, not a computed checksum.
    static byte[] packet(int pair, byte... payload) {
        if (payload.length > 60) throw new IllegalArgumentException("Payload exceeds 60 bytes");
        byte[] data = new byte[4 + payload.length];
        data[0] = (byte) 0xf5;
        data[1] = (byte) (pair >>> 8);
        data[2] = (byte) pair;
        data[3] = (byte) 0xf6;
        System.arraycopy(payload, 0, data, 4, payload.length);
        return data;
    }
}
