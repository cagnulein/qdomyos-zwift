package org.cagnulen.qdomyoszwift;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Binder;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Parcel;
import android.os.RemoteException;
import android.os.SystemClock;
import org.afferfree.QzClassicSensorService;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.AfferFree;
import org.afferfree.client.IMetricsListener;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.Future;

/** Automatic Classic telemetry: installed owner, native Peloton, then private embedded reader. */
public final class PelotonSensorHelper {
    private static final String TAG = "PelotonClassic";
    private static final String NATIVE_API = "com.onepeloton.affernetservice.IV1Interface";
    private static final String CALLBACK_API = "com.onepeloton.affernetservice.IV1Callback";
    private static Context context;
    private static PelotonSensorHelper instance;
    private final Context app;
    // Serialize teardown and a subsequent startup, so old and new readers never overlap.
    private static final ExecutorService IO = Executors.newSingleThreadExecutor(task -> {
        Thread thread = new Thread(task, "QZ Classic reader");
        thread.setDaemon(true);
        return thread;
    });
    private Future<?> worker;
    private boolean qzClient;
    private int sharedClients;
    private volatile boolean running;
    private volatile long generation;
    private volatile PelotonClassicSample sample;
    private volatile Connection connection;
    private String selected = "";
    private boolean nativeTried;

    private PelotonSensorHelper(Context app) { this.app = app; }

    public static synchronized void setContext(Context value) { context = value.getApplicationContext(); }
    public static synchronized void initialize() {
        if (android.os.Build.VERSION.SDK_INT >= 24 && instance == null && context != null) instance = new PelotonSensorHelper(context);
    }
    public static synchronized void startSensorUpdates() {
        initialize();
        if (instance == null) return;
        instance.qzClient = true;
        instance.startWorker();
    }
    public static synchronized void stopSensorUpdates() {
        if (instance == null) return;
        instance.qzClient = false;
        stopIfUnused();
    }
    public static synchronized void shutdown() { stopSensorUpdates(); }

    /** One lease for the public Android service, shared by all of its bound apps. */
    public static synchronized SharedReader acquireSharedReader(Context app) {
        if (context == null) setContext(app);
        initialize();
        if (instance == null) throw new UnsupportedOperationException("Classic sensor reader requires Android 7 or later");
        instance.sharedClients++;
        instance.startWorker();
        return new SharedReader(instance);
    }

    public static final class SharedReader implements AutoCloseable {
        private final PelotonSensorHelper owner;
        private boolean closed;
        private SharedReader(PelotonSensorHelper owner) { this.owner = owner; }
        @Override public void close() {
            synchronized (PelotonSensorHelper.class) {
                if (closed) return;
                closed = true;
                owner.sharedClients--;
                stopIfUnused();
            }
        }
    }

    private void startWorker() {
        if (running) return;
        running = true;
        worker = IO.submit(this::read);
    }

    private static void stopIfUnused() {
        if (instance == null || instance.qzClient || instance.sharedClients > 0) return;
        PelotonSensorHelper old = instance;
        old.running = false;
        old.clear();
        Connection active = old.connection;
        if (active != null) active.ready.cancel(true);
        if (old.worker != null) old.worker.cancel(true);
        instance = null;
        context = null;
    }

    /** Only publish locally collected data. An external owner is never proxied back as QZ. */
    public static synchronized Bundle sharedSnapshot() {
        PelotonClassicSample value = current();
        Connection active = instance == null ? null : instance.connection;
        return value != null && active != null && active.kind != Kind.EXTERNAL ? value.bundle() : null;
    }

    public static synchronized boolean isInitialized() { return instance != null; }
    private static synchronized PelotonClassicSample current() {
        PelotonClassicSample value = instance == null ? null : instance.sample;
        return instance != null && instance.running && value != null && value.fresh() ? value : null;
    }
    public static boolean isConnected() { return current() != null; }
    public static float[] getCurrentMetrics() {
        PelotonClassicSample value = current();
        return value == null ? new float[4] : value.metrics();
    }
    /** Missing/stale data is null, never a manufactured zero. One freshness decision per JNI call. */
    public static synchronized double[] getCurrentSnapshot() {
        PelotonClassicSample value = instance == null ? null : instance.sample;
        return instance != null && instance.running && value != null && value.fresh(SystemClock.elapsedRealtime())
                ? value.snapshot() : null;
    }
    // Retain the branch's existing Java/JNI API for callers outside pelotonbike.
    public static float getCurrentPower() { return getCurrentMetrics()[0]; }
    public static float getCurrentCadence() { return getCurrentMetrics()[1]; }
    public static float getCurrentResistance() { return getCurrentMetrics()[2]; }
    public static float getCurrentSpeed() { return getCurrentMetrics()[3]; }

