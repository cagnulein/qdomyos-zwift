// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a; see assets/licenses/AfferFree.txt.
package org.afferfree;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.IBinder;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * Keep the stock service alive so a launcher rebind needn't probe the original Bike's
 * serial port again. Only the I/O thread binds, counts missed rounds and releases.
 */
final class PassiveBikeBinding implements ServiceConnection, AutoCloseable {
    static final int PROBE_MS = 2000;
    private static final String PACKAGE = "com.onepeloton.affernetservice";
    private static final ComponentName SERVICE = new ComponentName(PACKAGE, PACKAGE + ".AffernetService");
    private final Context context;
    private final CountDownLatch ready = new CountDownLatch(1);
    private boolean bound;
    private volatile boolean connected;
    private int misses;

    PassiveBikeBinding(Context context) { this.context = context; }

    private static Intent intent() {
        // AfferFree advertises the same action. Always target the stock component explicitly.
        return new Intent("com.onepeloton.affernetservice.IV1Interface").setComponent(SERVICE);
    }

    boolean bind() {
        bound = true;
        try {
            // Wait on the service I/O worker. Android delivers the callback on the main thread.
            if (context.bindService(intent(), this, Context.BIND_AUTO_CREATE)
                    && ready.await(2, TimeUnit.SECONDS) && connected) return true;
        } catch (SecurityException ignored) {
            // SensorData works independently on tablets without access to the stock service.
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
        }
        close();
        return false;
    }

    @Override public void onServiceConnected(ComponentName name, IBinder binder) {
        // Never transact with this binder or register a sensor callback.
        connected = SERVICE.equals(name);
        ready.countDown();
    }

    @Override public void onServiceDisconnected(ComponentName name) { cancel(); }
    @Override public void onBindingDied(ComponentName name) { cancel(); }
    @Override public void onNullBinding(ComponentName name) { cancel(); }

    void cancel() {
        connected = false;
        ready.countDown();
    }

    void receivedReading() {
        if (!connected) close();
        misses = 0;
    }

    /** Keep the first miss across a reconnect. Return true only on the one stop attempt. */
    boolean missedReading() {
        if (!bound) return false;
        if (!connected) {
            close();
            return false;
        }
        if (++misses < 2) return false;
        // Release our own binding first. Other clients may still keep the service alive.
        close();
        try {
            context.stopService(intent());
        } catch (SecurityException ignored) {
            // A denied stop must not block the normal SensorData retry.
        }
        return true;
    }

    @Override public void close() {
        if (!bound) return;
        bound = false;
        try {
            context.unbindService(this);
        } catch (IllegalArgumentException ignored) {
            // Android can discard a rejected binding before it is released.
        }
    }
}
