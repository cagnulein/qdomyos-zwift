package org.afferfree;

import android.app.Service;
import android.content.Intent;
import android.os.Bundle;
import android.os.IBinder;
import android.os.RemoteCallbackList;
import android.os.RemoteException;
import org.afferfree.client.AfferFree;
import org.afferfree.client.AfferFreeProviders;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.IMetricsListener;
import org.cagnulen.qdomyoszwift.PelotonClassicProviders;
import org.cagnulen.qdomyoszwift.PelotonSensorHelper;
import org.cagnulen.qdomyoszwift.QLog;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;

/** AfferFree equipment API over the same Classic session used by QZ's own metrics. */
public final class QzAfferFreeService extends Service {
    private final RemoteCallbackList<IMetricsListener> listeners = new RemoteCallbackList<>();
    private final ScheduledExecutorService notifications = Executors.newSingleThreadScheduledExecutor(task -> {
        Thread thread = new Thread(task, "QZ AfferFree provider");
        thread.setDaemon(true);
        return thread;
    });
    private PelotonSensorHelper.SharedReader lease;
    private volatile Bundle latest;
    private volatile boolean closed, yielded;
    private volatile boolean hasConsumers;
    private boolean connected;
    private long sequence;
    private long sourceReceived = Long.MIN_VALUE, sourceSequence = Long.MIN_VALUE;
    private String source;

    private void permit() { enforceCallingOrSelfPermission(AfferFreeProviders.QZ_READ_PERMISSION, "AfferFree read permission required"); }

    private final IAfferFree.Stub api = new IAfferFree.Stub() {
        @Override public Bundle getLatest() {
            permit();
            // Do not wait for the notification worker to notice an installed higher-priority owner.
            if (closed || yielded || PelotonClassicProviders.find(QzAfferFreeService.this) != null) return null;
            if (!AfferFree.isFresh(PelotonSensorHelper.sharedSnapshot())) return null;
            Bundle value = latest;
            return AfferFree.isFresh(value) ? new Bundle(value) : null;
        }
        @Override public void subscribe(IMetricsListener listener) {
            permit();
            if (listener == null) throw new IllegalArgumentException("Missing metrics listener");
            synchronized (QzAfferFreeService.this) {
                if (closed || yielded || PelotonClassicProviders.find(QzAfferFreeService.this) != null) {
                    throw new IllegalStateException("Equipment provider changed; repeat discovery");
                }
                listeners.register(listener);
            }
        }
        @Override public void unsubscribe(IMetricsListener listener) {
            permit();
            if (listener != null) listeners.unregister(listener);
        }
        @Override public String getConnectionError() {
            permit();
            if (closed || yielded || PelotonClassicProviders.find(QzAfferFreeService.this) != null) {
                return "Equipment provider changed; repeat discovery";
            }
            return AfferFree.isFresh(latest) && AfferFree.isFresh(PelotonSensorHelper.sharedSnapshot())
                    ? null : "Classic telemetry unavailable or stale";
        }
        private void unsupported() { permit(); throw new UnsupportedOperationException("Original Bike telemetry only; resistance is manual"); }
        @Override public void setResistance(int n) { unsupported(); }
        @Override public void setTargetPower(int n) { unsupported(); }
        @Override public void stopTargetPower() { unsupported(); }
        @Override public void setMotorPosition(int n) { unsupported(); }
        @Override public void homeMotor() { unsupported(); }
        @Override public void calibrateBike() { unsupported(); }
        @Override public void setSpeed(int n) { unsupported(); }
        @Override public void setIncline(int n) { unsupported(); }
        @Override public void stopBelt() { unsupported(); }
    };

    @Override public void onCreate() {
        super.onCreate();
        notifications.scheduleWithFixedDelay(this::tick, 0, 100, TimeUnit.MILLISECONDS);
    }

    @Override public synchronized IBinder onBind(Intent intent) {
        if (android.os.Build.VERSION.SDK_INT < 24 || closed || !AfferFree.ACTION_EQUIPMENT.equals(intent.getAction())
                || PelotonClassicProviders.find(this) != null) return null;
        hasConsumers = true;
        yielded = false;
        if (lease == null) lease = PelotonSensorHelper.acquireSharedReader(getApplicationContext());
        return api;
    }

    private void tick() {
        if (closed) return;
        try {
            if (PelotonClassicProviders.find(this) != null) {
                synchronized (this) {
                    if (!yielded) {
                        latest = null;
                        yielded = true;
                        releaseLease();
                        // Notify all subscriptions, including those awaiting their first sample.
                        broadcast(null, true);
                    }
                }
                return;
            }
            synchronized (this) {
                if (yielded && hasConsumers && !closed) {
                    lease = PelotonSensorHelper.acquireSharedReader(getApplicationContext());
                    yielded = false;
                    connected = false;
                }
            }
            Bundle sample = PelotonSensorHelper.sharedSnapshot();
            if (!AfferFree.isFresh(sample)) {
                latest = null;
                if (connected) { connected = false; broadcast(null); }
                return;
            }
            long received = sample.getLong(AfferFree.RECEIVED_MS);
            long originalSequence = sample.getLong(AfferFree.SEQUENCE, -1);
            String origin = sample.getString(AfferFree.SOURCE);
            if (!connected || received != sourceReceived || originalSequence != sourceSequence || !origin.equals(source)) {
                sourceReceived = received;
                sourceSequence = originalSequence;
                source = origin;
                Bundle update = new Bundle(sample);
                update.putLong(AfferFree.SEQUENCE, ++sequence);
                latest = update;
                connected = true;
                broadcast(update);
            }
        } catch (RuntimeException failure) {
            latest = null;
            if (connected) { connected = false; broadcast(null); }
            QLog.w("PelotonClassic", "AfferFree provider: " + failure.getMessage());
        }
    }

    private void broadcast(Bundle sample) { broadcast(sample, false); }

    private void broadcast(Bundle sample, boolean forget) {
        int count = listeners.beginBroadcast();
        try {
            for (int i = 0; i < count; i++) {
                try {
                    if (sample == null) listeners.getBroadcastItem(i).onDisconnected();
                    else listeners.getBroadcastItem(i).onMetrics(new Bundle(sample));
                } catch (RemoteException | RuntimeException ignored) {
                    // A client leaving must not interrupt delivery to the remaining apps.
                } finally {
                    if (forget) listeners.unregister(listeners.getBroadcastItem(i));
                }
            }
        } finally { listeners.finishBroadcast(); }
    }

    private synchronized void releaseLease() {
        if (lease != null) { lease.close(); lease = null; }
    }

    @Override public boolean onUnbind(Intent intent) {
        // One intent group can unbind while another group still has clients.
        // Android destroys this bind-only service after its final binding leaves.
        return false;
    }

    private void close() {
        closed = true;
        hasConsumers = false;
        latest = null;
        notifications.shutdownNow();
        listeners.kill();
        releaseLease();
    }

    @Override public void onDestroy() { close(); super.onDestroy(); }
}