    private synchronized void accept(long token, PelotonClassicSample value) {
        if (running && generation == token) sample = value;
    }

    private synchronized void clear() { generation++; sample = null; }

    private void release() {
        clear();
        Connection old = connection;
        connection = null;
        if (old != null) old.close();
        selected = "";
    }

    private void read() {
        try {
            while (running && !Thread.currentThread().isInterrupted()) {
                try {
                    PelotonClassicProviders.Target owner = PelotonClassicProviders.find(app);
                    if (owner != null) {
                        if (!owner.key().equals(selected)) {
                            release();
                            nativeTried = false;
                            selected = owner.key();
                            if (owner.permitted) open(owner.intent, Kind.EXTERNAL);
                            else QLog.w(TAG, "Equipment provider permission missing; update QZ after installing the provider");
                        }
                    } else if (connection == null || connection.kind == Kind.EXTERNAL) {
                        release();
                        if (!nativeTried) {
                            nativeTried = true;
                            try {
                                Intent nativeIntent = new Intent(NATIVE_API).setComponent(new ComponentName(
                                        "com.onepeloton.affernetservice", "com.onepeloton.affernetservice.AffernetService"));
                                open(nativeIntent, Kind.NATIVE);
                            } catch (Exception unavailable) {
                                if (!running || Thread.currentThread().isInterrupted()) break;
                                QLog.w(TAG, "Native Classic service unavailable: " + unavailable.getMessage());
                                release();
                            }
                        }
                        if (connection == null) open(new Intent(app, QzClassicSensorService.class), Kind.EMBEDDED);
                    }
                    Connection active = connection;
                    if (active != null) {
                        if (active.dead) throw new RemoteException("Equipment service connection lost");
                        if (active.kind == Kind.EMBEDDED) {
                            accept(active.token, PelotonClassicSample.from(active.local.getLatest()));
                        } else if (active.kind == Kind.NATIVE && SystemClock.elapsedRealtime()
                                - (active.lastGood >= 0 ? active.lastGood : active.opened) >= 5000) {
                            QLog.w(TAG, "Native service has no fresh telemetry; switching to embedded Classic reader");
                            release();
                            open(new Intent(app, QzClassicSensorService.class), Kind.EMBEDDED);
                        }
                    }
                    Thread.sleep(200);
                } catch (InterruptedException cancelled) {
                    Thread.currentThread().interrupt();
                    break;
                } catch (Exception failure) {
                    QLog.w(TAG, "Classic reader reconnecting: " + failure.getMessage());
                    release();
                    if (running) Thread.sleep(1000);
                }
            }
        } catch (InterruptedException cancelled) {
            Thread.currentThread().interrupt();
        } finally {
            release();
        }
    }

    private void open(Intent intent, Kind kind) throws Exception {
        Connection next = new Connection(kind, generation);
        connection = next;
        try {
            next.bound = true; // Android requires unbind even if the attempt returns false.
            if (!app.bindService(intent, next, Context.BIND_AUTO_CREATE)) throw new IllegalStateException("Service binding rejected");
            IBinder binder = next.ready.get(3, TimeUnit.SECONDS);
            if (!running) throw new InterruptedException();
            if (kind == Kind.EXTERNAL) {
                if (!"org.afferfree.client.IAfferFree".equals(binder.getInterfaceDescriptor())) {
                    throw new IllegalStateException("Incompatible equipment provider");
                }
                next.api = IAfferFree.Stub.asInterface(binder);
                next.api.subscribe(next.listener);
                next.externalSnapshot(next.api.getLatest());
            } else if (kind == Kind.EMBEDDED) {
                if (!(binder instanceof QzClassicSensorService.Local)) throw new IllegalStateException("Unexpected private reader");
                next.local = (QzClassicSensorService.Local) binder;
            } else {
                if (!NATIVE_API.equals(binder.getInterfaceDescriptor())) throw new IllegalStateException("Unexpected Classic interface");
                next.nativeBinder = binder;
                next.nativeCallback(1);
            }
            next.opened = SystemClock.elapsedRealtime();
            QLog.i(TAG, "Selected Classic reader: " + kind);
        } catch (Exception failure) {
            release();
            throw failure;
        }
    }

