package org.cagnulen.qdomyoszwift;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

import com.garmin.android.connectiq.IQDevice;

import android.os.Build;
import android.os.SystemClock;

import org.cagnulen.qdomyoszwift.QLog;

public class IQMessageReceiverWrapper extends BroadcastReceiver {
    private final BroadcastReceiver receiver;
    private static final String TAG = "IQMessageReceiverWrapper: ";
    private static final String INCOMING = "com.garmin.android.connectiq.INCOMING_MESSAGE";
    private static final String REMOTE_DEVICE = "com.garmin.android.connectiq.EXTRA_REMOTE_DEVICE";
    private static final String APPLICATION_ID = "com.garmin.android.connectiq.EXTRA_APPLICATION_ID";
    private static final String PAYLOAD = "com.garmin.android.connectiq.EXTRA_PAYLOAD";

    // One finite diagnostic run per receiver, confined to the affected Android
    // version and the registered QZ app/watch. Unrelated broadcasts retain the
    // existing workaround, and a working receiver never needs to rotate modes.
    private GarminIncomingMessageDiagnostics diagnostics = new GarminIncomingMessageDiagnostics();
    private GarminIncomingMessageDiagnostics.Mode lastMode;
    private boolean lastConfirmed;
    private boolean registrationFallbackAttempted;
    private boolean installedRegistrationActive;
    private boolean exhaustionLogged;

    public IQMessageReceiverWrapper(BroadcastReceiver receiver) {
        this.receiver = receiver;
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        GarminIncomingMessageDiagnostics.Mode diagnosticMode = null;
        long callbacksBefore = Garmin.getAppCallbackCount();
        long successesBefore = Garmin.getSuccessfulAppCallbackCount();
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
                        if ("com.garmin.android.connectiq.EXTRA_PAYLOAD".equals(key) && value instanceof byte[]) {
                            QLog.d(TAG, "  Incoming payload length: " + ((byte[]) value).length + " bytes");
                        }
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
                if (isEligibleForDiagnostics(intent)) {
                    diagnosticMode = chooseMode();
                    // No replay or mutation of the original broadcast; the SDK
                    // sees exactly one representation of each real message.
                    intent = new Intent(intent);
                    if (diagnosticMode.convertDevice) replaceIQDeviceById(intent, REMOTE_DEVICE);
                    if (diagnosticMode.appIdFormat != GarminIncomingMessageDiagnostics.AppIdFormat.AS_RECEIVED) {
                        String originalId = intent.getStringExtra(APPLICATION_ID);
                        String formattedId = GarminIncomingMessageDiagnostics.formatAppId(
                            originalId, diagnosticMode.appIdFormat);
                        intent.putExtra(APPLICATION_ID, formattedId);
                    }
                    Object actualRemote = intent.getExtras().get(REMOTE_DEVICE);
                    QLog.d(TAG, "Diagnostic dispatch: mode=" + diagnosticMode
                        + ", actual device extra type=" + (actualRemote != null ? actualRemote.getClass().getName() : "null")
                        + ", registration=" + (installedRegistrationActive ? "installed IQApp" : "constructed IQApp")
                        + ", attempt=" + diagnostics.attempts()
                        + ", app ID=" + intent.getStringExtra(APPLICATION_ID)
                        + ", callbacks before=" + callbacksBefore
                        + ", successes before=" + successesBefore);
                } else {
                    replaceIQDeviceById(intent, REMOTE_DEVICE);
                }
            } else {
                QLog.d(TAG, "Unknown action, no processing");
            }

