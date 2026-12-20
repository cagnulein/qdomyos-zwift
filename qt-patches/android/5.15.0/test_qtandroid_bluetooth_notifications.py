#!/usr/bin/env python3
"""Run the production notification-drain method on the host JVM with API doubles.

This covers queue/error handling, not Android Binder or Bluetooth hardware.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / 'qtconnectivity/src/android/bluetooth/src/org/qtproject/qt5/android/bluetooth/QtBluetoothLEServer.java'
text = SOURCE.read_text()
start = text.index('    private synchronized void sendNextNotificationOrIndication() {')
end = text.index('\n    /*', start)
method = text[start:end]
harness = r'''
import java.util.*;
public class NotificationTest {
    static final String TAG = "test";
    static class Log { static void w(String tag, String message) {} }
    static class DeadObjectException extends Exception {}
    static class BluetoothGattDescriptor {
        static final byte[] ENABLE_NOTIFICATION_VALUE = {1, 0};
        static final byte[] ENABLE_INDICATION_VALUE = {2, 0};
    }
    static class BluetoothGattServer {
        int calls, closes;
        int mode;
        boolean notifyCharacteristicChanged(Object device, Object characteristic, boolean confirm) {
            ++calls;
            if (mode == 1) throw new RuntimeException(new DeadObjectException());
            if (mode == 2) throw new SecurityException("unexpected permission failure");
            return mode != 3;
        }
        void close() {
            ++closes;
            if (mode == 1) throw new RuntimeException(new DeadObjectException());
        }
    }
    static class ClientCharacteristicManager {
        byte[] valueFor(Object characteristic, Object device) {
            return BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE;
        }
    }
    static class ClientCharacteristicNotificationManager {
        static class Notification { Object characteristic = new Object(); Object device = new Object(); }
        Deque<Notification> queue = new ArrayDeque<>();
        boolean sending;
        void add() { queue.add(new Notification()); }
        Notification popNotification() {
            if (sending || queue.isEmpty()) return null;
            sending = true;
            return queue.remove();
        }
        void sendComplete() { sending = false; }
        void clear() { queue.clear(); sending = false; }
    }
    BluetoothGattServer mGattServer;
    Object mGattServerListener;
    ClientCharacteristicManager clientCharacteristicManager = new ClientCharacteristicManager();
    ClientCharacteristicNotificationManager clientCharacteristicNotificationManager = new ClientCharacteristicNotificationManager();
    METHOD
    static void require(boolean value) { if (!value) throw new AssertionError(); }
    public static void main(String[] args) {
        NotificationTest t = new NotificationTest();
        t.clientCharacteristicNotificationManager.add();
        t.sendNextNotificationOrIndication();
        require(t.clientCharacteristicNotificationManager.queue.isEmpty());
        t.mGattServer = new BluetoothGattServer();
        t.clientCharacteristicNotificationManager.add();
        t.clientCharacteristicNotificationManager.add();
        t.sendNextNotificationOrIndication();
        require(t.mGattServer.calls == 1); // Wait for completion before draining more.
        t.clientCharacteristicNotificationManager.sendComplete();
        t.sendNextNotificationOrIndication();
        require(t.mGattServer.calls == 2);
        t.clientCharacteristicNotificationManager.clear();
        t.mGattServer.mode = 3;
        t.clientCharacteristicNotificationManager.add();
        t.clientCharacteristicNotificationManager.add();
        t.sendNextNotificationOrIndication();
        require(t.mGattServer.calls == 4 && !t.clientCharacteristicNotificationManager.sending);
        BluetoothGattServer dead = t.mGattServer;
        dead.mode = 1;
        t.mGattServerListener = new Object();
        ClientCharacteristicManager staleSubscriptions = t.clientCharacteristicManager;
        t.clientCharacteristicNotificationManager.add();
        t.clientCharacteristicNotificationManager.add();
        t.sendNextNotificationOrIndication();
        require(dead.calls == 5 && dead.closes == 1);
        require(t.mGattServer == null && t.mGattServerListener == null);
        require(t.clientCharacteristicNotificationManager.queue.isEmpty());
        require(!t.clientCharacteristicNotificationManager.sending);
        require(staleSubscriptions != t.clientCharacteristicManager);
        t.sendNextNotificationOrIndication(); // Late callback after service death.
        require(dead.calls == 5);
        t.mGattServer = new BluetoothGattServer();
        t.sendNextNotificationOrIndication();
        require(t.mGattServer.calls == 0); // Never replay stale notifications.
        t.clientCharacteristicNotificationManager.add();
        t.sendNextNotificationOrIndication();
        require(t.mGattServer.calls == 1);
        t.clientCharacteristicNotificationManager.clear();
        t.mGattServer.mode = 2;
        t.clientCharacteristicNotificationManager.add();
        boolean propagated = false;
        try { t.sendNextNotificationOrIndication(); }
        catch (SecurityException expected) { propagated = true; }
        require(propagated); // Do not hide unrelated programming/permission failures.
    }
}
'''.replace('    METHOD', method)
with tempfile.TemporaryDirectory() as tmp:
    directory = Path(tmp)
    source = directory / 'NotificationTest.java'
    source.write_text(harness)
    subprocess.run(['javac', '-source', '8', '-target', '8', '-d', tmp, str(source)], check=True)
    subprocess.run(['java', '-cp', tmp, 'NotificationTest'], check=True)
print('Qt Bluetooth notification recovery: null, success, rejected, dead service, fresh server, unrelated exception passed')
