package org.cagnulen.qdomyoszwift;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

public class GrpcFanLevelTest {

    @Test
    public void supportedLevelsAreKeptAsIs() {
        // 0 OFF, 1 LOW, 2 MEDIUM, 3 HIGH, 4 AUTO
        for (int level = 0; level <= 4; level++) {
            assertEquals(level, GrpcFanLevel.effective(level));
        }
    }

    @Test
    public void unsupportedLevelsFallBackToOffLikeTheGrpcMapping() {
        // Minus on the fan tile at 0 sends uint8 255, and the gRPC mapping sends OFF for it
        assertEquals(GrpcFanLevel.OFF, GrpcFanLevel.effective(255));
        assertEquals(GrpcFanLevel.OFF, GrpcFanLevel.effective(5));
        assertEquals(GrpcFanLevel.OFF, GrpcFanLevel.effective(-1));
    }
}
