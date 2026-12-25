package org.cagnulen.qdomyoszwift;

import android.content.ComponentName;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.os.Binder;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Parcel;
import org.afferfree.QzClassicSensorService;
import org.afferfree.client.AfferFree;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.IMetricsListener;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.function.BooleanSupplier;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
public class PelotonClassicSessionTest {
    private Fake context;
    private static final String STOCK = "com.onepeloton.affernetservice";
    private static final String PRIVATE = "org.afferfree.QzClassicSensorService";

    static class Equipment extends IAfferFree.Stub {
        volatile IMetricsListener listener;
        volatile boolean online;
        volatile int subscriptions, releases;
        @Override public Bundle getLatest() { return online ? PelotonClassicSampleTest.reading() : null; }
        @Override public void subscribe(IMetricsListener next) { listener = next; subscriptions++; }
        @Override public void unsubscribe(IMetricsListener previous) { releases++; }
        @Override public String getConnectionError() { return online ? null : "Sensors offline"; }
        @Override public void setResistance(int n) { fail("Classic must never send a motor command"); }
        @Override public void setTargetPower(int n) { fail(); }
        @Override public void stopTargetPower() { fail(); }
        @Override public void setMotorPosition(int n) { fail(); }
        @Override public void homeMotor() { fail(); }
        @Override public void calibrateBike() { fail(); }
        @Override public void setSpeed(int n) { fail(); }
        @Override public void setIncline(int n) { fail(); }
        @Override public void stopBelt() { fail(); }
    }
    static class Stock extends Binder {
        final boolean live;
        IBinder callback;
        Stock(boolean live) { this.live = live; attachInterface(null, STOCK + ".IV1Interface"); }
        @Override protected boolean onTransact(int code, Parcel data, Parcel reply, int flags) throws android.os.RemoteException {
            assertTrue(code == 1 || code == 2);
            data.enforceInterface(STOCK + ".IV1Interface");
            IBinder callback = data.readStrongBinder();
            assertEquals("QDomyos-Zwift", data.readString());
            if (code == 1) { this.callback = callback; if (live) emit(); }
            else this.callback = null;
            reply.writeNoException();
            return true; // Silent fixtures still bind successfully.
        }
        void error() throws android.os.RemoteException {
            Parcel data = Parcel.obtain();
            try {
                data.writeInterfaceToken(STOCK + ".IV1Callback"); data.writeLong(1);
                callback.transact(2, data, null, IBinder.FLAG_ONEWAY);
            } finally { data.recycle(); }
        }
        void emit() throws android.os.RemoteException {
            if (callback == null) return;
                Parcel reading = Parcel.obtain();
                try {
                    reading.writeInterfaceToken(STOCK + ".IV1Callback");
                    reading.writeInt(1);
                    reading.writeLong(86); reading.writeLong(21950);
                    reading.writeLong(0); reading.writeLong(0);
                    reading.writeInt(31); reading.writeInt(0);
                    reading.writeString("V1"); reading.writeByteArray(new byte[0]); reading.writeString("");
                    for (int i = 0; i < 6; i++) reading.writeInt(0);
                    for (int i = 0; i < 5; i++) { reading.writeInt(0); reading.writeString(""); }
                    reading.writeIntArray(new int[15]);
                    reading.writeString(""); reading.writeInt(0);
                    for (int i = 0; i < 4; i++) reading.writeString("");
                    reading.writeFloat(0); reading.writeInt(0); reading.writeString(""); reading.writeString("");
                    for (int i = 0; i < 3; i++) reading.writeInt(0);
                    reading.writeFloat(0); reading.writeInt(0); reading.writeInt(0); reading.writeFloat(31);
                    reading.writeString(""); reading.writeInt(0); reading.writeInt(0); reading.writeString("V1");
                    reading.writeInt(0); reading.writeInt(0); reading.writeInt(0); reading.writeFloat(0);
                    for (int i = 0; i < 5; i++) reading.writeInt(0);
                    assertTrue(callback.transact(1, reading, null, IBinder.FLAG_ONEWAY));
                } finally { reading.recycle(); }
        }
    }
    static class Fake extends ContextWrapper {
        final Equipment equipment = new Equipment();
        final List<String> events = Collections.synchronizedList(new ArrayList<>());
        final Map<ServiceConnection, String> bindings = Collections.synchronizedMap(new HashMap<>());
        volatile boolean permission = true, nativeAvailable, nativeLive;
        volatile ServiceConnection external;
        volatile Stock stock;
        Fake() { super(RuntimeEnvironment.getApplication()); }
        @Override public Context getApplicationContext() { return this; }
        @Override public int checkSelfPermission(String name) {
            return permission ? PackageManager.PERMISSION_GRANTED : PackageManager.PERMISSION_DENIED;
        }
        @Override public boolean bindService(Intent intent, ServiceConnection client, int flags) {
            ComponentName name = intent.getComponent();
            String target = name.getPackageName().equals(STOCK) ? STOCK : name.getClassName();
            events.add("bind:" + target);
            bindings.put(client, target);
            if (target.equals(STOCK) && !nativeAvailable) return false;
            IBinder binder;
            if (target.equals(STOCK)) { stock = new Stock(nativeLive); binder = stock; }
            else if (target.equals(PRIVATE)) binder = new QzClassicSensorService().new Local();
            else { binder = equipment; external = client; }
            client.onServiceConnected(name, binder);
            return true;
        }
        @Override public void unbindService(ServiceConnection client) {
            String target = bindings.remove(client);
            assertNotNull("Every binding must be released once", target);
            events.add("unbind:" + target);
        }
        void installExternal() { PelotonClassicProvidersTest.install(this, "org.afferfree", AfferFree.ACTION_EQUIPMENT); }
    }
    private void start() { PelotonSensorHelper.setContext(context); PelotonSensorHelper.initialize(); PelotonSensorHelper.startSensorUpdates(); }
    private static void waitFor(BooleanSupplier condition) throws Exception {
        long end = System.nanoTime() + java.util.concurrent.TimeUnit.SECONDS.toNanos(10);
        while (!condition.getAsBoolean() && System.nanoTime() < end) Thread.sleep(10);
        assertTrue("Timed out waiting for reader state", condition.getAsBoolean());
    }
    @After public void close() throws Exception {
        PelotonSensorHelper.shutdown();
        if (context != null) waitFor(() -> context.bindings.isEmpty());
    }
    @Test public void missingNativeUsesPrivateReaderWithNoExtraApk() throws Exception {
        context = new Fake(); start();
        waitFor(() -> context.events.contains("bind:" + PRIVATE));
        assertFalse(PelotonSensorHelper.isConnected());
    }
    @Test public void workingNativeCallbacksPreservePowerCadenceAndResistanceWithoutFallback() throws Exception {
        context = new Fake(); context.nativeAvailable = true; context.nativeLive = true; start();
        waitFor(PelotonSensorHelper::isConnected);
        assertArrayEquals(new float[]{219.5f, 86, 31}, java.util.Arrays.copyOf(PelotonSensorHelper.getCurrentMetrics(), 3), 0);
        assertFalse(context.events.contains("bind:" + PRIVATE));
    }
    @Test public void successfulBinderWithoutTelemetryFallsBackAndReleasesNativeFirst() throws Exception {
        context = new Fake(); context.nativeAvailable = true; start();
        waitFor(() -> context.events.contains("bind:" + STOCK));
        Thread.sleep(100);
        org.robolectric.shadows.ShadowSystemClock.advanceBy(java.time.Duration.ofSeconds(6));
        waitFor(() -> context.events.contains("bind:" + PRIVATE));
        assertTrue(context.events.indexOf("unbind:" + STOCK) < context.events.indexOf("bind:" + PRIVATE));
    }
    @Test public void offlineStandaloneNeverOpensNativeOrPrivateReaderAndRecoversOnSameSubscription() throws Exception {
        context = new Fake(); context.installExternal(); start();
        waitFor(() -> context.equipment.subscriptions == 1);
        org.robolectric.shadows.ShadowSystemClock.advanceBy(java.time.Duration.ofSeconds(6));
        Thread.sleep(300);
        assertEquals(1, context.events.size());
        assertFalse(PelotonSensorHelper.isConnected());
        context.equipment.online = true;
        context.equipment.listener.onMetrics(PelotonClassicSampleTest.reading());
        waitFor(PelotonSensorHelper::isConnected);
        assertEquals(219.5f, PelotonSensorHelper.getCurrentMetrics()[0], 0);
        assertEquals(1, context.equipment.subscriptions);
        context.equipment.online = false;
        context.equipment.listener.onDisconnected();
        assertFalse(PelotonSensorHelper.isConnected());
    }
    @Test public void installingProviderDuringRideReleasesPrivateReaderBeforeSubscribing() throws Exception {
        context = new Fake(); start();
        waitFor(() -> context.events.contains("bind:" + PRIVATE));
        context.installExternal(); context.equipment.online = true;
        waitFor(PelotonSensorHelper::isConnected);
        assertTrue(context.events.indexOf("unbind:" + PRIVATE) < context.events.indexOf("bind:org.afferfree.Equipment"));
    }
    @Test public void missingReadPermissionNeverFallsThroughToHardwareReader() throws Exception {
        context = new Fake(); context.installExternal(); context.permission = false; start();
        Thread.sleep(500);
        assertTrue(context.events.isEmpty());
        context.permission = true;
        waitFor(() -> context.equipment.subscriptions == 1);
    }
    @Test public void nativeGapMinutesIntoRideDoesNotSwitchUntilFiveSecondsAfterLastGoodFrame() throws Exception {
        context = new Fake(); context.nativeAvailable = true; context.nativeLive = true; start();
        waitFor(PelotonSensorHelper::isConnected);
        Object owner = org.robolectric.util.ReflectionHelpers.getStaticField(PelotonSensorHelper.class, "instance");
        Object active = org.robolectric.util.ReflectionHelpers.getField(owner, "connection");
        org.robolectric.util.ReflectionHelpers.setField(active, "opened", android.os.SystemClock.elapsedRealtime() - 420000L);
        context.stock.emit(); context.stock.error();
        org.robolectric.shadows.ShadowSystemClock.advanceBy(java.time.Duration.ofSeconds(2));
        Thread.sleep(300);
        assertFalse(context.events.contains("bind:" + PRIVATE));
        assertNull(PelotonSensorHelper.getCurrentSnapshot());
        context.stock.emit();
        assertEquals(31, PelotonSensorHelper.getCurrentSnapshot()[2], 0);
        org.robolectric.shadows.ShadowSystemClock.advanceBy(java.time.Duration.ofMillis(501));
        assertNull(PelotonSensorHelper.getCurrentSnapshot());
        org.robolectric.shadows.ShadowSystemClock.advanceBy(java.time.Duration.ofSeconds(5));
        waitFor(() -> context.events.contains("bind:" + PRIVATE));
    }
    @Test public void callbacksRejectOldAndInvalidFramesWithoutPollingOrResubscribing() throws Exception {
        context = new Fake(); context.installExternal(); start();
        waitFor(() -> context.equipment.subscriptions == 1);
        Bundle value = PelotonClassicSampleTest.reading(); value.putLong(AfferFree.SEQUENCE, 2);
        context.equipment.listener.onMetrics(value);
        assertEquals(219.5, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        value.putDouble(AfferFree.WATTS, 123); value.putLong(AfferFree.SEQUENCE, 1);
        context.equipment.listener.onMetrics(value);
        assertEquals(219.5, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        value.putDouble(AfferFree.WATTS, 3000); value.putLong(AfferFree.SEQUENCE, 3);
        context.equipment.listener.onMetrics(value);
        assertEquals(219.5, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        value.putDouble(AfferFree.WATTS, 0); value.putInt(AfferFree.RPM, 0);
        context.equipment.listener.onMetrics(value);
        assertEquals(0, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        assertEquals(0, PelotonSensorHelper.getCurrentSnapshot()[1], 0);
        context.equipment.listener.onDisconnected();
        value.putLong(AfferFree.SEQUENCE, 4); value.putDouble(AfferFree.WATTS, 210);
        context.equipment.listener.onMetrics(value);
        assertEquals(210, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        Thread.sleep(300);
        assertEquals(1, context.equipment.subscriptions);
    }
    @Test public void sensorDataToMetricsServiceSwitchKeepsOneSubscription() throws Exception {
        context = new Fake(); context.installExternal(); start();
        waitFor(() -> context.equipment.subscriptions == 1);
        Bundle frame = PelotonClassicSampleTest.reading(); frame.putLong(AfferFree.SEQUENCE, 1);
        context.equipment.listener.onMetrics(frame);
        frame.putString(AfferFree.SOURCE, AfferFree.METRICS_SERVICE); frame.putLong(AfferFree.SEQUENCE, 2);
        frame.putDouble(AfferFree.WATTS, 210); context.equipment.listener.onMetrics(frame);
        assertEquals(210, PelotonSensorHelper.getCurrentSnapshot()[0], 0);
        assertEquals(1, context.equipment.subscriptions);
    }
    @Test @Config(manifest = Config.NONE, sdk = {21, 22, 23})
    public void olderAndroidSkipsReaderBeforeLoadingAsyncConnection() {
        context = new Fake(); start();
        assertFalse(PelotonSensorHelper.isInitialized());
        assertFalse(PelotonSensorHelper.isConnected()); assertTrue(context.events.isEmpty());
    }
    @Test public void deadBindingsAreRecreatedAndLateCallbacksCannotRestoreOldData() throws Exception {
        context = new Fake(); context.installExternal(); context.equipment.online = true; start();
        waitFor(PelotonSensorHelper::isConnected);
        IMetricsListener old = context.equipment.listener;
        context.equipment.online = false;
        context.external.onBindingDied(new ComponentName("org.afferfree", "org.afferfree.Equipment"));
        waitFor(() -> context.equipment.releases == 1);
        old.onMetrics(PelotonClassicSampleTest.reading());
        assertFalse(PelotonSensorHelper.isConnected());
        waitFor(() -> context.equipment.subscriptions == 2);
        PelotonSensorHelper.shutdown();
        old.onMetrics(PelotonClassicSampleTest.reading());
        assertFalse(PelotonSensorHelper.isConnected());
        assertArrayEquals(new float[4], PelotonSensorHelper.getCurrentMetrics(), 0);
    }
}
