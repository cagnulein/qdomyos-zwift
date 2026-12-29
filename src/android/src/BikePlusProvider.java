package org.cagnulen.qdomyoszwift;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.RemoteException;
import android.os.SystemClock;

import org.afferfree.QzBikePlusService;
import org.afferfree.client.AfferFree;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.IMetricsListener;
import org.afferfree.protocol.QzTitanReader;

/** One bound endpoint. Remote calls run on QZ's sensor worker. */
final class BikePlusProvider implements ServiceConnection {
    static final long BIND_TIMEOUT_MS = 3000;
    static final long SAMPLE_TIMEOUT_MS = 8000;
    private static final long DIAGNOSTIC_INTERVAL_MS = 5000;
    private static final String TAG = "BikePlusProvider";
    private static final String DESCRIPTOR = "org.afferfree.client.IAfferFree";
    private final Context context;
    private final Intent target;
    final AfferFreeEndpoint endpoint;
    private final String description;
    private boolean bindingRequested;
    private volatile boolean closed;
    private volatile String failure;
    private volatile IBinder binder;
    private IAfferFree remote;
    private volatile IMetricsListener listener;
    private volatile Bundle callbackSample;
    private String diagnostic;
    private long diagnosticAt;
    private long statusAt;
    private long openedAt;
    private long lastSampleAt;

    static AfferFreeEndpoint discover(Context context, AfferFreeEndpoint previous) {
        return AfferFreeEndpoint.select(QzBikePlusService.resolves(context, AfferFree.intent()),
                QzBikePlusService.resolves(context, AfferFree.usbIntent()),
                QzBikePlusService.resolves(context, QzBikePlusService.sharedIntent()), previous);
    }

    static BikePlusProvider external(Context context, AfferFreeEndpoint endpoint) {
        Intent intent;
        switch (endpoint) {
            case EQUIPMENT: intent = AfferFree.intent(); break;
            case USB: intent = AfferFree.usbIntent(); break;
            default: intent = QzBikePlusService.sharedIntent();
        }
        return new BikePlusProvider(context, intent, endpoint);
    }

    boolean isAvailable() {
        return endpoint == null || QzBikePlusService.resolves(context, target);
    }

    static BikePlusProvider local(Context context) {
        if (Build.VERSION.SDK_INT < 24) return null;
        UsbManager usb = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        if (QzTitanReader.find(usb) == null) return null;
        Intent local = new Intent(AfferFree.ACTION_EQUIPMENT).setClass(context, QzBikePlusService.class);
        return new BikePlusProvider(context, local, null);
    }

    private BikePlusProvider(Context context, Intent target, AfferFreeEndpoint endpoint) {
        this.context = context.getApplicationContext();
        this.target = target;
        this.endpoint = endpoint;
        this.description = endpoint == null ? "embedded USB" : target.getPackage() + " " + target.getAction();
    }

    void bind() {
        openedAt = SystemClock.elapsedRealtime();
        String permission = endpoint == null ? null : endpoint == AfferFreeEndpoint.SHARED
                ? "com.spop.poverlay.permission.AFFERFREE" : "org.afferfree.permission.BIKE";
        if (permission != null && context.checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
            fail("permission missing: " + permission);
            return;
        }
        try {
            bindingRequested = true;
            if (!context.bindService(target, this, Context.BIND_AUTO_CREATE)) fail("bindService returned false");
            else QLog.i(TAG, description + " bind requested");
        } catch (RuntimeException error) {
            fail("bind failed: " + error.getClass().getSimpleName());
        }
    }

    @Override public void onServiceConnected(ComponentName name, IBinder service) {
        if (closed || failure != null) return;
        String expected = endpoint == null ? context.getPackageName() : target.getPackage();
        if (!expected.equals(name.getPackageName())) {
            fail("unexpected provider package");
            return;
        }
        binder = service;
    }
    @Override public void onServiceDisconnected(ComponentName name) { fail("service disconnected"); }
    @Override public void onBindingDied(ComponentName name) { fail("binding died"); }
    @Override public void onNullBinding(ComponentName name) { fail("null binding"); }

    private void fail(String reason) {
        if (closed) return;
        failure = reason;
        callbackSample = null;
        report(reason);
    }

