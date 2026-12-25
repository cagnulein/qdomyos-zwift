package qz.classic.fixture;
import android.app.Service;
import android.content.*;
import android.os.*;
import android.os.Process;
import org.afferfree.client.*;

/** Test-only app, installed twice under distinct application IDs and UIDs. */
public final class ProbeService extends Service {
    private final Handler main = new Handler(Looper.getMainLooper());
    private volatile Bundle sample;
    private volatile int updates, disconnects, binderDeaths, connections;
    private volatile String connectionError = "not connected";
    private boolean running, bound, packageScoped;
    private volatile String selected = "";
    private IAfferFree api;
    private final IMetricsListener listener = new IMetricsListener.Stub() {
        public void onMetrics(Bundle value) { sample = new Bundle(value); updates++; }
        public void onDisconnected() { sample = null; disconnects++; }
    };
    private final ServiceConnection connection = new ServiceConnection() {
        public void onServiceConnected(ComponentName n, IBinder b) {
            api = IAfferFree.Stub.asInterface(b);
            try { api.subscribe(listener); Bundle initial = api.getLatest(); if (initial != null) sample = initial; connectionError = api.getConnectionError(); connections++; }
            catch (Exception e) { release(); }
        }
        public void onServiceDisconnected(ComponentName n) { api = null; sample = null; binderDeaths++; }
        public void onBindingDied(ComponentName n) { binderDeaths++; release(); }
    };
    private void release() {
        if (api != null) try { api.unsubscribe(listener); } catch (Exception ignored) { }
        api = null; sample = null;
        if (bound) { unbindService(connection); bound = false; }
        selected = "";
    }
    private final Runnable discover = new Runnable() {
        public void run() {
            if (!running) return;
            Intent target = AfferFreeProviders.findEquipment(ProbeService.this);
            String key = target == null ? "" : target.getComponent().flattenToString();
            if (!key.equals(selected)) {
                release(); selected = key;
                if (target != null) {
                    Intent binding = packageScoped && AfferFreeProviders.QZ_PACKAGE.equals(target.getPackage())
                        ? AfferFree.intent().setPackage(AfferFreeProviders.QZ_PACKAGE) : target;
                    bound = bindService(binding, connection, BIND_AUTO_CREATE);
                }
            }
            main.postDelayed(this, 100);
        }
    };
    private final IProbe.Stub control = new IProbe.Stub() {
        public Bundle command(int operation) {
            if (operation == 1 || operation == 3) main.post(() -> { packageScoped = operation == 3; if (!running) { running = true; discover.run(); } });
            if (operation == 2) main.post(() -> { running = false; main.removeCallbacks(discover); release(); });
            Bundle result = sample == null ? new Bundle() : new Bundle(sample);
            result.putInt("pid", Process.myPid()); result.putInt("uid", Process.myUid());
            result.putInt("connections", connections); result.putInt("binderDeaths", binderDeaths);
            result.putBoolean("subscribed", api != null); result.putString("connectionError", connectionError);
            result.putString("provider", selected); result.putInt("updates", updates); result.putInt("disconnects", disconnects);
            return result;
        }
    };
    public IBinder onBind(Intent intent) { return control; }
    public boolean onUnbind(Intent intent) { running = false; main.removeCallbacks(discover); release(); return false; }
}
