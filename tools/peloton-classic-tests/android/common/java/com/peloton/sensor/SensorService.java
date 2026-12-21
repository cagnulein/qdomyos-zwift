package com.peloton.sensor;
import android.app.Service;
import android.content.Intent;
import android.os.*;
import java.util.*;
import qz.classic.fixture.IProbe;

/** Test-only vendor Messenger service. Production SensorDataLink sends all actual requests. */
public final class SensorService extends Service {
    private final Handler main = new Handler(Looper.getMainLooper());
    private static final Set<String> sessions = new HashSet<>();
    private static int starts, releases, maxSessions, requests, losses, rejected, late;
    private static boolean zero;
    private static long pauseUntil;
    private static final Object LOCK = new Object();
    static final IProbe.Stub control = new IProbe.Stub() {
        public Bundle command(int operation) {
            synchronized (LOCK) {
                if (operation == 1) {
                    if (!sessions.isEmpty()) throw new IllegalStateException("Reset while reader active");
                    starts = releases = maxSessions = requests = losses = rejected = late = 0;
                    zero = false; pauseUntil = 0;
                }
                if (operation == 10) losses = 1;
                if (operation == 11) rejected = 1;
                if (operation == 12) losses = 2;
                if (operation == 13) pauseUntil = SystemClock.elapsedRealtime() + 2300;
                if (operation == 14) zero = true;
                if (operation == 15) zero = false;
                Bundle b = new Bundle(); b.putInt("starts", starts); b.putInt("releases", releases);
                b.putInt("maxSessions", maxSessions); b.putInt("sessions", sessions.size());
                b.putInt("requests", requests); b.putInt("late", late); return b;
            }
        }
    };
    private static String frame(int query, int digits, int value) {
        String number = String.format(java.util.Locale.ROOT, "%0" + digits + "d", value);
        int sum = 0xf1 + query + digits;
        StringBuilder text = new StringBuilder(String.format(java.util.Locale.ROOT, "F1 %02X %02X", query, digits));
        for (int i = number.length() - 1; i >= 0; i--) { int v = number.charAt(i); sum += v; text.append(String.format(java.util.Locale.ROOT, " %02X", v)); }
        return text + String.format(java.util.Locale.ROOT, " %02X F6", sum & 255);
    }
    private void reply(Messenger to, String id, String value) {
        Message r = Message.obtain(null, 14); r.getData().putString("requestId", id);
        r.getData().putString("responseHexString", value);
        try { to.send(r); } catch (RemoteException ignored) { }
    }
    private boolean read(Message m) { synchronized (LOCK) { return readLocked(m); } }
    private boolean readLocked(Message m) {
        String id = m.getData().getString("requestId"), cmd = m.getData().getString("command");
        if (m.what != 12 || id == null || cmd == null || m.replyTo == null) return true;
        requests++;
        // Request IDs contain a UUID, then a round number and query name.
        String session = id.length() >= 36 ? id.substring(0, 36) : id;
        sessions.add(session); maxSessions = Math.max(maxSessions, sessions.size());
        if (SystemClock.elapsedRealtime() < pauseUntil) return true;
        int q = Integer.parseInt(cmd.split(",")[1], 16);
        if (q == 0x4a && losses > 0) {
            losses--; reply(m.replyTo, id, "TIME_OUT");
            Messenger to = m.replyTo;
            main.postDelayed(() -> { synchronized (LOCK) { late++; } reply(to, id, frame(0x4a, 4, 556)); }, 200);
            return true;
        }
        int digits = q == 0x44 ? 5 : q == 0x4a ? 4 : 3;
        int value = q == 0x41 ? (zero ? 0 : 86) : q == 0x44 ? (zero ? 0 : 2195) : q == 0x4a ? 556 : 31;
        if (q == 0x49 && rejected > 0) { rejected--; value = 101; }
        reply(m.replyTo, id, frame(q, digits, value)); return true;
    }
    private final Messenger reader = new Messenger(new Handler(Looper.getMainLooper(), this::read));
    public IBinder onBind(Intent intent) {
        synchronized (LOCK) { starts++; return reader.getBinder(); }
    }
    public boolean onUnbind(Intent intent) {
        synchronized (LOCK) { releases++; sessions.clear(); }
        return false;
    }
}
