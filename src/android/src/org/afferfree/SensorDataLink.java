// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ee5582242c33463835965548d3de5088675b8a60; see assets/licenses/AfferFree.txt.
package org.afferfree;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.content.pm.ResolveInfo;
import android.os.Bundle;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.Message;
import android.os.Messenger;
import android.os.RemoteException;
import android.os.SystemClock;

import org.afferfree.client.AfferFree;
import org.afferfree.protocol.V1;
import org.afferfree.protocol.V1Session;
import org.afferfree.protocol.V1Status;

import java.io.IOException;
import java.net.SocketTimeoutException;
import java.util.Locale;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

/** One original Bike sensor session. Only the service I/O thread binds, polls and unbinds. */
final class SensorDataLink implements ServiceConnection, AutoCloseable {
    private static final String PACKAGE = "com.peloton.service.SensorData";
    private static final ComponentName SERVICE = new ComponentName(PACKAGE, "com.peloton.sensor.SensorService");
    private static final int READ_ONCE = 12, RESPONSE = 14;
    private static final int BIND_MS = 3000;
    private final Context context;
    private final CompletableFuture<Messenger> connected = new CompletableFuture<>();
    private final Messenger replies = new Messenger(new Handler(Looper.getMainLooper(), this::receive));
    private final String sessionId = UUID.randomUUID().toString();
    private final Map<String, CompletableFuture<String>> pending = new ConcurrentHashMap<>();
    private long round, deadline;
    private boolean bound, separateFields;
    private Messenger remote;
    private volatile IOException failure;

    SensorDataLink(Context context) { this.context = context; }

    // The same service package can ship on equipment that does not use the original Bike protocol.
    static boolean supports(String model) {
        if (model == null) return false;
        String value = model.toUpperCase(Locale.ROOT);
        if (value.startsWith("PLTN-")) value = value.substring(5);
        int suffix = value.indexOf('-');
        if (suffix >= 0) {
            String version = value.substring(suffix + 1);
            if (version.isEmpty()) return false;
            for (int i = 0; i < version.length(); i++) {
                if (version.charAt(i) < '0' || version.charAt(i) > '9') return false;
            }
            value = value.substring(0, suffix);
        }
        return "RB1VO".equals(value) || "RB1VQ".equals(value);
    }

    static Intent intent() {
        return new Intent("android.intent.action.peloton.SensorData")
                .addCategory("com.peloton.sensor.category.BIKE").setComponent(SERVICE);
    }

    static boolean available(Context context) {
        ResolveInfo resolved = context.getPackageManager().resolveService(intent(), 0);
        return resolved != null && resolved.serviceInfo != null && resolved.serviceInfo.exported;
    }

    void connect() throws IOException {
        try {
            bound = true;
            if (!context.bindService(intent(), this, Context.BIND_AUTO_CREATE)) {
                throw new IOException("Cannot bind Bike SensorData");
            }
        } catch (SecurityException e) {
            throw new IOException("Bike SensorData access denied", e);
        }
        remote = await(connected, BIND_MS, "binding");
    }

    @Override public void onServiceConnected(ComponentName name, IBinder binder) {
        try {
            if (!SERVICE.equals(name) || !"android.os.IMessenger".equals(binder.getInterfaceDescriptor())) {
                fail("Unexpected Bike SensorData interface");
                return;
            }
            connected.complete(new Messenger(binder));
        } catch (RemoteException e) {
            fail("Bike SensorData disconnected");
        }
    }

    @Override public void onServiceDisconnected(ComponentName name) { fail("Bike SensorData disconnected"); }
    @Override public void onBindingDied(ComponentName name) { fail("Bike SensorData binding lost"); }
    @Override public void onNullBinding(ComponentName name) { fail("Bike SensorData unavailable"); }

    // Service teardown can interrupt a bind or a read without waiting on the Android main thread.
    void cancel() { fail("Bike SensorData closed"); }

    private void fail(String message) {
        IOException error = new IOException(message);
        failure = error;
        connected.completeExceptionally(error);
        for (CompletableFuture<String> reply : pending.values()) reply.completeExceptionally(error);
    }

    private boolean receive(Message message) {
        if (message.what != RESPONSE || failure != null) return true;
        try {
            Bundle data = message.getData();
            String id = data.getString("requestId");
            CompletableFuture<String> reply = id == null ? null : pending.get(id);
            if (reply != null) reply.complete(data.getString("responseHexString"));
        } catch (RuntimeException e) {
            fail("Invalid SensorData message");
        }
        return true;
    }