            QLog.d(TAG, "Calling wrapped receiver.onReceive(): " + receiver.getClass().getName());
            receiver.onReceive(context, intent);
            if (diagnosticMode != null) {
                QLog.d(TAG, "Diagnostic return: mode=" + diagnosticMode
                    + ", synchronous callback delta=" + (Garmin.getAppCallbackCount() - callbacksBefore)
                    + ", synchronous success delta=" + (Garmin.getSuccessfulAppCallbackCount() - successesBefore)
                    + " (asynchronous callbacks evaluated before the next broadcast)");
            }
            QLog.d(TAG, "=== GARMIN INTENT DEBUG END (success) ===");

        } catch (Exception e) {
            if (diagnosticMode != null) {
                diagnostics.receiverThrew();
                QLog.d(TAG, "Diagnostic mode threw: " + diagnosticMode
                    + "; advance on next fresh message unless a success callback arrives");
            }
            QLog.e(TAG, "=== EXCEPTION in wrapper (BEFORE or DURING receiver call) ===");
            QLog.e(TAG, "Exception type: " + e.getClass().getName());
            QLog.e(TAG, "Exception message: " + e.getMessage());
            QLog.e(TAG, "Stack trace:", e);
            QLog.e(TAG, "=== GARMIN INTENT DEBUG END (error) ===");
        }
    }

    private boolean isEligibleForDiagnostics(Intent intent) {
        if (Build.VERSION.SDK_INT != 30) return false;
        try {
            if (intent.getExtras() == null) return false;
            Object remote = intent.getExtras().get(REMOTE_DEVICE);
            Object appId = intent.getExtras().get(APPLICATION_ID);
            Object payload = intent.getExtras().get(PAYLOAD);
            long registered = Garmin.getRegisteredDeviceId();
            Long received = remote instanceof IQDevice ? Long.valueOf(((IQDevice) remote).getDeviceIdentifier())
                : remote instanceof Long ? (Long) remote : null;
            boolean deviceMatches = received != null && received == registered && registered != -1;
            boolean appMatches = appId instanceof String
                && GarminIncomingMessageDiagnostics.sameAppId((String) appId, Garmin.WATCH_APP_ID);
            boolean usablePayload = payload instanceof byte[] && ((byte[]) payload).length > 0;
            QLog.d(TAG, "Diagnostic identity: registered=" + registered + ", incoming=" + received
                + ", signed 32-bit view=" + (received != null ? received.intValue() : "null")
                + ", device matches=" + deviceMatches + ", app matches=" + appMatches
                + ", non-empty byte payload=" + usablePayload);
            // The alternate device representation requires an actual IQDevice.
            return deviceMatches && appMatches && usablePayload && remote instanceof IQDevice;
        } catch (Exception e) {
            QLog.e(TAG, "Diagnostic identity unavailable; using legacy path", e);
            return false;
        }
    }

    private GarminIncomingMessageDiagnostics.Mode chooseMode() {
        long successes = Garmin.getSuccessfulAppCallbackCount();
        long now = SystemClock.elapsedRealtime();
        GarminIncomingMessageDiagnostics.Mode mode = diagnostics.next(successes, now);
        if (diagnostics.isExhausted() && !registrationFallbackAttempted) {
            registrationFallbackAttempted = true;
            QLog.d(TAG, "All constructed-IQApp modes exhausted; testing SDK-returned IQApp registration");
            if (Garmin.tryRegisterInstalledAppForDiagnostics()) {
                installedRegistrationActive = true;
                diagnostics = new GarminIncomingMessageDiagnostics();
                mode = diagnostics.next(Garmin.getSuccessfulAppCallbackCount(), now);
                lastMode = null;
                lastConfirmed = false;
            }
        }
        if (diagnostics.isExhausted() && !exhaustionLogged) {
            exhaustionLogged = true;
            if (installedRegistrationActive) {
                Garmin.restoreConstructedAppForDiagnostics();
                installedRegistrationActive = false;
            }
            QLog.d(TAG, "Garmin diagnostic scenarios exhausted; restored legacy Long path; "
                + "callbacks=" + Garmin.getAppCallbackCount()
                + ", successes=" + Garmin.getSuccessfulAppCallbackCount());
        }
        if (mode != lastMode) {
            QLog.d(TAG, "Diagnostic mode transition: " + lastMode + " -> " + mode);
            lastMode = mode;
            lastConfirmed = false;
        }
        if (diagnostics.isConfirmed() && !lastConfirmed) {
            QLog.d(TAG, "Diagnostic mode observed successful callback: " + mode
                + " (possibly asynchronous; retaining this mode)");
            lastConfirmed = true;
        }
        return mode;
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
