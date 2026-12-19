package org.cagnulen.qdomyoszwift;

import org.junit.Test;
import static org.junit.Assert.*;

public class GarminIncomingMessageDiagnosticsTest {
    @Test public void visitsEveryModeThenRestoresLegacyWithoutReplaying() {
        GarminIncomingMessageDiagnostics p = new GarminIncomingMessageDiagnostics();
        long t = 0;
        for (GarminIncomingMessageDiagnostics.Mode mode : GarminIncomingMessageDiagnostics.Mode.values()) {
            for (int n = 0; n < 4; n++, t += 1100) {
                assertEquals(mode, p.next(0, t));
                assertFalse(p.isExhausted());
            }
        }
        assertEquals(GarminIncomingMessageDiagnostics.Mode.LEGACY_LONG, p.next(0, t));
        assertTrue(p.isExhausted());
        assertEquals(GarminIncomingMessageDiagnostics.Mode.LEGACY_LONG, p.next(0, t + 6000));
    }

    @Test public void waitsForAsynchronousSuccessAndKeepsWorkingMode() {
        GarminIncomingMessageDiagnostics p = new GarminIncomingMessageDiagnostics();
        for (int n = 0; n < 4; n++) p.next(0, n * 1100L);
        assertEquals(GarminIncomingMessageDiagnostics.Mode.ORIGINAL_PARCELABLE, p.next(0, 4400));
        for (int n = 1; n <= 20; n++) {
            assertEquals(GarminIncomingMessageDiagnostics.Mode.ORIGINAL_PARCELABLE, p.next(n, 4400 + n * 1100L));
            assertTrue(p.isConfirmed());
        }
    }

    @Test public void healthyLegacyPathNeverChanges() {
        GarminIncomingMessageDiagnostics p = new GarminIncomingMessageDiagnostics();
        for (int n = 0; n < 20; n++)
            assertEquals(GarminIncomingMessageDiagnostics.Mode.LEGACY_LONG, p.next(n, n * 1100L));
    }

    @Test public void receiverExceptionAdvancesOnlyOnNextMessage() {
        GarminIncomingMessageDiagnostics p = new GarminIncomingMessageDiagnostics();
        assertEquals(GarminIncomingMessageDiagnostics.Mode.LEGACY_LONG, p.next(0, 0));
        p.receiverThrew();
        assertEquals(GarminIncomingMessageDiagnostics.Mode.ORIGINAL_PARCELABLE, p.next(0, 100));
        p.receiverThrew();
        assertEquals(GarminIncomingMessageDiagnostics.Mode.ORIGINAL_PARCELABLE, p.next(1, 200));
    }

    @Test public void burstDoesNotPrematurelyAdvance() {
        GarminIncomingMessageDiagnostics p = new GarminIncomingMessageDiagnostics();
        for (int n = 0; n < 20; n++)
            assertEquals(GarminIncomingMessageDiagnostics.Mode.LEGACY_LONG, p.next(0, n * 10L));
        assertEquals(GarminIncomingMessageDiagnostics.Mode.ORIGINAL_PARCELABLE, p.next(0, 3100));
    }

    @Test public void formatsOnlyEquivalentApplicationIds() {
        String original = "FEEC867427954E03A2830B69A0A291E3";
        String canonical = "feec8674-2795-4e03-a283-0b69a0a291e3";
        assertTrue(GarminIncomingMessageDiagnostics.sameAppId(original, canonical));
        assertFalse(GarminIncomingMessageDiagnostics.sameAppId(original, "11111111111111111111111111111111"));
        assertFalse(GarminIncomingMessageDiagnostics.sameAppId(null, canonical));
        assertEquals(canonical, GarminIncomingMessageDiagnostics.formatAppId(original,
            GarminIncomingMessageDiagnostics.AppIdFormat.DASHED_LOWER));
        assertEquals("feec867427954e03a2830b69a0a291e3", GarminIncomingMessageDiagnostics.formatAppId(original,
            GarminIncomingMessageDiagnostics.AppIdFormat.COMPACT_LOWER));
        assertEquals("FEEC8674-2795-4E03-A283-0B69A0A291E3", GarminIncomingMessageDiagnostics.formatAppId(original,
            GarminIncomingMessageDiagnostics.AppIdFormat.DASHED_UPPER));
    }
}
