package org.afferfree;

import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ResolveInfo;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.os.Bundle;
import android.os.IBinder;
import android.os.RemoteCallbackList;
import android.os.RemoteException;
import android.os.SystemClock;
import android.util.Log;

import org.afferfree.client.AfferFree;
import org.afferfree.client.IAfferFree;
import org.afferfree.client.IMetricsListener;
import org.afferfree.protocol.BikeStatus;
import org.afferfree.protocol.QzTitanReader;
import org.afferfree.protocol.Titan;

import java.io.IOException;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

/** QZ's local Bike+ owner. All bound clients share one USB session. */
public final class QzBikePlusService extends Service {
    private static final String TAG = "QzBikePlusService";

    private static volatile boolean stockInUse;
    private static volatile boolean usbInUse;

    public static synchronized void setStockInUse(boolean active) { stockInUse = active; }
    private static synchronized boolean reserveUsb() {
        if (stockInUse || usbInUse) return false;
        usbInUse = true;
        return true;
    }
    private static synchronized void releaseUsb() { usbInUse = false; }
    public static boolean hasUsbSession() { return usbInUse; }

    public static Intent sharedIntent() {
        return new Intent(AfferFree.ACTION_EQUIPMENT).setPackage("com.spop.poverlay");
    }

    public static boolean resolves(Context context, Intent intent) {
        ResolveInfo result = context.getPackageManager().resolveService(intent, 0);
        return result != null && result.serviceInfo != null && result.serviceInfo.exported;
    }

    private static boolean externalOwnerPresent(Context context) {
        return resolves(context, AfferFree.intent()) || resolves(context, AfferFree.usbIntent())
                || resolves(context, sharedIntent());
    }

    private final ScheduledExecutorService io = Executors.newSingleThreadScheduledExecutor();
    private final RemoteCallbackList<IMetricsListener> listeners = new RemoteCallbackList<>();
    private volatile Bundle latest;
    private volatile String status = "Waiting for Bike+";
    private volatile boolean stopping;
    private UsbManager manager;
    private UsbDevice owner;
    private QzTitanReader reader;
    private int requestedId = -1;
    private long sequence;
    private long retryAt;

    private final IAfferFree.Stub api = new IAfferFree.Stub() {
        @Override public Bundle getLatest() {
            Bundle sample = latest;
            return AfferFree.isFresh(sample) ? new Bundle(sample) : null;
        }
        @Override public String getConnectionError() { return getLatest() == null ? status : null; }
        @Override public void subscribe(IMetricsListener listener) {
            if (listener != null && !stopping) listeners.register(listener);
        }
        @Override public void unsubscribe(IMetricsListener listener) {
            if (listener != null) listeners.unregister(listener);
        }
        @Override public void setResistance(int value) { throw readOnly(); }
        @Override public void setTargetPower(int value) { throw readOnly(); }
        @Override public void stopTargetPower() { throw readOnly(); }
        @Override public void setMotorPosition(int value) { throw readOnly(); }
        @Override public void homeMotor() { throw readOnly(); }
        @Override public void calibrateBike() { throw readOnly(); }
        @Override public void setSpeed(int value) { throw readOnly(); }
        @Override public void setIncline(int value) { throw readOnly(); }
        @Override public void stopBelt() { throw readOnly(); }
    };

    private static UnsupportedOperationException readOnly() {
        return new UnsupportedOperationException("QZ Bike+ provider is read-only");
    }

    @Override public void onCreate() {
        super.onCreate();
        manager = (UsbManager) getSystemService(USB_SERVICE);
        io.scheduleWithFixedDelay(this::poll, 0, Titan.INTERVAL_MS, TimeUnit.MILLISECONDS);
    }

    @Override public IBinder onBind(Intent intent) {
        return AfferFree.ACTION_EQUIPMENT.equals(intent.getAction()) ? api : null;
    }

    private void poll() {
        if (stopping) return;
        try {
            if (stockInUse) {
                disconnect("QZ is using stock Affernet");
                return;
            }
            // Never hold USB beside another exposed AfferFree owner or relay its samples.
            if (externalOwnerPresent(this)) {
                disconnect("External AfferFree provider available");
                return;
            }
            UsbDevice device = QzTitanReader.find(manager);
            if (device == null || !device.equals(owner) || !manager.hasPermission(device))
                disconnect("Waiting for Bike+ USB");
            if (device == null) {
                requestedId = -1;
                return;
            }
            if (!manager.hasPermission(device)) {
                status = "Bike+ USB permission required";
                if (requestedId != device.getDeviceId()) {
                    requestedId = device.getDeviceId();
                    Intent result = new Intent(getPackageName() + ".BIKE_PLUS_USB").setPackage(getPackageName());
                    manager.requestPermission(device, PendingIntent.getBroadcast(this, 0, result,
                            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
                    Log.i(TAG, "Requested Bike+ USB permission");
                }
                return;
            }
            if (reader == null) {
                if (SystemClock.elapsedRealtime() < retryAt) return;
                status = "Connecting to Titan over USB";
                if (!reserveUsb()) return;
                try {
                    reader = new QzTitanReader(manager, device);
                    owner = device;
                } finally {
                    if (reader == null) releaseUsb();
                }
                Log.i(TAG, "Connected to Titan over USB");
            }
            BikeStatus metric = reader.poll();
            if (stopping) return;
            Bundle sample = new Bundle();
            sample.putString(AfferFree.MACHINE, AfferFree.BIKE_PLUS);
            sample.putString(AfferFree.SOURCE, AfferFree.USB);
            sample.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime());
            sample.putLong(AfferFree.SEQUENCE, ++sequence);
            sample.putInt(AfferFree.RPM, metric.rpm);
            sample.putDouble(AfferFree.WATTS, metric.watts());
            sample.putInt(AfferFree.RESISTANCE, metric.resistance);
            sample.putInt(AfferFree.TARGET_RESISTANCE, metric.target);
            sample.putInt(AfferFree.MOTOR_POSITION, metric.position);
            latest = sample;
            publish(sample);
        } catch (IOException | RuntimeException failure) {
            Log.w(TAG, "Bike+ USB read failed: " + failure.getMessage());
            retryAt = SystemClock.elapsedRealtime() + 1000;
            disconnect("Bike+ USB read failed");
        }
    }

    private void publish(Bundle sample) {
        int count = listeners.beginBroadcast();
        try {
            for (int i = 0; i < count; i++) {
                try {
                    if (sample == null) listeners.getBroadcastItem(i).onDisconnected();
                    else listeners.getBroadcastItem(i).onMetrics(new Bundle(sample));
                } catch (RemoteException exception) {
                    // RemoteCallbackList removes dead clients.
                } catch (RuntimeException exception) {
                    Log.w(TAG, "Bike+ listener failed", exception);
                }
            }
        } finally {
            listeners.finishBroadcast();
        }
    }

    private void disconnect(String reason) {
        boolean hadSample = latest != null;
        latest = null;
        status = reason;
        if (reader != null) {
            QzTitanReader closing = reader;
            reader = null;
            owner = null;
            try {
                closing.close();
            } finally {
                releaseUsb();
            }
        }
        if (hadSample) publish(null);
    }

    @Override public void onDestroy() {
        stopping = true;
        latest = null;
        io.execute(() -> {
            try {
                disconnect("Bike+ service closed");
            } finally {
                listeners.kill();
            }
        });
        io.shutdown();
        super.onDestroy();
    }
}
