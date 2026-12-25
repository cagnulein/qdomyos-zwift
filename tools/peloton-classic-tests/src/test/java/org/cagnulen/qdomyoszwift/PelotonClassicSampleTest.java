package org.cagnulen.qdomyoszwift;

import android.os.Bundle;
import android.os.SystemClock;
import org.afferfree.client.AfferFree;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
public class PelotonClassicSampleTest {
    static Bundle reading() {
        Bundle value = new Bundle();
        value.putString(AfferFree.MACHINE, AfferFree.BIKE);
        value.putString(AfferFree.SOURCE, AfferFree.SENSOR_DATA);
        value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime());
        value.putDouble(AfferFree.WATTS, 219.5);
        value.putInt(AfferFree.RPM, 86);
        value.putInt(AfferFree.RESISTANCE, 31);
        return value;
    }
    @Test public void metricsServiceKeepsItsOwnFreshnessAndRealZero() {
        Bundle value = reading(); value.putString(AfferFree.SOURCE, AfferFree.METRICS_SERVICE);
        value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime() - 2500);
        PelotonClassicSample sample = PelotonClassicSample.from(value); assertNotNull(sample); assertTrue(sample.fresh());
        value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime() - 2501);
        assertNull(PelotonClassicSample.from(value));
        value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime());
        value.putDouble(AfferFree.WATTS, 0); value.putInt(AfferFree.RPM, 0);
        assertEquals(0, PelotonClassicSample.from(value).metrics()[0], 0);
    }
    @Test public void newUpstreamMachineDiagnosticsDoNotWidenClassicIntake() {
        Bundle value = reading();
        value.putString(AfferFree.SOURCE, AfferFree.AURORA_STOCK);
        assertTrue(AfferFree.isFresh(value));
        assertNull("Aurora telemetry is not a Classic bike source", PelotonClassicSample.from(value));
        for (String machine : new String[]{AfferFree.TREAD_PLUS, AfferFree.FLATIRON, AfferFree.BIKE_PLUS, AfferFree.TREAD}) {
            value = reading(); value.putString(AfferFree.MACHINE, machine);
            assertNull(machine, PelotonClassicSample.from(value));
        }
        value = reading(); value.putInt(AfferFree.MOTOR_DRIVER_ID, 4); value.putInt(AfferFree.LOAD_CELL_ID, 2);
        assertArrayEquals(new float[]{219.5f, 86, 31}, firstThree(PelotonClassicSample.from(value).metrics()), 0);
    }
    @Test public void allFieldsComeFromOneSnapshotAndZeroIsValid() {
        assertArrayEquals(new float[]{219.5f, 86, 31}, firstThree(PelotonClassicSample.from(reading()).metrics()), 0);
        Bundle zero = reading();
        zero.putDouble(AfferFree.WATTS, 0); zero.putInt(AfferFree.RPM, 0);
        assertNotNull(PelotonClassicSample.from(zero));
        assertEquals(0, PelotonClassicSample.from(zero).metrics()[3], 0);
    }
    private float[] firstThree(float[] metrics) { return java.util.Arrays.copyOf(metrics, 3); }
    @Test public void missingFieldsWrongTypesAndOtherMachinesAreNotZeroReadings() {
        for (String key : new String[]{AfferFree.WATTS, AfferFree.RPM, AfferFree.RESISTANCE, AfferFree.RECEIVED_MS}) {
            Bundle value = reading(); value.remove(key); assertNull(key, PelotonClassicSample.from(value));
        }
        Bundle value = reading(); value.putString(AfferFree.WATTS, "219.5");
        assertNull(PelotonClassicSample.from(value));
        value = reading(); value.putString(AfferFree.MACHINE, AfferFree.BIKE_PLUS);
        assertNull(PelotonClassicSample.from(value));
        value = reading(); value.putString(AfferFree.SOURCE, "demo");
        assertNull(PelotonClassicSample.from(value));
    }
    @Test public void ageIsCheckedAtPointOfUseAndNativeAndUsbUseShorterLimit() {
        Bundle value = reading();
        value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime() - 750);
        assertNotNull(PelotonClassicSample.from(value));
        value.putString(AfferFree.SOURCE, AfferFree.USB); assertNull(PelotonClassicSample.from(value));
        value.putString(AfferFree.SOURCE, "grupetto_native"); assertNull(PelotonClassicSample.from(value));
        value = reading(); value.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime() + 1);
        assertNull(PelotonClassicSample.from(value));
        PelotonClassicSample old = new PelotonClassicSample(100, 50, 25, SystemClock.elapsedRealtime() - 1001, 1000);
        assertFalse(old.fresh()); assertArrayEquals(new float[4], old.metrics(), 0);
    }
    @Test public void invalidRangesAndNanNeverReachQt() {
        assertThrows(IllegalArgumentException.class, () -> new PelotonClassicSample(Double.NaN, 0, 0, 0, 1000));
        assertThrows(IllegalArgumentException.class, () -> new PelotonClassicSample(0, Double.POSITIVE_INFINITY, 0, 0, 1000));
        assertThrows(IllegalArgumentException.class, () -> new PelotonClassicSample(0, 200, 0, 0, 1000));
        assertThrows(IllegalArgumentException.class, () -> new PelotonClassicSample(0, 0, 101, 0, 1000));
    }
    @Test public void sharingRetainsZeroMeasurementsOptionalAdcAndOriginalTimestamp() {
        Bundle value = reading();
        value.putDouble(AfferFree.WATTS, 0); value.putInt(AfferFree.RPM, 0); value.putInt(AfferFree.ADC, 654);
        value.putLong(AfferFree.SEQUENCE, 7);
        Bundle shared = PelotonClassicSample.from(value).bundle();
        assertEquals(0, shared.getDouble(AfferFree.WATTS), 0);
        assertEquals(654, shared.getInt(AfferFree.ADC));
        assertEquals(7, shared.getLong(AfferFree.SEQUENCE));
        assertEquals(value.getLong(AfferFree.RECEIVED_MS), shared.getLong(AfferFree.RECEIVED_MS));
    }
}
