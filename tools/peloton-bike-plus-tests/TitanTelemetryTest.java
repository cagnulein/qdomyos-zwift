package org.afferfree.protocol;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.util.Arrays;

public final class TitanTelemetryTest {
    private static void require(boolean passed, String message) {
        if (!passed) throw new AssertionError(message);
    }

    private static BikeStatus replay(Titan titan, int cadence, int watts, int resistance) throws IOException {
        byte[] response = new byte[Titan.SIZE];
        ByteBuffer frame = ByteBuffer.wrap(response);
        frame.putInt(0, BikeStatus.HEADER).putInt(32, cadence).putInt(36, resistance)
                .putInt(68, watts * 100).putInt(252, BikeStatus.TRAILER);
        try (Transport mocked = new Transport() {
            int offset;
            @Override public void write(byte[] request) {
                require(Arrays.equals(request, Titan.poll()), "Expected a status request");
            }
            @Override public int read(byte[] part, int timeoutMs) {
                int count = Math.min(37, response.length - offset);
                System.arraycopy(response, offset, part, 0, count);
                offset += count;
                return count;
            }
            @Override public void close() {}
        }) {
            return new BikeStatus(Exchange.request(mocked, Titan.poll(), Titan.SIZE, Titan.TIMEOUT_MS,
                    System::nanoTime), titan);
        }
    }

    public static void main(String[] args) throws IOException {
        byte[] identity = new byte[Titan.SIZE];
        ByteBuffer.wrap(identity).putInt(0, 0xdeadfeed).putInt(4, 0xdeadbeef);
        Titan titan = new Titan(identity);
        BikeStatus metric = replay(titan, 86, 210, 31);
        require(metric.rpm == 86 && metric.watts() == 210 && metric.resistance == 31,
                "Fragmented status must preserve units and actual resistance");
        metric = replay(titan, 0, 0, 31);
        require(metric.rpm == 0 && metric.watts() == 0 && metric.resistance == 31,
                "A stationary bike must produce a valid zero sample");
        try {
            new BikeStatus(new byte[Titan.SIZE], titan);
            throw new AssertionError("Invalid status must be rejected");
        } catch (Titan.InvalidReply expected) {
            require("status-header".equals(expected.field), "Expected status header rejection");
        }
        System.out.println("Titan telemetry replay passed");
    }
}
