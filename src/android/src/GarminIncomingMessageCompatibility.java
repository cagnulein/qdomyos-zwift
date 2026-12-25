package org.cagnulen.qdomyoszwift;

import java.util.Locale;

/**
 * Connect IQ has historically accepted different representations of the remote
 * device. Preserve the preferred path for a working session, and try the other
 * representation only on fresh incoming broadcasts when delivery stalls.
 */
final class GarminIncomingMessageCompatibility {
    enum Mode { ORIGINAL_PARCELABLE, LEGACY_LONG }

    private static final int MESSAGES_WITHOUT_CALLBACK = 4;
    private static final long MIN_WAIT_MS = 3000;

    static Mode preferredMode(int androidApi) {
        // Connect IQ 2.4.0: verified on Android 11 (Mi 9). Keep the
        // historical Long-first behavior on other, unverified Android APIs.
        return androidApi == 30 ? Mode.ORIGINAL_PARCELABLE : Mode.LEGACY_LONG;
    }

    private final Mode preferred;
    private Mode mode;
    private Mode lastWorking;
    private long observedSuccesses = -1;
    private long windowStartMs;
    private int attempts;
    private boolean alternateTried;
    private boolean exhausted;
    private boolean receiverFailed;

    GarminIncomingMessageCompatibility(int androidApi) {
        preferred = preferredMode(androidApi);
        mode = preferred;
    }

    Mode next(long successfulCallbacks, long nowMs) {
        if (observedSuccesses == -1) {
            observedSuccesses = successfulCallbacks;
            windowStartMs = nowMs;
        } else if (successfulCallbacks != observedSuccesses) {
            // Callbacks may be asynchronous. Give fresh broadcasts time to
            // arrive before attributing a lack of delivery to the current mode.
            observedSuccesses = successfulCallbacks;
            lastWorking = mode;
            resetWindow(nowMs);
            alternateTried = false;
            exhausted = false;
        }

        boolean stalled = attempts >= MESSAGES_WITHOUT_CALLBACK
            && nowMs - windowStartMs >= MIN_WAIT_MS;
        if (!exhausted && (stalled || (receiverFailed && mode != lastWorking))) {
            if (!alternateTried) {
                mode = mode == Mode.ORIGINAL_PARCELABLE ? Mode.LEGACY_LONG : Mode.ORIGINAL_PARCELABLE;
                alternateTried = true;
            } else {
                // Both paths failed in this episode. Avoid oscillation, return
                // to the last known working path (or the default on cold start).
                mode = lastWorking != null ? lastWorking : preferred;
                exhausted = true;
            }
            resetWindow(nowMs);
        }
        attempts++;
        return mode;
    }

    // Never replay the current broadcast. A receiver could have emitted a
    // callback before throwing; next() will observe that success before switching.
    void receiverThrew() {
        receiverFailed = true;
    }

    private void resetWindow(long nowMs) {
        attempts = 0;
        windowStartMs = nowMs;
        receiverFailed = false;
    }

    static boolean sameAppId(String left, String right) {
        if (left == null || right == null) return false;
        String a = left.replace("-", "").toLowerCase(Locale.ROOT);
        String b = right.replace("-", "").toLowerCase(Locale.ROOT);
        if (a.length() != 32 || !a.equals(b)) return false;
        for (int i = 0; i < a.length(); i++) {
            if ("0123456789abcdef".indexOf(a.charAt(i)) < 0) return false;
        }
        return true;
    }
}
