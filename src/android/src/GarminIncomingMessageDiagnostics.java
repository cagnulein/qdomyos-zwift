package org.cagnulen.qdomyoszwift;

import java.util.Locale;

/**
 * Session-local diagnostic policy. Each fresh broadcast is delivered once, with
 * one representation. Never replay a message after a possibly asynchronous callback.
 */
final class GarminIncomingMessageDiagnostics {
    static final int MESSAGES_PER_MODE = 4;
    static final long MIN_MODE_TIME_MS = 3000;

    enum AppIdFormat { AS_RECEIVED, DASHED_LOWER, COMPACT_LOWER, DASHED_UPPER }
    enum Mode {
        LEGACY_LONG(true, AppIdFormat.AS_RECEIVED),
        ORIGINAL_PARCELABLE(false, AppIdFormat.AS_RECEIVED),
        LONG_DASHED_LOWER(true, AppIdFormat.DASHED_LOWER),
        PARCELABLE_DASHED_LOWER(false, AppIdFormat.DASHED_LOWER),
        LONG_COMPACT_LOWER(true, AppIdFormat.COMPACT_LOWER),
        PARCELABLE_COMPACT_LOWER(false, AppIdFormat.COMPACT_LOWER),
        LONG_DASHED_UPPER(true, AppIdFormat.DASHED_UPPER),
        PARCELABLE_DASHED_UPPER(false, AppIdFormat.DASHED_UPPER);

        final boolean convertDevice;
        final AppIdFormat appIdFormat;

        Mode(boolean convertDevice, AppIdFormat appIdFormat) {
            this.convertDevice = convertDevice;
            this.appIdFormat = appIdFormat;
        }
    }

    private int index;
    private int attemptsWithoutSuccess;
    private long anchorMs = -1;
    private long lastSuccessCount = -1;
    private boolean exhausted;
    private boolean failedAttempt;
    private boolean confirmed;

    Mode next(long successCount, long nowMs) {
        if (anchorMs < 0) {
            anchorMs = nowMs;
            lastSuccessCount = successCount;
            // A successful delivery before the first eligible message is not
            // evidence that an alternative representation is necessary.
        } else if (successCount != lastSuccessCount) {
            lastSuccessCount = successCount;
            attemptsWithoutSuccess = 0;
            anchorMs = nowMs;
            failedAttempt = false;
            confirmed = true;
        }

        if (!exhausted && (failedAttempt ||
                (attemptsWithoutSuccess >= MESSAGES_PER_MODE &&
                    nowMs - anchorMs >= MIN_MODE_TIME_MS))) {
            index++;
            if (index >= Mode.values().length) {
                index = 0;
                exhausted = true;
            }
            attemptsWithoutSuccess = 0;
            anchorMs = nowMs;
            failedAttempt = false;
            confirmed = false;
        }
        attemptsWithoutSuccess++;
        return Mode.values()[index];
    }

    // Only advance on the next fresh message; a receiver might have called
    // the listener before throwing, so do not retry the same broadcast.
    void receiverThrew() {
        failedAttempt = true;
    }

    boolean isExhausted() { return exhausted; }
    boolean isConfirmed() { return confirmed; }
    int attempts() { return attemptsWithoutSuccess; }

    static boolean sameAppId(String a, String b) {
        String left = compactId(a);
        String right = compactId(b);
        return left != null && left.equals(right);
    }

    private static String compactId(String appId) {
        if (appId == null) return null;
        String compact = appId.replace("-", "").toLowerCase(Locale.ROOT);
        return compact.matches("[0-9a-f]{32}") ? compact : null;
    }

    static String formatAppId(String appId, AppIdFormat format) {
        if (format == AppIdFormat.AS_RECEIVED) return appId;
        String compact = compactId(appId);
        if (compact == null) return appId;
        if (format == AppIdFormat.COMPACT_LOWER) return compact;
        String dashed = compact.substring(0, 8) + "-" + compact.substring(8, 12) + "-"
            + compact.substring(12, 16) + "-" + compact.substring(16, 20) + "-" + compact.substring(20);
        return format == AppIdFormat.DASHED_UPPER ? dashed.toUpperCase(Locale.ROOT) : dashed;
    }
}
