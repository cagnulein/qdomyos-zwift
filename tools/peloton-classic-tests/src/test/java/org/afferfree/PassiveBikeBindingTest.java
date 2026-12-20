package org.afferfree;

import android.content.ComponentName;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Binder;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
public class PassiveBikeBindingTest {
    private static class Fake extends ContextWrapper {
        int binds, releases, stops;
        boolean denied;
        Fake() { super(null); }
        @Override public boolean bindService(Intent intent, ServiceConnection client, int flags) {
            binds++;
            assertEquals("com.onepeloton.affernetservice", intent.getComponent().getPackageName());
            if (denied) throw new SecurityException();
            client.onServiceConnected(intent.getComponent(), new Binder()); return true;
        }
        @Override public void unbindService(ServiceConnection client) { releases++; }
        @Override public boolean stopService(Intent intent) { stops++; return true; }
    }
    @Test public void twoMissesReleasePassiveBindingBeforeOneStopAndSuccessResetsMisses() {
        Fake context = new Fake(); PassiveBikeBinding passive = new PassiveBikeBinding(context);
        assertTrue(passive.bind()); assertFalse(passive.missedReading());
        passive.receivedReading(); assertFalse(passive.missedReading());
        assertTrue(passive.missedReading()); assertEquals(1, context.releases); assertEquals(1, context.stops);
        assertFalse(passive.missedReading()); passive.close(); assertEquals(1, context.stops);
    }
    @Test public void deniedStockAccessDoesNotStopSensorDataOrForceStopAnotherApp() {
        Fake context = new Fake(); context.denied = true;
        try (PassiveBikeBinding passive = new PassiveBikeBinding(context)) {
            assertFalse(passive.bind()); assertFalse(passive.missedReading());
        }
        assertEquals(0, context.stops);
    }
}
