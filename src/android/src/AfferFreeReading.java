package org.cagnulen.qdomyoszwift;

final class AfferFreeReading {
    static boolean fresh(long now, long timestamp, long maxAge) {
        return timestamp >= 0 && timestamp <= now && now - timestamp <= maxAge;
    }

    static boolean timedOut(long now, long started, long lastValid, long timeout) {
        long since = lastValid == 0 ? started : lastValid;
        return now >= since && now - since >= timeout;
    }

    static boolean valid(double watts, int cadence, int resistance) {
        return watts >= 0 && watts <= 2500 && cadence >= 0 && cadence <= 250 &&
                resistance >= 0 && resistance <= 100;
    }
}
