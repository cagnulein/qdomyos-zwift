package org.afferfree;

import android.app.Service;
import android.content.Intent;
import android.os.Binder;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.SystemClock;
import org.afferfree.client.AfferFree;
import org.afferfree.protocol.V1Status;
import org.cagnulen.qdomyoszwift.PelotonClassicProviders;
import org.cagnulen.qdomyoszwift.QLog;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

/** Private, bind-only Classic reader. Its lifetime follows QZ's equipment session. */
public final class QzClassicSensorService extends Service {
    // A replacement service waits for the previous worker's finally block to release its binding.
    private static final ExecutorService IO = Executors.newSingleThreadExecutor(task -> {
        Thread thread = new Thread(task, "QZ Classic SensorData"); thread.setDaemon(true); return thread;
    });
    private Future<?> worker;
    private volatile boolean stopped;
    private boolean stopAttempted;
    private volatile Bundle latest;
    private volatile SensorDataLink link;
    private volatile PassiveBikeBinding passive;
    private volatile String error = "Connecting to Classic sensors";

    public final class Local extends Binder {
        public Bundle getLatest() {
            Bundle value = latest;
            return AfferFree.isFresh(value) ? new Bundle(value) : null;
        }
        public String getConnectionError() { return error; }
    }

    @Override public IBinder onBind(Intent intent) { return new Local(); }
    @Override public void onCreate() {
        super.onCreate();
        worker = IO.submit(this::read);
    }

    private void read() {
        boolean goodLink = false;
        long sequence = 0;
        int retry = 1000;
        try {
            while (!stopped && !Thread.currentThread().isInterrupted()) {
                int delay = 50;
                try {
                    // A provider installed during a ride must get exclusive access, too.
                    if (PelotonClassicProviders.find(this) != null) {
                        if (passive != null) { passive.close(); passive = null; }
                        throw new IOException("External equipment provider available");
                    }
                    if (!SensorDataLink.supports(Build.MODEL)) {
                        throw new IOException("Unsupported Classic tablet model: " + Build.MODEL);
                    }
                    if (link == null) {
                        if (!SensorDataLink.available(this)) throw new IOException("Classic SensorData service unavailable");
                        if (passive == null && !stopAttempted) {
                            passive = new PassiveBikeBinding(getApplicationContext());
                            if (passive.bind()) Thread.sleep(PassiveBikeBinding.PROBE_MS);
                        }
                        link = new SensorDataLink(getApplicationContext());
                        if (stopped) break;
                        link.connect();
                    }
                    V1Status reading;
                    try { reading = pollOnce(); }
                    catch (IOException firstFailure) {
                        if (!goodLink || !link.canRetry()) throw firstFailure;
                        Thread.sleep(50);
                        reading = pollOnce();
                    }
                    goodLink = true;
                    if (stopped) break;
                    if (passive != null) passive.receivedReading();
                    Bundle data = new Bundle();
                    data.putString(AfferFree.MACHINE, AfferFree.BIKE);
                    data.putString(AfferFree.SOURCE, AfferFree.SENSOR_DATA);
                    data.putLong(AfferFree.RECEIVED_MS, SystemClock.elapsedRealtime());
                    data.putLong(AfferFree.SEQUENCE, ++sequence);
                    data.putDouble(AfferFree.WATTS, reading.watts());
                    data.putInt(AfferFree.RPM, reading.rpm);
                    data.putInt(AfferFree.RESISTANCE, reading.resistance);
                    if (reading.adc >= 0) data.putInt(AfferFree.ADC, reading.adc);
                    latest = data;
                    error = null;
                    retry = 1000;
                } catch (IOException | RuntimeException failure) {
                    latest = null;
                    error = failure.getMessage();
                    QLog.w("PelotonClassic", "Internal reader: " + error);
                    closeLink();
                    goodLink = false;
                    delay = retry;
                    retry = Math.min(8000, retry * 2);
                }
                Thread.sleep(delay);
            }
        } catch (InterruptedException cancelled) {
            Thread.currentThread().interrupt();
        } finally {
            latest = null;
            closeLink();
            if (passive != null) passive.close();
        }
    }

    private V1Status pollOnce() throws IOException {
        try { return link.poll(); }
        catch (IOException failure) {
            // Only completed failed polls count toward the one passive Affernet stop.
            // Binding/startup errors, cancellation and Binder death are separate lifecycle events.
            if (link.canRetry() && passive != null && passive.missedReading()) stopAttempted = true;
            throw failure;
        }
    }

    private void closeLink() {
        SensorDataLink current = link;
        link = null;
        if (current != null) current.close();
    }

    @Override public void onDestroy() {
        stopped = true;
        latest = null;
        SensorDataLink current = link;
        if (current != null) current.cancel();
        PassiveBikeBinding stock = passive;
        if (stock != null) stock.cancel();
        if (worker != null) worker.cancel(true);
        super.onDestroy();
    }
}