    boolean canRetry() { return failure == null && remote != null && !Thread.currentThread().isInterrupted(); }

    V1Status poll() throws IOException {
        round++;
        deadline = SystemClock.elapsedRealtime() + AfferFree.SENSOR_DATA_MAX_AGE_MS;
        boolean batch = separateFields;
        separateFields = false; // Any failed batch retries sequentially with a new round/deadline.
        try {
            // Learn the reply format first. A combined frame needs only the cadence request.
            // For a known four-frame sensor, queue one round so the serial reader needn't
            // wait for an extra Messenger round trip between each measurement.
            if (batch) {
                request(V1.Query.RPM);
                request(V1.Query.POWER);
                request(V1.Query.ADC);
                request(V1.Query.RESISTANCE);
            }
            V1Status result = V1Session.readRound(this::query);
            if (failure != null) throw failure;
            if (SystemClock.elapsedRealtime() >= deadline) throw new SocketTimeoutException("Stale SensorData round");
            separateFields = result.adc >= 0;
            return result;
        } finally {
            pending.clear();
        }
    }

    private String id(V1.Query query) { return sessionId + "-" + round + "-" + query.name(); }

    private CompletableFuture<String> request(V1.Query query) throws IOException {
        if (SystemClock.elapsedRealtime() >= deadline) throw new SocketTimeoutException("Stale SensorData round");
        CompletableFuture<String> reply = new CompletableFuture<>();
        String id = id(query);
        pending.put(id, reply);
        if (failure != null) throw failure;
        if (remote == null) throw new IOException("Bike SensorData offline");
        Message message = Message.obtain(null, READ_ONCE);
        message.getData().putString("requestId", id);
        message.getData().putString("command", command(query));
        message.replyTo = replies;
        try {
            remote.send(message);
        } catch (RemoteException e) {
            fail("Bike SensorData disconnected");
            throw failure;
        }
        return reply;
    }

    private byte[] query(V1.Query query) throws IOException {
        CompletableFuture<String> reply = pending.get(id(query));
        if (reply == null) reply = request(query);
        return frame(await(reply, deadline - SystemClock.elapsedRealtime(), query.name()));
    }

    // No caller-provided bytes, repeating requests, calibration writes or motor commands.
    private static String command(V1.Query query) {
        byte[] bytes = query.request();
        return String.format(Locale.ROOT, "%02X,%02X,%02X,%02X", bytes[0], bytes[1], bytes[2], bytes[3]);
    }

    static byte[] frame(String hex) throws IOException {
        if (hex == null || "TIME_OUT".equals(hex)) throw new SocketTimeoutException("No SensorData reply. Bike serial port may be busy");
        if (hex.length() > 96) throw new V1Session.RejectedFrameException("Oversized SensorData reply", null);
        java.util.StringTokenizer fields = new java.util.StringTokenizer(hex, ", \t\r\n");
        int count = fields.countTokens();
        if (count < 8 || count > 11) throw new V1Session.RejectedFrameException("Invalid SensorData frame size", null);
        byte[] bytes = new byte[count];
        for (int i = 0; i < count; i++) {
            String field = fields.nextToken();
            if (field.length() != 2) throw new V1Session.RejectedFrameException("Invalid SensorData byte", null);
            int hi = Character.digit(field.charAt(0), 16);
            int lo = Character.digit(field.charAt(1), 16);
            if (hi < 0 || lo < 0) throw new V1Session.RejectedFrameException("Invalid SensorData hex", null);
            bytes[i] = (byte) (hi * 16 + lo);
        }
        return bytes;
    }

    private static <T> T await(CompletableFuture<T> future, long timeout, String operation) throws IOException {
        try {
            return future.get(timeout, TimeUnit.MILLISECONDS);
        } catch (TimeoutException e) {
            throw new SocketTimeoutException("Bike SensorData timeout (" + operation + "). Serial port may be busy");
        } catch (ExecutionException e) {
            throw new IOException(e.getCause().getMessage(), e.getCause());
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException("Bike SensorData interrupted", e);
        }
    }

    @Override public void close() {
        cancel();
        if (bound) {
            bound = false;
            try {
                context.unbindService(this);
            } catch (IllegalArgumentException ignored) {
                // Android can remove a rejected binding before the client releases it.
            }
        }
    }
}