    private enum Kind { EXTERNAL, NATIVE, EMBEDDED }

    private final class Connection implements ServiceConnection {
        final Kind kind;
        final long token;
        final CompletableFuture<IBinder> ready = new CompletableFuture<>();
        volatile boolean dead;
        boolean bound;
        long opened;
        volatile long lastGood = -1;
        long lastSequence = Long.MIN_VALUE, lastReceived = Long.MIN_VALUE;
        IAfferFree api;
        QzClassicSensorService.Local local;
        IBinder nativeBinder;
        final IMetricsListener listener = new IMetricsListener.Stub() {
            @Override public void onMetrics(Bundle data) {
                externalSnapshot(data);
            }
            @Override public void onDisconnected() { accept(token, null); }
        };
        final Binder callback = new Binder() {
            @Override protected boolean onTransact(int code, Parcel data, Parcel reply, int flags) throws RemoteException {
                if (code != 1 && code != 2) return super.onTransact(code, data, reply, flags);
                try {
                    data.enforceInterface(CALLBACK_API);
                    if (code == 2 || data.readInt() == 0) {
                        accept(token, null);
                    } else {
                        BikeData reading = BikeData.CREATOR.createFromParcel(data);
                        long now = SystemClock.elapsedRealtime();
                        PelotonClassicSample value = new PelotonClassicSample(reading.getPower() / 100.0, reading.getRPM(),
                                reading.getCurrentResistance(), now, AfferFree.MAX_AGE_MS, reading.getADValue());
                        accept(token, value);
                        lastGood = now;
                    }
                    if (reply != null) reply.writeNoException();
                    return true;
                } catch (RuntimeException invalid) {
                    accept(token, null);
                    return false;
                }
            }
        };

        synchronized void externalSnapshot(Bundle data) {
            try {
                PelotonClassicSample value = PelotonClassicSample.from(data);
                if (value == null) return;
                long received = data.getLong(AfferFree.RECEIVED_MS);
                boolean sequenced = data.containsKey(AfferFree.SEQUENCE);
                long sequence = data.getLong(AfferFree.SEQUENCE);
                if (received < lastReceived || (sequenced && sequence <= lastSequence)) return;
                lastReceived = received;
                if (sequenced) lastSequence = sequence;
                accept(token, value);
            } catch (RuntimeException invalid) {
                // Reject a bad sample without releasing a healthy equipment owner.
                QLog.w(TAG, "Rejected equipment sample: " + invalid.getMessage());
            }
        }
        Connection(Kind kind, long token) { this.kind = kind; this.token = token; }
        @Override public void onServiceConnected(ComponentName name, IBinder binder) { ready.complete(binder); }
        @Override public void onServiceDisconnected(ComponentName name) { lost(); }
        @Override public void onBindingDied(ComponentName name) { lost(); }
        @Override public void onNullBinding(ComponentName name) { lost(); }
        void lost() {
            dead = true;
            accept(token, null);
            ready.completeExceptionally(new IllegalStateException("Service disconnected"));
        }
        void nativeCallback(int transaction) throws RemoteException {
            Parcel data = Parcel.obtain(), reply = Parcel.obtain();
            try {
                data.writeInterfaceToken(NATIVE_API);
                data.writeStrongBinder(callback);
                data.writeString("QDomyos-Zwift");
                if (!nativeBinder.transact(transaction, data, reply, 0)) throw new RemoteException("Classic callback rejected");
                reply.readException();
            } finally { data.recycle(); reply.recycle(); }
        }
        void close() {
            try {
                if (api != null) api.unsubscribe(listener);
                if (nativeBinder != null) nativeCallback(2);
            } catch (RemoteException | RuntimeException ignored) {
                // A dying provider must still be unbound.
            } finally {
                if (bound) {
                    bound = false;
                    try { app.unbindService(this); } catch (IllegalArgumentException ignored) { }
                }
            }
        }
    }
}
