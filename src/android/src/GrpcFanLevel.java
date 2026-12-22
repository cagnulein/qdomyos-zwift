package org.cagnulen.qdomyoszwift;

/**
 * Fan levels used by the iFIT gRPC FanStateService:
 * 0 OFF, 1 LOW, 2 MEDIUM, 3 HIGH, 4 AUTO.
 */
final class GrpcFanLevel {
    static final int OFF = 0;
    static final int AUTO = 4;

    private GrpcFanLevel() {}

    /** Level actually sent to iFIT for a requested level: anything outside 0-4 is sent as OFF. */
    static int effective(int requested) {
        return (requested >= OFF && requested <= AUTO) ? requested : OFF;
    }
}
