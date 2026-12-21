package org.afferfree;

import android.content.*;
import android.content.pm.ServiceInfo;
import android.os.*;
import org.afferfree.client.AfferFree;
import org.junit.*;
import org.junit.runner.RunWith;
import org.robolectric.*;
import org.robolectric.annotation.*;
import org.robolectric.android.controller.ServiceController;
import org.robolectric.shadows.ShadowBuild;
import org.robolectric.util.ReflectionHelpers;
import java.util.function.BooleanSupplier;
import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
@LooperMode(LooperMode.Mode.LEGACY)
public class QzClassicSensorServiceTest {
    private ServiceController<QzClassicSensorService> controller;
    private QzClassicSensorService.Local reader;
    private WorkerContext context;
    private static class WorkerContext extends SensorDataTest.Fake {
        int stockBinds, stockReleases, stops;
        WorkerContext previous;
        WorkerContext(SensorDataTest.Mode mode) { super(mode); }
        @Override public Context getApplicationContext() { return this; }
        @Override public boolean bindService(Intent intent, ServiceConnection client, int flags) {
            if (intent.getComponent().getPackageName().equals("com.onepeloton.affernetservice")) {
                stockBinds++; client.onServiceConnected(intent.getComponent(), new Binder()); return true;
            }
            if (previous != null) assertEquals("Old reader must unbind before replacement binds", previous.bindings, previous.releases);
            return super.bindService(intent, client, flags);
        }
        @Override public void unbindService(ServiceConnection client) {
            if (client instanceof PassiveBikeBinding) stockReleases++;
            else super.unbindService(client);
        }
        @Override public boolean stopService(Intent intent) { stops++; return true; }
    }
    private void start(SensorDataTest.Mode mode) { start(mode, null); }
    private void start(SensorDataTest.Mode mode, WorkerContext previous) {
        ShadowBuild.setModel("PLTN-RB1VO-2");
        context = new WorkerContext(mode);
        context.previous = previous;
        ServiceInfo info = new ServiceInfo();
        info.packageName = "com.peloton.service.SensorData"; info.name = "com.peloton.sensor.SensorService";
        info.exported = true; info.enabled = true;
        android.content.pm.ResolveInfo resolved = new android.content.pm.ResolveInfo(); resolved.serviceInfo = info;
        shadowOf(context.getPackageManager()).addResolveInfoForIntent(SensorDataLink.intent(), resolved);
        controller = Robolectric.buildService(QzClassicSensorService.class);
        ReflectionHelpers.setField(controller.get(), "mBase", context);
        controller.create();
        reader = (QzClassicSensorService.Local) controller.get().onBind(new Intent());
    }
    private void waitFor(BooleanSupplier condition) throws Exception {
        long end = System.nanoTime() + java.util.concurrent.TimeUnit.SECONDS.toNanos(12);
        while (!condition.getAsBoolean() && System.nanoTime() < end) {
            org.robolectric.shadows.ShadowLooper.runUiThreadTasks(); Thread.sleep(10);
        }
        assertTrue("Actual worker did not reach expected state", condition.getAsBoolean());
    }
    @After public void close() throws Exception { if (controller != null) { controller.destroy(); waitFor(() -> context.releases == context.bindings); } }
    @Test public void replacementWaitsForDestroyedWorkersApplicationBindingToRelease() throws Exception {
        start(SensorDataTest.Mode.GOOD);
        waitFor(() -> reader.getLatest() != null);
        WorkerContext old = context;
        controller.destroy();
        start(SensorDataTest.Mode.GOOD, old);
        waitFor(() -> reader.getLatest() != null);
        assertEquals(old.bindings, old.releases);
    }
    @Test public void actualWorkerRecoversOneLostAdcOnSameBindingAndDoesNotStopAffernet() throws Exception {
        start(SensorDataTest.Mode.ONCE_BAD_ADC);
        waitFor(() -> context.commands.size() >= 12 && reader.getLatest() != null);
        assertEquals(1, context.bindings); assertEquals(0, context.stops);
        assertEquals(219.5, reader.getLatest().getDouble(AfferFree.WATTS), 0);
    }
    @Test public void actualWorkerRejectsOutOfRangeFrameAndRecoversWithoutRebinding() throws Exception {
        start(SensorDataTest.Mode.ONCE_RANGE);
        waitFor(() -> context.commands.size() >= 12 && reader.getLatest() != null);
        assertEquals(1, context.bindings); assertEquals(0, context.stops);
        assertEquals(31, reader.getLatest().getInt(AfferFree.RESISTANCE));
    }
    @Test public void twoActualPollLossesReleasePassiveBindingAndRequestOnlyOneStop() throws Exception {
        start(SensorDataTest.Mode.GOOD);
        waitFor(() -> reader.getLatest() != null);
        context.mode = SensorDataTest.Mode.TWO_LOSSES;
        waitFor(() -> context.stops == 1);
        assertEquals(1, context.stockReleases);
        context.mode = SensorDataTest.Mode.GOOD;
        waitFor(() -> reader.getLatest() != null && context.bindings >= 2);
        assertEquals(1, context.stops);
    }
}
