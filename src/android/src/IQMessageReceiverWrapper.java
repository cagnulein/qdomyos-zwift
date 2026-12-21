package org.cagnulen.qdomyoszwift;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

import com.garmin.android.connectiq.IQDevice;

import android.os.Build;
import android.os.SystemClock;
import android.os.Bundle;

import org.cagnulen.qdomyoszwift.QLog;

public class IQMessageReceiverWrapper extends BroadcastReceiver {
    private final BroadcastReceiver receiver;
    private static final String TAG = "IQMessageReceiverWrapper: ";
    private static final String INCOMING = "com.garmin.android.connectiq.INCOMING_MESSAGE";
    private static final String REMOTE_DEVICE = "com.garmin.android.connectiq.EXTRA_REMOTE_DEVICE";
    private static final String APPLICATION_ID = "com.garmin.android.connectiq.EXTRA_APPLICATION_ID";
    private static final String PAYLOAD = "com.garmin.android.connectiq.EXTRA_PAYLOAD";

    private GarminIncomingMessageCompatibility compatibility;
    private GarminIncomingMessageCompatibility.Mode lastMode;
    private long registrationGeneration = -1;

    public IQMessageReceiverWrapper(BroadcastReceiver receiver) {
        this.receiver = receiver;
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        GarminIncomingMessageCompatibility.Mode incomingMode = null;
        try {
            QLog.d(TAG, "=== GARMIN INTENT DEBUG START ===");
            QLog.d(TAG, "Action: " + intent.getAction());

            // Log all extras in the intent
            if (intent.getExtras() != null) {
                QLog.d(TAG, "Extras bundle: " + intent.getExtras());
                try {
                    for (String key : intent.getExtras().keySet()) {
                        Object value = intent.getExtras().get(key);
                        QLog.d(TAG, "  Extra[" + key + "] = " + value + " (type: " + (value != null ? value.getClass().getName() : "null") + ")");
                    }
                } catch (Exception e) {
                    QLog.e(TAG, "Error iterating extras: " + e.toString());
                }
            } else {
                QLog.d(TAG, "No extras in intent");
            }

            // Process known actions
            if ("com.garmin.android.connectiq.SEND_MESSAGE_STATUS".equals(intent.getAction())) {
                QLog.d(TAG, "Processing SEND_MESSAGE_STATUS");
                replaceIQDeviceById(intent, "com.garmin.android.connectiq.EXTRA_REMOTE_DEVICE");
            } else if ("com.garmin.android.connectiq.OPEN_APPLICATION".equals(intent.getAction())) {
                QLog.d(TAG, "Processing OPEN_APPLICATION");
                replaceIQDeviceById(intent, "com.garmin.android.connectiq.EXTRA_OPEN_APPLICATION_DEVICE");
            } else if ("com.garmin.android.connectiq.DEVICE_STATUS".equals(intent.getAction())) {
                QLog.d(TAG, "Processing DEVICE_STATUS");
                replaceIQDeviceById(intent, "com.garmin.android.connectiq.EXTRA_REMOTE_DEVICE");
            } else if (INCOMING.equals(intent.getAction())) {
                QLog.d(TAG, "Processing INCOMING_MESSAGE");
                incomingMode = selectIncomingMode(intent);
                if (incomingMode != null) {
                    // The SDK gets exactly one fresh broadcast. Copy it before
                    // applying the historical workaround; do not mutate the
                    // original broadcast or its UUID/payload.
                    intent = new Intent(intent);
                    if (incomingMode == GarminIncomingMessageCompatibility.Mode.LEGACY_LONG) {
                        replaceIQDeviceById(intent, REMOTE_DEVICE);
                    }
                } else {
                    // Unrelated apps/devices, already-Long intents and older
                    // or malformed messages retain the historical behavior.
                    replaceIQDeviceById(intent, REMOTE_DEVICE);
                }
            } else {
                QLog.d(TAG, "Unknown action, no processing");
            }

            QLog.d(TAG, "Calling wrapped receiver.onReceive()");
            receiver.onReceive(context, intent);
            QLog.d(TAG, "=== GARMIN INTENT DEBUG END (success) ===");

        } catch (Exception e) {
            if (incomingMode != null) {
                compatibility.receiverThrew();
            }
            QLog.e(TAG, "=== EXCEPTION in wrapper (BEFORE or DURING receiver call) ===");
            QLog.e(TAG, "Exception type: " + e.getClass().getName());
            QLog.e(TAG, "Exception message: " + e.getMessage());
            QLog.e(TAG, "Stack trace:", e);
            QLog.e(TAG, "=== GARMIN INTENT DEBUG END (error) ===");
        }
    }

    private GarminIncomingMessageCompatibility.Mode selectIncomingMode(Intent intent) {
        try {
            Bundle extras = intent.getExtras();
            if (extras == null) return null;
            Object remote = extras.get(REMOTE_DEVICE);
            Object appId = extras.get(APPLICATION_ID);
            Object payload = extras.get(PAYLOAD);
            // Only choose between representations of an actual IQDevice for
            // the registered QZ app/watch. In particular, never turn an
            // existing Long into a synthetic IQDevice.
            if (!(remote instanceof IQDevice)
                    || !(appId instanceof String)
                    || !(payload instanceof byte[]) || ((byte[]) payload).length == 0
                    || !GarminIncomingMessageCompatibility.sameAppId((String) appId, Garmin.WATCH_APP_ID)) {
                return null;
            }
            long registered = Garmin.getRegisteredWatchId();
            if (registered == -1 || ((IQDevice) remote).getDeviceIdentifier() != registered) return null;

            long generation = Garmin.getAppRegistrationGeneration();
            if (compatibility == null || registrationGeneration != generation) {
                compatibility = new GarminIncomingMessageCompatibility(Build.VERSION.SDK_INT);
                registrationGeneration = generation;
                lastMode = null;
            }
            GarminIncomingMessageCompatibility.Mode mode = compatibility.next(
                    Garmin.getSuccessfulAppCallbackCount(), SystemClock.elapsedRealtime());
            if (mode != lastMode) {
                QLog.d(TAG, "Garmin incoming compatibility: " + lastMode + " -> " + mode);
                lastMode = mode;
            }
            return mode;
        } catch (Exception e) {
            QLog.e(TAG, "Garmin incoming compatibility check failed; retaining legacy path", e);
            return null;
        }
    }

    private static void replaceIQDeviceById(Intent intent, String extraName) {
        try {
            QLog.d(TAG, "  Attempting to get Parcelable for extra: " + extraName);
            IQDevice device = intent.getParcelableExtra(extraName);
            if (device != null) {
                QLog.d(TAG, "  Found IQDevice: " + device.getFriendlyName() + " (ID: " + device.getDeviceIdentifier() + ")");
                long deviceId = device.getDeviceIdentifier();
                intent.putExtra(extraName, deviceId);
                QLog.d(TAG, "  Replaced IQDevice with Long ID: " + deviceId);
            } else {
                QLog.d(TAG, "  Extra '" + extraName + "' is null or not an IQDevice");
            }
        } catch (ClassCastException e) {
            QLog.d(TAG, "  ClassCastException for '" + extraName + "': " + e.toString());
            QLog.d(TAG, "  (Extra is already a Long, probably on simulator)");
        } catch (Exception e) {
            QLog.e(TAG, "  Unexpected exception in replaceIQDeviceById: " + e.toString());
            QLog.e(TAG, "  Stack trace:", e);
        }
    }


}