    private synchronized void report(String reason) {
        long now = SystemClock.elapsedRealtime();
        if (!reason.equals(diagnostic) || now - diagnosticAt >= DIAGNOSTIC_INTERVAL_MS) {
            diagnostic = reason;
            diagnosticAt = now;
            QLog.i(TAG, description + ": " + reason);
        }
    }

    Bundle latest(long now) {
        if (failure != null || closed) return null;
        IBinder candidate = binder;
        if (candidate == null) {
            if (now - openedAt >= BIND_TIMEOUT_MS) fail("Binder handshake timed out");
            return null;
        }
        try {
            if (remote == null) {
                if (!candidate.isBinderAlive() || !DESCRIPTOR.equals(candidate.getInterfaceDescriptor())) {
                    fail("wrong or dead Binder interface");
                    return null;
                }
                remote = IAfferFree.Stub.asInterface(candidate);
                IMetricsListener callbacks = new IMetricsListener.Stub() {
                    @Override public void onMetrics(Bundle sample) {
                        if (listener == this && !closed && failure == null) callbackSample = sample;
                    }
                    @Override public void onDisconnected() {
                        if (listener == this && !closed) {
                            callbackSample = null;
                            report("provider reported sensor disconnect");
                        }
                    }
                };
                listener = callbacks;
                remote.subscribe(callbacks);
                report("Binder verified and subscribed");
            }
            Bundle metric = callbackSample;
            String reason = rejection(metric);
            if (reason != null) {
                if (metric != null) report("callback discarded: " + reason);
                metric = remote.getLatest();
                reason = rejection(metric);
                if (reason != null) {
                    if (statusAt == 0 || now - statusAt >= DIAGNOSTIC_INTERVAL_MS) {
                        statusAt = now;
                        String status;
                        try {
                            status = remote.getConnectionError();
                        } catch (RemoteException unsupported) {
                            if (!candidate.isBinderAlive()) throw unsupported;
                            status = "status RPC unavailable";
                        }
                        report("snapshot discarded: " + reason + (status == null ? "" :
                                "; " + status.replace('\n', ' ').replace('\r', ' ').substring(0,
                                        Math.min(status.length(), 180))));
                    }
                    return null;
                }
            }
            if (closed || failure != null) return null;
            if (lastSampleAt == 0) report("first valid sample");
            lastSampleAt = now;
            return metric;
        } catch (RemoteException | RuntimeException error) {
            fail("Binder RPC failed: " + error.getClass().getSimpleName());
            return null;
        }
    }

    boolean failed() { return failure != null; }
    boolean sampleTimedOut(long now) {
        return AfferFreeReading.timedOut(now, openedAt, lastSampleAt, SAMPLE_TIMEOUT_MS);
    }

    private static String rejection(Bundle metric) {
        if (metric == null) return "no sample";
        if (!metric.containsKey(AfferFree.RECEIVED_MS) ||
                !AfferFreeReading.fresh(SystemClock.elapsedRealtime(), metric.getLong(AfferFree.RECEIVED_MS),
                        AfferFree.maxAgeMs(metric.getString(AfferFree.SOURCE)))) return "missing or expired timestamp";
        if (!AfferFree.BIKE_PLUS.equals(metric.getString(AfferFree.MACHINE))) return "wrong machine";
        if (!metric.containsKey(AfferFree.WATTS) || !metric.containsKey(AfferFree.RPM) ||
                !metric.containsKey(AfferFree.RESISTANCE)) return "missing telemetry field";
        double watts = metric.getDouble(AfferFree.WATTS, Double.NaN);
        int rpm = metric.getInt(AfferFree.RPM, -1);
        int resistance = metric.getInt(AfferFree.RESISTANCE, -1);
        return AfferFreeReading.valid(watts, rpm, resistance) ? null : "invalid telemetry value";
    }

    void close() {
        closed = true;
        IMetricsListener callbacks = listener;
        listener = null;
        callbackSample = null;
        try {
            if (remote != null && callbacks != null) remote.unsubscribe(callbacks);
        } catch (RemoteException | RuntimeException error) {
            report("unsubscribe failed: " + error.getClass().getSimpleName());
        } finally {
            if (bindingRequested) {
                bindingRequested = false;
                try {
                    context.unbindService(this);
                } catch (IllegalArgumentException ignored) {
                    // Failed attempts are not always registered by Android.
                }
            }
            remote = null;
            binder = null;
        }
    }
}
