package qz.classic.client.a;

import android.content.*;
import android.os.*;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import androidx.test.uiautomator.*;
import org.junit.*;
import org.junit.runner.RunWith;
import qz.classic.fixture.IProbe;
import java.util.*;
import java.util.concurrent.*;
import static org.junit.Assert.*;

/** Runs in client A, against the installed production QZ APK, not the service fixture. */
@RunWith(AndroidJUnit4.class)
public class QtQuitReconnectTest {
    private static final String QZ = "org.cagnulen.qdomyoszwift";
    private final Context app = InstrumentationRegistry.getInstrumentation().getTargetContext();
    private final UiDevice ui = UiDevice.getInstance(InstrumentationRegistry.getInstrumentation());
    private final List<ServiceConnection> bindings = new ArrayList<>();
    private IProbe a, b;
    private boolean initialNoticeDismissed;
    private interface Condition { boolean ready() throws Exception; }
    private void waitFor(Condition condition, String reason) throws Exception {
        long end = SystemClock.elapsedRealtime() + 60000;
        while (SystemClock.elapsedRealtime() < end) {
            if (condition.ready()) return;
            Thread.sleep(100);
        }
        ui.dumpWindowHierarchy(new java.io.File(app.getExternalFilesDir(null), "quit-timeout.xml"));
        ui.takeScreenshot(new java.io.File(app.getExternalFilesDir(null), "quit-timeout.png"));
        fail(reason + "; A=" + (a == null ? null : a.command(0)) + "; B=" + (b == null ? null : b.command(0)));
    }
    private IProbe probe(String pkg) throws Exception {
        CompletableFuture<IProbe> connected = new CompletableFuture<>();
        ServiceConnection connection = new ServiceConnection() {
            public void onServiceConnected(ComponentName n, IBinder binder) { connected.complete(IProbe.Stub.asInterface(binder)); }
            public void onServiceDisconnected(ComponentName n) { }
        };
        bindings.add(connection);
        assertTrue(app.bindService(new Intent().setClassName(pkg, "qz.classic.fixture.ProbeService"), connection, Context.BIND_AUTO_CREATE));
        return connected.get(15, TimeUnit.SECONDS);
    }
    private UiObject2 labeled(String label) {
        // Qt exposes classic controls through content-desc; Android controls may
        // expose text. Both identify the same visible, accessible UI action.
        UiObject2 found = ui.findObject(By.desc(label));
        return found == null ? ui.findObject(By.text(label)) : found;
    }
    private UiObject2 menu() {
        UiObject2 found = labeled("Main menu");
        return found == null ? labeled("◄") : found;
    }
    private boolean dashboardReady() throws Exception {
        if (menu() != null) return true;
        String foreground = ui.getCurrentPackageName();
        UiObject2 initialOk = labeled("OK");
        if (QZ.equals(foreground) && initialOk == null && labeled("Pause") != null
                && ui.hasObject(By.descStartsWith("Speed ("))) return true;
        if (!initialNoticeDismissed && QZ.equals(foreground) && initialOk != null
                && ui.hasObject(By.descStartsWith("Speed (")) && labeled("Contact QZ support") != null) {
            // A fresh Classic installation shows the existing offline notice over
            // its dashboard. Use the actual UI once; preserve visual evidence.
            ui.dumpWindowHierarchy(new java.io.File(app.getExternalFilesDir(null), "startup-notice.xml"));
            ui.takeScreenshot(new java.io.File(app.getExternalFilesDir(null), "startup-notice.png"));
            initialNoticeDismissed = true;
            android.util.Log.i("QtQuitReconnectTest", "Acknowledging the initial QZ notice through its real OK control");
            initialOk.click();
            return false;
        }
        // First-install Health Connect/onboarding and Android permission screens can
        // cover the real Qt dashboard. Decline those unrelated requests, as a user
        // can; never press Back on QZ itself or replace its Quit action with Back.
        if (Arrays.asList("com.google.android.healthconnect.controller",
                "com.android.healthconnect.controller", "com.google.android.permissioncontroller",
                "com.android.permissioncontroller", "com.android.settings").contains(foreground)) {
            android.util.Log.i("QtQuitReconnectTest", "Dismissing first-launch system screen: " + foreground);
            ui.pressBack();
            Thread.sleep(500);
        }
        return false;
    }
    @After public void cleanup() throws Exception {
        try { if (a != null) a.command(2); if (b != null) b.command(2); }
        finally { for (ServiceConnection connection : bindings) app.unbindService(connection); }
    }
    @Test public void actualQtQuitKillsHostAndBothIndependentClientsResubscribe() throws Exception {
        // Never install the provider/sensor fixtures here. The real CustomQtActivity and
        // main.cpp execute Qt.quit -> aboutToQuit -> process exit, without a test hook.
        Intent activity = new Intent().setClassName(QZ, QZ + ".CustomQtActivity").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        app.startActivity(activity);
        waitFor(this::dashboardReady, "real Qt dashboard did not become accessible");
        String oldPid = ui.executeShellCommand("pidof " + QZ).trim();
        assertFalse("QZ must be running before Quit", oldPid.isEmpty());
        a = probe("qz.classic.client.a"); b = probe("qz.classic.client.b");
        a.command(1); b.command(3); // Explicit and package-scoped binding groups.
        waitFor(() -> a.command(0).getInt("connections") > 0 && b.command(0).getInt("connections") > 0, "clients did not subscribe to real QZ");
        Bundle beforeA = a.command(0), beforeB = b.command(0);
        assertNotEquals(beforeA.getInt("uid"), beforeB.getInt("uid"));
        assertNotEquals(beforeA.getInt("pid"), beforeB.getInt("pid"));
        assertTrue(beforeA.getString("provider").startsWith(QZ + "/"));
        UiObject2 menuButton = menu();
        if (menuButton != null) menuButton.click();
        else {
            // Fixed 1080x1920/320-dpi emulator: the classic toolbar is visibly
            // drawn but clipped from Qt's accessibility tree. Tap its actual
            // button at the observed centre (90,96); do not invoke a QML hook.
            assertEquals(1080, ui.getDisplayWidth()); assertEquals(1920, ui.getDisplayHeight());
            ui.takeScreenshot(new java.io.File(app.getExternalFilesDir(null), "before-menu-tap.png"));
            assertTrue("actual toolbar menu tap", ui.click(90, 96));
        }
        waitFor(() -> ui.hasObject(By.descStartsWith("Profile: ")) || ui.hasObject(By.textStartsWith("Profile: "))
                || labeled("Settings") != null || labeled("Quit") != null, "real Qt drawer did not open");
        ui.dumpWindowHierarchy(new java.io.File(app.getExternalFilesDir(null), "drawer-open.xml"));
        ui.takeScreenshot(new java.io.File(app.getExternalFilesDir(null), "drawer-open.png"));
        for (int attempt = 0; attempt < 12 && labeled("Quit") == null; attempt++) {
            ui.swipe(ui.getDisplayWidth() / 3, ui.getDisplayHeight() * 8 / 10,
                     ui.getDisplayWidth() / 3, ui.getDisplayHeight() / 4, 30);
        }
        UiObject2 quit = labeled("Quit"); assertNotNull("real QML Quit menu item", quit);
        quit.click();
        waitFor(() -> a.command(0).getInt("binderDeaths") > beforeA.getInt("binderDeaths") &&
                      b.command(0).getInt("binderDeaths") > beforeB.getInt("binderDeaths"), "both clients must observe host Binder death after Qt Quit");
        waitFor(() -> a.command(0).getInt("connections") > beforeA.getInt("connections") &&
                      b.command(0).getInt("connections") > beforeB.getInt("connections") &&
                      a.command(0).getBoolean("subscribed") && b.command(0).getBoolean("subscribed"), "both clients must resubscribe to replacement QZ process");
        String newPid = ui.executeShellCommand("pidof " + QZ).trim();
        assertFalse(newPid.isEmpty()); assertNotEquals("Qt Quit must terminate original host", oldPid, newPid);
        assertEquals(beforeA.getInt("pid"), a.command(0).getInt("pid"));
        assertEquals(beforeB.getInt("pid"), b.command(0).getInt("pid"));
        assertNotNull("new Binder answered getConnectionError", a.command(0).getString("connectionError"));
        // Emulator has no Peloton hardware. Data flow remains covered by the four
        // separate-process production-worker/vendor-fixture tests, not fabricated here.
        android.util.Log.i("QtQuitReconnectTest", "Actual QML Quit: host " + oldPid + " -> " + newPid + "; both external clients survived and resubscribed");
    }
}
