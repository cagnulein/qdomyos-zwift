package org.cagnulen.qdomyoszwift;
import android.content.*;
import android.os.*;
import android.os.Process;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.afferfree.client.AfferFree;
import org.junit.*;
import org.junit.runner.RunWith;
import qz.classic.fixture.IProbe;
import java.util.*;
import java.util.concurrent.*;
import static org.junit.Assert.*;

@RunWith(AndroidJUnit4.class)
public class ClassicProcessTest {
    private final Context app = InstrumentationRegistry.getInstrumentation().getTargetContext();
    private final List<ServiceConnection> bindings = new ArrayList<>();
    private IProbe a, b, sensor;
    private interface Condition { boolean ready() throws Exception; }
    private void waitFor(Condition c) throws Exception {
        long end = SystemClock.elapsedRealtime() + 15000;
        while (!c.ready() && SystemClock.elapsedRealtime() < end) Thread.sleep(25);
        boolean ready = c.ready();
        if (!ready) android.util.Log.e("ClassicProcessTest", diagnostics());
        assertTrue("Timed out waiting for real Binder/worker state: " + (ready ? "" : diagnostics()), ready);
    }
    private String diagnostics() {
        StringBuilder text = new StringBuilder();
        try {
            text.append(" sensor=").append(sensor == null ? null : sensor.command(0));
            text.append(" clientA=").append(a == null ? null : a.command(0));
            text.append(" clientB=").append(b == null ? null : b.command(0));
            PelotonClassicProviders.Target owner = PelotonClassicProviders.find(app);
            text.append(" owner=").append(owner == null ? null : owner.key());
            android.content.pm.ApplicationInfo info = app.getPackageManager().getApplicationInfo("org.afferfree", 0);
            text.append(" standaloneAppEnabled=").append(info.enabled);
            text.append(" stopped=").append((info.flags & android.content.pm.ApplicationInfo.FLAG_STOPPED) != 0);
        } catch (Exception failure) { text.append(" diagnosticsError=").append(failure); }
        return text.toString();
    }
    private IProbe bind(String pkg, String cls, String action) throws Exception {
        CompletableFuture<IBinder> ready = new CompletableFuture<>();
        ServiceConnection c = new ServiceConnection() {
            public void onServiceConnected(ComponentName n, IBinder b) { ready.complete(b); }
            public void onServiceDisconnected(ComponentName n) { }
        };
        assertTrue(app.bindService(new Intent(action).setComponent(new ComponentName(pkg, cls)), c, Context.BIND_AUTO_CREATE));
        bindings.add(c); return IProbe.Stub.asInterface(ready.get(10, TimeUnit.SECONDS));
    }
    private void standalone(boolean enabled) throws Exception {
        String command = "pm " + (enabled ? "enable " : "disable ") + "org.afferfree/qz.classic.fixture.StandaloneService";
        java.io.ByteArrayOutputStream output = new java.io.ByteArrayOutputStream();
        try (ParcelFileDescriptor fd = InstrumentationRegistry.getInstrumentation().getUiAutomation().executeShellCommand(command);
             java.io.FileInputStream input = new java.io.FileInputStream(fd.getFileDescriptor())) {
            byte[] data = new byte[1024]; int count;
            while ((count = input.read(data)) >= 0) output.write(data, 0, count);
        }
        String result = output.toString("UTF-8");
        android.util.Log.i("ClassicProcessTest", command + " => " + result);
        assertTrue("PackageManager command did not succeed: " + result,
                result.contains("new state: " + (enabled ? "enabled" : "disabled")));
        ComponentName name = new ComponentName("org.afferfree", "qz.classic.fixture.StandaloneService");
        int expected = enabled ? android.content.pm.PackageManager.COMPONENT_ENABLED_STATE_ENABLED
                : android.content.pm.PackageManager.COMPONENT_ENABLED_STATE_DISABLED;
        assertEquals("Effective component override after shell command", expected,
                app.getPackageManager().getComponentEnabledSetting(name));
        android.content.pm.ResolveInfo resolved = app.getPackageManager().resolveService(AfferFree.intent(), 0);
        android.util.Log.i("ClassicProcessTest", "Standalone resolved=" + resolved + diagnostics());
        if (enabled) assertNotNull("Enabled standalone must be discoverable before handoff: " + diagnostics(), resolved);
        else assertNull("Disabled standalone must not be discoverable", resolved);
    }
    @Before public void setup() throws Exception {
        // Simulate only the Classic model gate in this instrumentation process. No production bypass exists.
        java.lang.reflect.Field model = Build.class.getDeclaredField("MODEL"); model.setAccessible(true); model.set(null, "PLTN-RB1VO-2");
        assertEquals("PLTN-RB1VO-2", Build.MODEL);
        standalone(false);
        sensor = bind("com.peloton.service.SensorData", "com.peloton.sensor.ControlService", "qz.classic.CONTROL");
        waitFor(() -> sensor.command(0).getInt("sessions") == 0);
        sensor.command(1);
        a = bind("qz.classic.client.a", "qz.classic.fixture.ProbeService", "qz.classic.PROBE");
        b = bind("qz.classic.client.b", "qz.classic.fixture.ProbeService", "qz.classic.PROBE");
        assertNotEquals(Process.myPid(), a.command(0).getInt("pid"));
        assertNotEquals(a.command(0).getInt("pid"), b.command(0).getInt("pid"));
        assertNotEquals(a.command(0).getInt("uid"), b.command(0).getInt("uid"));
        PelotonSensorHelper.setContext(app);
    }
    @After public void cleanup() throws Exception {
        if (a != null) a.command(2); if (b != null) b.command(2); PelotonSensorHelper.shutdown();
        Thread.sleep(400);
        for (ServiceConnection c : bindings) app.unbindService(c);
        standalone(false);
    }
    private static boolean reading(IProbe probe) throws Exception { return probe.command(0).containsKey(AfferFree.WATTS); }
    private void launch(boolean qzFirst) throws Exception {
        int initialStarts = sensor.command(0).getInt("starts");
        if (qzFirst) { PelotonSensorHelper.startSensorUpdates(); waitFor(PelotonSensorHelper::isConnected); }
        a.command(1); waitFor(() -> reading(a)); b.command(1); waitFor(() -> reading(b));
        if (!qzFirst) { PelotonSensorHelper.startSensorUpdates(); waitFor(PelotonSensorHelper::isConnected); }
        assertEquals(initialStarts + 1, sensor.command(0).getInt("starts"));
        assertEquals(1, sensor.command(0).getInt("sessions"));
        assertEquals(219.5, b.command(0).getDouble(AfferFree.WATTS), 0);
        PelotonSensorHelper.shutdown();
        final int before = b.command(0).getInt("updates");
        waitFor(() -> b.command(0).getInt("updates") > before + 2);
        a.command(2);
        final int remainingBefore = b.command(0).getInt("updates");
        waitFor(() -> b.command(0).getInt("updates") > remainingBefore + 2);
        assertEquals(initialStarts + 1, sensor.command(0).getInt("starts"));
        b.command(2); waitFor(() -> sensor.command(0).getInt("sessions") == 0);
    }
    @Test public void qzFirstAndTwoExternalProcessesKeepOneRealReaderUntilLastClientLeaves() throws Exception { launch(true); }
    @Test public void externalProcessesFirstCanStartReaderWithoutQzAndSurviveUiShutdown() throws Exception { launch(false); }
    @Test public void realWorkerRetriesBadRoundsKeepsSubscriptionAndHandlesZeroAndTwoLosses() throws Exception {
        a.command(1); waitFor(() -> reading(a));
        int starts = sensor.command(0).getInt("starts");
        for (int fault : new int[]{10, 11}) {
            int before = a.command(0).getInt("updates"); sensor.command(fault);
            waitFor(() -> a.command(0).getInt("updates") > before + 3);
            assertEquals(starts, sensor.command(0).getInt("starts"));
        }
        waitFor(() -> sensor.command(0).getInt("late") > 0);
        sensor.command(14); waitFor(() -> reading(a) && a.command(0).getDouble(AfferFree.WATTS) == 0);
        assertEquals(0, a.command(0).getInt(AfferFree.RPM));
        sensor.command(15); waitFor(() -> a.command(0).getDouble(AfferFree.WATTS) > 0);
        sensor.command(12); waitFor(() -> sensor.command(0).getInt("starts") > starts);
        waitFor(() -> reading(a));
        int recovered = a.command(0).getInt("updates"); sensor.command(13);
        waitFor(() -> a.command(0).getInt("disconnects") > 0);
        waitFor(() -> reading(a) && a.command(0).getInt("updates") > recovered + 2);
    }
    @Test public void standaloneIntroductionReleasesEmbeddedReaderAndClientsRediscoverCentralOwner() throws Exception {
        a.command(1); b.command(1); waitFor(() -> reading(a) && reading(b));
        int starts = sensor.command(0).getInt("starts"), releases = sensor.command(0).getInt("releases");
        standalone(true);
        waitFor(() -> sensor.command(0).getInt("releases") > releases);
        waitFor(() -> sensor.command(0).getInt("starts") > starts);
        waitFor(() -> reading(a) && reading(b) && a.command(0).getString("provider", "").startsWith("org.afferfree/")
                && b.command(0).getString("provider", "").startsWith("org.afferfree/"));
        assertEquals(1, sensor.command(0).getInt("sessions"));
        assertEquals("Two hardware reader sessions overlapped", 1, sensor.command(0).getInt("maxSessions"));
        standalone(false);
        waitFor(() -> reading(a) && reading(b) && a.command(0).getString("provider", "").startsWith("org.cagnulen.qdomyoszwift/")
                && b.command(0).getString("provider", "").startsWith("org.cagnulen.qdomyoszwift/"));
    }
}
