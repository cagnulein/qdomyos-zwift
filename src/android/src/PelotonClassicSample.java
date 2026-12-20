package org.cagnulen.qdomyoszwift;

import android.os.Bundle;
import android.os.SystemClock;
import org.afferfree.client.AfferFree;

/** One complete reading; JNI never combines fields from different provider callbacks. */
public final class PelotonClassicSample {
    public final float watts, cadence, resistance;
    private static final java.util.concurrent.atomic.AtomicLong NATIVE_SEQUENCE = new java.util.concurrent.atomic.AtomicLong();
    private final long received, maxAge;
    private Bundle telemetry;

    public PelotonClassicSample(double watts, double cadence, double resistance, long received, long maxAge) {
        if (Double.isNaN(watts) || Double.isInfinite(watts) || watts < 0 || watts > 2000
                || Double.isNaN(cadence) || Double.isInfinite(cadence) || cadence < 0 || cadence > 199
                || Double.isNaN(resistance) || Double.isInfinite(resistance) || resistance < 0 || resistance > 100) {
            throw new IllegalArgumentException("Invalid Classic telemetry");
        }
        this.watts = (float) watts;
        this.cadence = (float) cadence;
        this.resistance = (float) resistance;
        this.received = received;
        this.maxAge = maxAge;
        telemetry = new Bundle();
        telemetry.putString(AfferFree.SOURCE, "qz_native");
        telemetry.putLong(AfferFree.SEQUENCE, NATIVE_SEQUENCE.incrementAndGet());
    }

    public static PelotonClassicSample from(Bundle data) {
        if (data == null || !AfferFree.BIKE.equals(data.getString(AfferFree.MACHINE))
                || !data.containsKey(AfferFree.WATTS) || !data.containsKey(AfferFree.RPM)
                || !data.containsKey(AfferFree.RESISTANCE) || !AfferFree.isFresh(data)) return null;
        String source = data.getString(AfferFree.SOURCE);
        if (!AfferFree.SENSOR_DATA.equals(source) && !AfferFree.USB.equals(source)
                && !"grupetto_native".equals(source) && !"qz_native".equals(source)) return null;
        if (!(data.get(AfferFree.WATTS) instanceof Double) || !(data.get(AfferFree.RPM) instanceof Integer)
                || !(data.get(AfferFree.RESISTANCE) instanceof Integer)) return null;
        PelotonClassicSample result = new PelotonClassicSample(data.getDouble(AfferFree.WATTS), data.getInt(AfferFree.RPM),
                data.getInt(AfferFree.RESISTANCE), data.getLong(AfferFree.RECEIVED_MS),
                AfferFree.SENSOR_DATA.equals(data.getString(AfferFree.SOURCE)) ? 1000 : 500);
        result.telemetry = new Bundle(data);
        return result;
    }

    public Bundle bundle() {
        Bundle result = new Bundle(telemetry);
        result.putString(AfferFree.MACHINE, AfferFree.BIKE);
        result.putLong(AfferFree.RECEIVED_MS, received);
        result.putDouble(AfferFree.WATTS, watts);
        result.putInt(AfferFree.RPM, (int) cadence);
        result.putInt(AfferFree.RESISTANCE, (int) resistance);
        return result;
    }

    public boolean fresh() {
        long age = SystemClock.elapsedRealtime() - received;
        return age >= 0 && age <= maxAge;
    }

    public float[] metrics() {
        if (!fresh()) return new float[4];
        // Preserve the Classic branch's Peloton speed estimate, in mph for the existing C++ conversion.
        double root = Math.sqrt(watts);
        float speed = watts < 0.1f ? 0 : (float) (watts < 26f
                ? 0.057 - 0.172 * root + 0.759 * watts - 0.079 * root * watts
                : -1.635 + 2.325 * root - 0.064 * watts + 0.001 * root * watts);
        return new float[]{watts, cadence, resistance, speed};
    }
}
