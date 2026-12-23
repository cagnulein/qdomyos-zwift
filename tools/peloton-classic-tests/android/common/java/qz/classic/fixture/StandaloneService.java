package qz.classic.fixture;
import android.app.Service;
import android.content.*;
import android.os.*;
import org.afferfree.client.*;

/** Test-only installed central owner. It binds the vendor service so overlap is observable. */
public final class StandaloneService extends Service {
    private final RemoteCallbackList<IMetricsListener> listeners = new RemoteCallbackList<>();
    private final Handler main = new Handler(Looper.getMainLooper());
    private Messenger sensor;
    private Bundle latest;
    private long sequence;
    private boolean bound, stopped;
    private final Messenger replies = new Messenger(new Handler(Looper.getMainLooper(), m -> {
        Bundle b = new Bundle(); b.putString(AfferFree.MACHINE, AfferFree.BIKE); b.putString(AfferFree.SOURCE, AfferFree.SENSOR_DATA);
        b.putDouble(AfferFree.WATTS, 219.5); b.putInt(AfferFree.RPM, 86); b.putInt(AfferFree.RESISTANCE, 31);
        b.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime()); b.putLong(AfferFree.SEQUENCE, ++sequence); latest = b;
        int n = listeners.beginBroadcast();
        try { for (int i=0;i<n;i++) try { listeners.getBroadcastItem(i).onMetrics(new Bundle(b)); } catch (RemoteException ignored) {} }
        finally { listeners.finishBroadcast(); }
        return true;
    }));
    private final Runnable poll = new Runnable() {
        public void run() {
            if (stopped) return;
            if (sensor != null) {
                Message m = Message.obtain(null, 12); m.replyTo = replies;
                m.getData().putString("command", "F5,41,36,F6"); m.getData().putString("requestId", "standalone-fixture-session-0000000000-" + sequence);
                try { sensor.send(m); } catch (RemoteException ignored) { }
            }
            main.postDelayed(this, 50);
        }
    };
    private final ServiceConnection connection = new ServiceConnection() {
        public void onServiceConnected(ComponentName n, IBinder b) { sensor = new Messenger(b); poll.run(); }
        public void onServiceDisconnected(ComponentName n) { sensor = null; }
    };
    private final IAfferFree.Stub api = new IAfferFree.Stub() {
        public Bundle getLatest() { return AfferFree.isFresh(latest) ? new Bundle(latest) : null; }
        public void subscribe(IMetricsListener l) { listeners.register(l); }
        public void unsubscribe(IMetricsListener l) { listeners.unregister(l); }
        public String getConnectionError() { return latest == null ? "Connecting" : null; }
        public void setResistance(int n) { throw new UnsupportedOperationException(); }
        public void setTargetPower(int n) { throw new UnsupportedOperationException(); }
        public void stopTargetPower() { throw new UnsupportedOperationException(); }
        public void setMotorPosition(int n) { throw new UnsupportedOperationException(); }
        public void homeMotor() { throw new UnsupportedOperationException(); }
        public void calibrateBike() { throw new UnsupportedOperationException(); }
        public void setSpeed(int n) { throw new UnsupportedOperationException(); }
        public void setIncline(int n) { throw new UnsupportedOperationException(); }
        public void stopBelt() { throw new UnsupportedOperationException(); }
    };
    public IBinder onBind(Intent i) {
        Intent target = new Intent("android.intent.action.peloton.SensorData").addCategory("com.peloton.sensor.category.BIKE")
            .addCategory("qz.classic.fixture.STANDALONE")
            .setComponent(new ComponentName("com.peloton.service.SensorData", "com.peloton.sensor.SensorService"));
        bound = bindService(target, connection, BIND_AUTO_CREATE); return api;
    }
    public boolean onUnbind(Intent i) { stopped = true; main.removeCallbacks(poll); if (bound) unbindService(connection); listeners.kill(); return false; }
}
