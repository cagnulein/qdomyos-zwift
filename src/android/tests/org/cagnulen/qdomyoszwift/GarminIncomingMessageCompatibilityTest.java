package org.cagnulen.qdomyoszwift;

import org.junit.Test;
import static org.junit.Assert.*;

public class GarminIncomingMessageCompatibilityTest {
    private static final GarminIncomingMessageCompatibility.Mode PARCELABLE =
        GarminIncomingMessageCompatibility.Mode.ORIGINAL_PARCELABLE;
    private static final GarminIncomingMessageCompatibility.Mode LONG =
        GarminIncomingMessageCompatibility.Mode.LEGACY_LONG;

    @Test public void mi9ReceivesAll71CallbacksWithOriginalParcelableFromFirstMessage() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        long successes = 0;
        // The real Mi 9 log had 71/71 successful synchronous callbacks once
        // the original representation was selected. No initial misses needed.
        for (int i = 0; i < 71; i++) {
            assertEquals(PARCELABLE, p.next(successes, i * 3500L));
            successes++;
        }
    }

    @Test public void workingLegacyPathOnOtherAndroidVersionsIsNotChanged() {
        for (int api : new int[]{21, 28, 29, 31, 33, 35, 37}) {
            GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(api);
            for (int i = 0; i < 71; i++)
                assertEquals(LONG, p.next(i, i * 1000L));
        }
    }

    @Test public void historicalParcelableExceptionFallsBackToLongOnNextFreshMessage() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        assertEquals(PARCELABLE, p.next(0, 0));
        p.receiverThrew(); // Historical malformed parcel / type exception.
        assertEquals(LONG, p.next(0, 1000));
        for (int i = 1; i <= 20; i++)
            assertEquals(LONG, p.next(i, 1000 + i * 1000L));
    }

    @Test public void legacySilentFailureFallsBackToParcelable() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(33);
        for (int i = 0; i < 4; i++) assertEquals(LONG, p.next(0, i * 1000L));
        assertEquals(PARCELABLE, p.next(0, 4000));
        assertEquals(PARCELABLE, p.next(1, 5000));
    }

    @Test public void parcelableSilentFailureFallsBackToLong() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        for (int i = 0; i < 4; i++) assertEquals(PARCELABLE, p.next(0, i * 1000L));
        assertEquals(LONG, p.next(0, 4000));
        assertEquals(LONG, p.next(1, 5000));
    }

    @Test public void callbackAfterReceiverExceptionPreventsUnnecessaryFallback() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        assertEquals(PARCELABLE, p.next(0, 0));
        p.receiverThrew();
        assertEquals(PARCELABLE, p.next(1, 1000));
    }

    @Test public void singleMalformedMessageDoesNotAbandonWorkingMode() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        assertEquals(PARCELABLE, p.next(0, 0));
        assertEquals(PARCELABLE, p.next(1, 1000));
        p.receiverThrew();
        assertEquals(PARCELABLE, p.next(1, 2000));
        assertEquals(PARCELABLE, p.next(2, 3000));
    }

    @Test public void burstAllowsTimeForAsynchronousCallback() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        for (int i = 0; i < 20; i++) assertEquals(PARCELABLE, p.next(0, i * 10L));
        assertEquals(PARCELABLE, p.next(1, 3000));
    }

    @Test public void bothFailRestoresPreferredWithoutOscillationUntilSuccess() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        for (int i = 0; i < 4; i++) assertEquals(PARCELABLE, p.next(0, i * 1000L));
        for (int i = 4; i < 8; i++) assertEquals(LONG, p.next(0, i * 1000L));
        for (int i = 8; i < 30; i++) assertEquals(PARCELABLE, p.next(0, i * 1000L));
        assertEquals(PARCELABLE, p.next(1, 30000)); // Recovery re-arms fallback.
        for (int i = 31; i < 34; i++) assertEquals(PARCELABLE, p.next(1, i * 1000L));
        assertEquals(LONG, p.next(1, 34000));
    }

    @Test public void bothFailRestoresLastWorkingInsteadOfColdStartDefault() {
        GarminIncomingMessageCompatibility p = new GarminIncomingMessageCompatibility(30);
        assertEquals(PARCELABLE, p.next(0, 0));
        p.receiverThrew();
        assertEquals(LONG, p.next(0, 1000));
        assertEquals(LONG, p.next(1, 2000)); // Legacy confirmed.
        for (int i = 3; i <= 5; i++) assertEquals(LONG, p.next(1, i * 1000L));
        for (int i = 6; i <= 9; i++) assertEquals(PARCELABLE, p.next(1, i * 1000L));
        assertEquals(LONG, p.next(1, 10000));
    }

    @Test public void sameApplicationIdentityDoesNotRequireRewritingTheId() {
        String observed = "FEEC867427954E03A2830B69A0A291E3";
        String registered = "feec8674-2795-4e03-a283-0b69a0a291e3";
        assertTrue(GarminIncomingMessageCompatibility.sameAppId(observed, registered));
        assertFalse(GarminIncomingMessageCompatibility.sameAppId(observed, "11111111111111111111111111111111"));
        assertFalse(GarminIncomingMessageCompatibility.sameAppId(null, registered));
        assertFalse(GarminIncomingMessageCompatibility.sameAppId("not-a-uuid", registered));
        assertFalse(GarminIncomingMessageCompatibility.sameAppId("gggggggggggggggggggggggggggggggg", "gggggggggggggggggggggggggggggggg"));
    }
}
