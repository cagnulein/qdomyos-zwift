package org.cagnulen.qdomyoszwift;

import android.content.Intent;
import android.os.Binder;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Parcel;
import android.os.RemoteException;
import org.afferfree.QzAfferFreeService;
import org.afferfree.client.AfferFree;
import org.afferfree.client.AfferFreeProviders;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.IMetricsListener;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import org.robolectric.android.controller.ServiceController;
import org.robolectric.shadows.ShadowSystemClock;
import java.time.Duration;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.function.BooleanSupplier;
import static org.junit.Assert.*;
import static org.robolectric.Shadows.shadowOf;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
public class PelotonClassicSharedProviderTest {
    private PelotonClassicSessionTest.Fake context;
    private ServiceController<QzAfferFreeService> controller;
    private QzAfferFreeService service;
    private IAfferFree api;

    @Before public void setup() {
        context = new PelotonClassicSessionTest.Fake();
        context.nativeAvailable = true;
        context.nativeLive = true;
        PelotonSensorHelper.setContext(context);
        shadowOf(RuntimeEnvironment.getApplication()).grantPermissions(AfferFreeProviders.QZ_READ_PERMISSION);
        controller = Robolectric.buildService(QzAfferFreeService.class).create();
        service = controller.get();
    }
    private IAfferFree bind() {
        IBinder binder = service.onBind(AfferFree.intent().setPackage(AfferFreeProviders.QZ_PACKAGE));
        assertNotNull(binder);
        // Force AIDL proxy/Parcel serialization rather than testing only Java method calls.
        IBinder bridge = new Binder() {
            @Override protected boolean onTransact(int code, Parcel data, Parcel reply, int flags) throws RemoteException {
                return binder.transact(code, data, reply, flags);
            }
        };
        return IAfferFree.Stub.asInterface(bridge);
    }
    private static void waitFor(BooleanSupplier condition) throws Exception {
        long end = System.nanoTime() + java.util.concurrent.TimeUnit.SECONDS.toNanos(10);
        while (!condition.getAsBoolean() && System.nanoTime() < end) Thread.sleep(10);
        assertTrue("Timed out waiting for shared provider", condition.getAsBoolean());
    }
    private Bundle latest() {
        try { return api.getLatest(); } catch (RemoteException e) { throw new AssertionError(e); }
    }
    private static class Listener extends IMetricsListener.Stub {
        final AtomicInteger readings = new AtomicInteger(), disconnected = new AtomicInteger();
        volatile Bundle last;
        @Override public void onMetrics(Bundle value) { last = value; readings.incrementAndGet(); }
        @Override public void onDisconnected() { disconnected.incrementAndGet(); }
    }
    @After public void close() throws Exception {
        controller.destroy();
        PelotonSensorHelper.shutdown();
        waitFor(() -> context.bindings.isEmpty());
    }
    @Test public void externalClientStartsReaderWithoutOpeningQzAndReceivesRealAidlSnapshots() throws Exception {
        api = bind();
        waitFor(() -> latest() != null);
        Bundle sample = latest();
        assertEquals(219.5, sample.getDouble(AfferFree.WATTS), 0);
        assertEquals(86, sample.getInt(AfferFree.RPM));
        assertEquals(31, sample.getInt(AfferFree.RESISTANCE));
        assertEquals("qz_native", sample.getString(AfferFree.SOURCE));
        sample.putDouble(AfferFree.WATTS, 999);
        assertEquals(219.5, latest().getDouble(AfferFree.WATTS), 0);
        assertNull(api.getConnectionError());
    }
    @Test public void multipleAppsAndQzShareOneReaderUntilLastBoundConsumerLeaves() throws Exception {
        PelotonSensorHelper.startSensorUpdates();
        waitFor(PelotonSensorHelper::isConnected);
        api = bind();
        IAfferFree second = bind();
        Listener first = new Listener(), remaining = new Listener();
        api.subscribe(first); second.subscribe(remaining);
        ShadowSystemClock.advanceBy(Duration.ofMillis(1)); context.stock.emit();
        waitFor(() -> first.readings.get() > 0 && remaining.readings.get() > 0);
        assertEquals(1, context.events.stream().filter(e -> e.startsWith("bind:")).count());
        api.unsubscribe(first);
        int before = first.readings.get(), secondBefore = remaining.readings.get();
        PelotonSensorHelper.shutdown();
        ShadowSystemClock.advanceBy(Duration.ofMillis(1)); context.stock.emit();
        waitFor(() -> remaining.readings.get() > secondBefore);
        assertEquals(before, first.readings.get());
        assertFalse(context.bindings.isEmpty());
        second.unsubscribe(remaining);
        assertNotNull(latest()); // Snapshot-only bound clients also keep the session alive.
        service.onUnbind(AfferFree.intent());
        controller.destroy(); // Android destroys a bind-only service after its final binding.
        waitFor(() -> context.bindings.isEmpty());
    }
    @Test public void staleReadingsAreClearedAndSubscribersGetDisconnect() throws Exception {
        api = bind(); waitFor(() -> latest() != null);
        Listener listener = new Listener(); api.subscribe(listener);
        ShadowSystemClock.advanceBy(Duration.ofMillis(1600));
        assertNull(latest());
        waitFor(() -> listener.disconnected.get() == 1);
        assertNotNull(api.getConnectionError());
    }
    @Test public void installedStandaloneTakesOverEvenBeforeFirstReading() throws Exception {
        context.nativeLive = false;
        api = bind();
        Listener first = new Listener(), second = new Listener(); api.subscribe(first); api.subscribe(second);
        context.installExternal();
        assertNull(latest());
        waitFor(() -> first.disconnected.get() == 1 && second.disconnected.get() == 1);
        waitFor(() -> context.bindings.isEmpty());
        assertNull(service.onBind(AfferFree.intent()));
        assertThrows(IllegalStateException.class, () -> api.subscribe(new Listener()));
    }
    @Test public void blockedStandalonePreventsPublicProviderFromClaimingBike() {
        context.installExternal(); context.permission = false;
        assertNull(service.onBind(AfferFree.intent()));
        assertTrue(context.events.isEmpty());
    }
    @Test public void allMotorAndCalibrationCommandsAreUnsupported() throws Exception {
        api = bind();
        assertThrows(UnsupportedOperationException.class, () -> api.setResistance(40));
        assertThrows(UnsupportedOperationException.class, () -> api.setTargetPower(200));
        assertThrows(UnsupportedOperationException.class, () -> api.stopTargetPower());
        assertThrows(UnsupportedOperationException.class, () -> api.setMotorPosition(1));
        assertThrows(UnsupportedOperationException.class, () -> api.homeMotor());
        assertThrows(UnsupportedOperationException.class, () -> api.calibrateBike());
        assertThrows(UnsupportedOperationException.class, () -> api.setSpeed(10));
        assertThrows(UnsupportedOperationException.class, () -> api.setIncline(10));
        assertThrows(UnsupportedOperationException.class, () -> api.stopBelt());
    }
    @Test public void binderCallsEnforceReadPermission() throws Exception {
        api = bind();
        shadowOf(RuntimeEnvironment.getApplication()).denyPermissions(AfferFreeProviders.QZ_READ_PERMISSION);
        assertThrows(SecurityException.class, () -> api.getLatest());
        assertThrows(SecurityException.class, () -> api.subscribe(new Listener()));
    }
    @Test public void usbOnlyAndUnrelatedActionsNeverReceiveInternalSerialReadings() {
        assertNull(service.onBind(AfferFree.usbIntent()));
        assertNull(service.onBind(new Intent("org.afferfree.client.IAfferFree")));
        assertTrue(context.events.isEmpty());
    }
    @Test public void sensorLossClearsSnapshotImmediatelyAndRecoveryKeepsSubscription() throws Exception {
        api = bind(); waitFor(() -> latest() != null);
        Listener listener = new Listener(); api.subscribe(listener);
        context.stock.error();
        assertNull(latest());
        waitFor(() -> listener.disconnected.get() == 1);
        context.stock.emit();
        waitFor(() -> listener.readings.get() > 0);
        assertNotNull(latest());
    }
    @Test public void failingSubscriberDoesNotInterruptRemainingApps() throws Exception {
        api = bind(); waitFor(() -> latest() != null);
        api.subscribe(new IMetricsListener.Stub() {
            @Override public void onMetrics(Bundle value) { throw new IllegalStateException("Client stopped"); }
            @Override public void onDisconnected() { throw new IllegalStateException("Client stopped"); }
        });
        Listener remaining = new Listener(); api.subscribe(remaining);
        context.stock.emit();
        waitFor(() -> remaining.readings.get() > 0);
        assertNotNull(latest());
    }
    @Test public void removingStandaloneAllowsRediscoveryAndANewSubscription() throws Exception {
        api = bind(); waitFor(() -> latest() != null);
        Listener old = new Listener(); api.subscribe(old);
        context.installExternal();
        waitFor(() -> old.disconnected.get() == 1);
        int oldReadings = old.readings.get();
        waitFor(() -> context.bindings.isEmpty());
        PelotonSensorHelper.setContext(context); // Recreate the fixture's application binding environment.
        shadowOf(context.getPackageManager()).removeResolveInfosForIntent(AfferFree.intent(), "org.afferfree");
        api = bind();
        waitFor(() -> latest() != null);
        Listener next = new Listener(); api.subscribe(next);
        context.stock.emit();
        waitFor(() -> next.readings.get() > 0);
        assertEquals(oldReadings, old.readings.get()); // Handoff removed the old subscription.
    }
}
