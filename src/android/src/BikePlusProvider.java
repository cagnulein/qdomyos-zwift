package org.cagnulen.qdomyoszwift;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.RemoteException;

import org.afferfree.QzBikePlusService;
import org.afferfree.client.AfferFree;
import org.afferfree.client.IAfferFree;
import org.afferfree.protocol.QzTitanReader;

/** Selects a single Bike+ source. All Binder reads run on the existing sensor worker. */
final class BikePlusProvider implements ServiceConnection {
    private final Context context;
    private final Intent target;
    private boolean bound;
    private boolean closed;
    private volatile IAfferFree reader;

    static BikePlusProvider external(Context context) {
        Intent target = QzBikePlusService.externalProvider(context);
        return target == null ? null : new BikePlusProvider(context, target);
    }

    static BikePlusProvider local(Context context) {
        if (Build.VERSION.SDK_INT < 24) return null;
        UsbManager usb = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        if (QzTitanReader.find(usb) == null) return null;
        Intent target = new Intent(AfferFree.ACTION_EQUIPMENT).setClass(context, QzBikePlusService.class);
        return new BikePlusProvider(context, target);
    }

    private BikePlusProvider(Context context, Intent target) {
        this.context = context.getApplicationContext();
        this.target = target;
    }

    synchronized boolean bind() {
        if (closed) return false;
        try {
            bound = context.bindService(target, this, Context.BIND_AUTO_CREATE);
            if (bound) QLog.i("BikePlusProvider", "Using " + (target.getPackage() == null
                    ? "embedded AfferFree" : target.getPackage()));
            return bound;
        } catch (SecurityException error) {
            QLog.w("BikePlusProvider", "AfferFree provider unavailable", error);
            return false;
        }
    }

    @Override public synchronized void onServiceConnected(ComponentName name, IBinder binder) {
        if (closed) return;
        reader = IAfferFree.Stub.asInterface(binder);
    }

    @Override public void onServiceDisconnected(ComponentName name) { reader = null; }
    @Override public synchronized void onBindingDied(ComponentName name) {
        unbind();
        bind();
    }

    @Override public synchronized void onNullBinding(ComponentName name) { unbind(); }

    Bundle latest() {
        IAfferFree current = reader;
        if (current == null) return null;
        try {
            Bundle metric = current.getLatest();
            if (!AfferFree.isFresh(metric) || !AfferFree.BIKE_PLUS.equals(metric.getString(AfferFree.MACHINE)) ||
                    !metric.containsKey(AfferFree.WATTS) || !metric.containsKey(AfferFree.RPM) ||
                    !metric.containsKey(AfferFree.RESISTANCE)) return null;
            double watts = metric.getDouble(AfferFree.WATTS);
            int rpm = metric.getInt(AfferFree.RPM);
            int resistance = metric.getInt(AfferFree.RESISTANCE);
            return Double.isNaN(watts) || Double.isInfinite(watts) || watts < 0 || watts > 2500 ||
                    rpm < 0 || rpm > 250 || resistance < 0 || resistance > 100 ? null : metric;
        } catch (RemoteException | RuntimeException error) {
            return null;
        }
    }

    synchronized void close() {
        closed = true;
        unbind();
    }

    private void unbind() {
        if (bound) {
            bound = false;
            context.unbindService(this);
        }
        reader = null;
    }
}
