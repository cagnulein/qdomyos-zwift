package org.cagnulen.qdomyoszwift;

import android.app.ActivityManager;
import android.app.Activity;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.text.Editable;
import android.text.TextWatcher;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.Toast;
import android.os.Looper;
import android.os.Handler;
import org.cagnulen.qdomyoszwift.QLog;
import com.garmin.android.connectiq.ConnectIQ;
import com.garmin.android.connectiq.ConnectIQAdbStrategy;
import com.garmin.android.connectiq.IQApp;
import com.garmin.android.connectiq.IQDevice;
import com.garmin.android.connectiq.exception.InvalidStateException;
import com.garmin.android.connectiq.exception.ServiceUnavailableException;
import android.content.BroadcastReceiver;
import android.content.ContextWrapper;
import android.content.IntentFilter;
import android.widget.Toast;
import androidx.core.content.ContextCompat;

import org.jetbrains.annotations.Nullable;

import java.util.HashMap;
import java.util.List;
import java.util.concurrent.atomic.AtomicLong;

public class Garmin {

    private static IQDevice deviceCache;
    static final String WATCH_APP_ID = "feec8674-2795-4e03-a283-0b69a0a291e3";
    private static volatile IQDevice registeredDevice;
    private static volatile IQApp registeredApp;
    private static volatile IQApp installedWatchApp;
    private static volatile IQDevice installedWatchDevice;
    private static final AtomicLong appCallbacks = new AtomicLong();
    private static final AtomicLong successfulAppCallbacks = new AtomicLong();

    static long getAppCallbackCount() { return appCallbacks.get(); }
    static long getSuccessfulAppCallbackCount() { return successfulAppCallbacks.get(); }
    static long getRegisteredDeviceId() {
        IQDevice device = registeredDevice;
        return device != null ? device.getDeviceIdentifier() : -1;
    }

    public static Boolean connectIqReady = false;
    private static Boolean connectIqInitializing = false;

    private static ConnectIQ connectIQ;
    private static Context context;

    private static final String TAG = "CIQManager: ";

    private static Integer HR = 0;
    private static Integer FootCad = 0;
    private static Double Speed = 0.0;
    private static Integer Power = 0;

    public static int getHR() {
        QLog.d(TAG, "getHR " + HR);
        return HR;
    }

    public static int getPower() {
        QLog.d(TAG, "getPower " + Power);
        return Power;
    }

    public static double getSpeed() {
        QLog.d(TAG, "getSpeed " + Speed);
        return Speed;
    }

    public static int getFootCad() {
        QLog.d(TAG, "getFootCad " + FootCad);
        return FootCad;
    }

    public static void init(Context c) {
        if (connectIqReady || connectIqInitializing) {
            QLog.d(TAG, "Garmin already initialized or initializing");
            return;
        }
        connectIqInitializing = true;
        registeredDevice = null;
        registeredApp = null;
        installedWatchApp = null;
        installedWatchDevice = null;
        appCallbacks.set(0);
        successfulAppCallbacks.set(0);

        new Handler(Looper.getMainLooper()).post(new Runnable() {
            @Override
            public void run() {
            // Create wrapped context BEFORE getInstance to ensure all SDK operations use it
            context = createWrappedContext(c);
            QLog.d(TAG, "Initializing Garmin on Android API " + Build.VERSION.SDK_INT);
            try {
                QLog.d(TAG, "Garmin Connect Mobile version: " + c.getPackageManager()
                    .getPackageInfo("com.garmin.android.apps.connectmobile", 0).versionName);
            } catch (Exception e) {
                QLog.d(TAG, "Garmin Connect Mobile version unavailable: " + e.getClass().getSimpleName());
            }

            connectIQ = ConnectIQ.getInstance(context, ConnectIQ.IQConnectType.WIRELESS);

            // init a wrapped SDK with fix for "Cannot cast to Long" issue viz https://forums.garmin.com/forum/developers/connect-iq/connect-iq-bug-reports/158068-?p=1278464#post1278464
            initializeConnectIQWithContext(connectIQ, false, new ConnectIQ.ConnectIQListener() {

                @Override
                public void onInitializeError(ConnectIQ.IQSdkErrorStatus errStatus) {
                    QLog.e(TAG, errStatus.toString());
                    connectIqInitializing = false;
                    connectIqReady = false;
                }

                @Override
                public void onSdkReady() {
                    connectIqInitializing = false;
                    connectIqReady = true;
                    QLog.i(TAG, " onSdkReady");

                    registerWatchMessagesReceiver();
                    registerDeviceStatusReceiver();
                    isWatchAppAvailable();
                }

                @Override
                public void onSdkShutDown() {
                    connectIqInitializing = false;
                    connectIqReady = false;
                }
            });
            }
        });
    }

    @Nullable
    public static IQDevice getDevice() {
        return getDevice(connectIQ);
    }

    @Nullable
    private static IQDevice getDevice(ConnectIQ connectIQ) {
        try {
            List<IQDevice> devices = connectIQ.getConnectedDevices();
            if (devices != null && devices.size() > 0) {
                QLog.v(TAG, "getDevice connected: " + devices.get(0).toString() );
                deviceCache = devices.get(0);
                return deviceCache;
            } else {
                return deviceCache;
            }
        } catch (InvalidStateException e) {
            QLog.e(TAG, e.toString());
        } catch (ServiceUnavailableException e) {
            QLog.e(TAG, e.toString());
        }
        return null;
    }

    // Should rewrite to use connectiq.getApplicationInfo() with callback (maybe wrap in RxJava)
    public static IQApp getApp() {
        return new IQApp(WATCH_APP_ID);
    }

    public void onOpenAppOnWatch(ConnectIQ.IQOpenApplicationListener listener) throws InvalidStateException, ServiceUnavailableException {
        if (getDevice() == null) { return; }

        if (getDevice().getFriendlyName().contains("vívoactive3")) {
            //Notifications.showCannotStartFromPhoneNotification(context);
        } else {
            connectIQ.openApplication(getDevice(), getApp(), listener);
        }
    }

    public void sendMessageToWatch(String message, ConnectIQ.IQSendMessageListener listener) throws InvalidStateException, ServiceUnavailableException {
        connectIQ.sendMessage(getDevice(), getApp(), message, listener);
    }

    private static Context createWrappedContext(Context context) {
        return new ContextWrapper(context) {
            private HashMap<BroadcastReceiver, BroadcastReceiver> receiverToWrapper = new HashMap<>();

            @Override
            public Intent registerReceiver(final BroadcastReceiver receiver, IntentFilter filter) {
                QLog.d(TAG, "Wrapping SDK receiver: " + receiver.getClass().getName());
                BroadcastReceiver wrappedRecv = new IQMessageReceiverWrapper(receiver);
                synchronized (receiverToWrapper) {
                    receiverToWrapper.put(receiver, wrappedRecv);
                }
                return ContextCompat.registerReceiver(
                    super.getBaseContext(),
                    wrappedRecv,
                    filter,
                    ContextCompat.RECEIVER_EXPORTED
                );
            }

            @Override
            public void unregisterReceiver(BroadcastReceiver receiver) {
                BroadcastReceiver wrappedReceiver = null;
                synchronized (receiverToWrapper) {
                    wrappedReceiver = receiverToWrapper.get(receiver);
                    receiverToWrapper.remove(receiver);
                }
                if (wrappedReceiver != null) super.unregisterReceiver(wrappedReceiver);
            }
        };
    }

    private static void initializeConnectIQWithContext(ConnectIQ connectIQ, boolean autoUI, ConnectIQ.ConnectIQListener listener) {
        connectIQ.initialize(context, autoUI, listener);
    }

    private static Context initializeConnectIQWrapped(Context context, ConnectIQ connectIQ, boolean autoUI, ConnectIQ.ConnectIQListener listener) {
        if (connectIQ instanceof ConnectIQAdbStrategy) {
            connectIQ.initialize(context, autoUI, listener);
            return context;
        }
        Context wrappedContext = createWrappedContext(context);
        connectIQ.initialize(wrappedContext, autoUI, listener);
        return wrappedContext;
    }

    private static void isWatchAppAvailable() {
        try {
            final IQDevice queriedDevice = getDevice();
            if (queriedDevice == null) return;
            connectIQ.getApplicationInfo(WATCH_APP_ID, queriedDevice, new ConnectIQ.IQApplicationInfoListener() {

                @Override
                public void onApplicationInfoReceived(IQApp app) {
                    installedWatchDevice = queriedDevice;
                    installedWatchApp = app;
                    QLog.d(TAG, "App installed. SDK returned IQApp=" + (app != null)
                        + ", device ID=" + queriedDevice.getDeviceIdentifier()
                        + ", status=" + (app != null ? app.getStatus() : "null"));
                }

                @Override
                public void onApplicationNotInstalled(String applicationId) {
                    if (getDevice() != null) {
                        Toast.makeText(context, "App not installed on your Garmin watch", Toast.LENGTH_LONG).show();
                        QLog.d(TAG, "watch app not installed.");
                    }
                }
            });
        } catch (InvalidStateException e) {
            QLog.e(TAG, e.toString());
        } catch (ServiceUnavailableException e) {
            QLog.e(TAG, e.toString());
        }
    }

    private static void registerDeviceStatusReceiver() {
        QLog.d(TAG, "registerDeviceStatusReceiver");
        IQDevice device = getDevice();
        try {
            if (device != null) {
                connectIQ.registerForDeviceEvents(device, new ConnectIQ.IQDeviceEventListener() {
                    @Override
                    public void onDeviceStatusChanged(IQDevice device, IQDevice.IQDeviceStatus newStatus) {
                        QLog.d(TAG, "Device status changed, now " + newStatus);
                    }
                });
            }
        } catch (InvalidStateException e) {
            e.printStackTrace();
        }
    }

    private static void registerWatchMessagesReceiver() {
        QLog.d(TAG, "registerWatchMessageReceiver");
        IQDevice device = getDevice();
        if (device == null) {
            QLog.d(TAG, "registerWatchMessagesReceiver: No device found.");
            return;
        }
        try {
            registerAppEvents(device, getApp(), "constructed IQApp");
        } catch (InvalidStateException | ServiceUnavailableException e) {
            QLog.e(TAG, "Failed to register Garmin app events", e);
        }
    }

    private static void registerAppEvents(IQDevice device, IQApp appToRegister, String source)
            throws InvalidStateException, ServiceUnavailableException {
        QLog.d(TAG, "Registering app events for IQDevice ID: " + device.getDeviceIdentifier()
            + ", signed 32-bit view=" + (int) device.getDeviceIdentifier()
            + ", app ID=" + WATCH_APP_ID + ", source=" + source);
        connectIQ.registerForAppEvents(device, appToRegister, new ConnectIQ.IQApplicationEventListener() {
            @Override
            public void onMessageReceived(IQDevice device, IQApp app, List<Object> message, ConnectIQ.IQMessageStatus status) {
                long callbackNumber = appCallbacks.incrementAndGet();
                if (status == ConnectIQ.IQMessageStatus.SUCCESS) {
                    successfulAppCallbacks.incrementAndGet();
                }
                QLog.d(TAG, "App event delivered #" + callbackNumber + ": device ID=" + (device != null ? device.getDeviceIdentifier() : "null")
                    + ", status=" + status + ", message items=" + (message != null ? message.size() : 0));
                if (status == ConnectIQ.IQMessageStatus.SUCCESS) {
                    //MessageHandler.getInstance().handleMessageFromWatchUsingCIQ(message, status, context);
                    try {
                        if (message == null || message.isEmpty() || message.get(0) == null) {
                            QLog.d(TAG, "Successful Garmin callback with empty payload");
                            return;
                        }
                        QLog.d(TAG, "onMessageReceived, status: " + status.toString() + message.get(0));
                        String var[] = message.toArray()[0].toString().split(",");
                        HR = Integer.parseInt(var[0].replaceAll("\\[", "").replaceAll("\\]", "").replaceAll("\\{", "").replaceAll("\\}", "").replaceAll(" ", "").split("=")[1]);
                        if(var.length > 1) {
                            FootCad = Integer.parseInt(var[1].replaceAll("\\[", "").replaceAll("\\]", "").replaceAll("\\{", "").replaceAll("\\}", "").replaceAll(" ", "").split("=")[1]);
                        }
                        if(var.length > 2) {
                            Power = Integer.parseInt(var[2].replaceAll("\\[", "").replaceAll("\\]", "").replaceAll("\\{", "").replaceAll("\\}", "").replaceAll(" ", "").split("=")[1]);
                        }
                        if(var.length > 3) {
                            Speed = Double.parseDouble(var[3].replaceAll("\\[", "").replaceAll("\\]", "").replaceAll("\\{", "").replaceAll("\\}", "").replaceAll(" ", "").split("=")[1]);
                        }
                        QLog.d(TAG, "HR " + HR);
                        QLog.d(TAG, "FootCad " + FootCad);
                        QLog.d(TAG, "Power " + Power);
                        QLog.d(TAG, "Speed " + Speed);
                    } catch (Exception e) {
                        QLog.e(TAG, "Processing error", e);
                    }
                } else {
                    QLog.d(TAG, "onMessageReceived error, status: " + status);
                }
            }
        });
        registeredDevice = device;
        registeredApp = appToRegister;
        QLog.d(TAG, "registerForAppEvents completed: " + source);
    }

    // Diagnostic fallback: Garmin documents that registerForAppEvents replaces
    // the previous registration. Use its fully populated IQApp for the very
    // same watch/app; never unregister a working listener or replay a message.
    static boolean tryRegisterInstalledAppForDiagnostics() {
        IQDevice device = registeredDevice;
        IQDevice queriedDevice = installedWatchDevice;
        IQApp app = installedWatchApp;
        if (!connectIqReady || device == null || queriedDevice == null || app == null
                || device.getDeviceIdentifier() != queriedDevice.getDeviceIdentifier()) {
            QLog.d(TAG, "Diagnostic registration fallback unavailable: no matching installed IQApp");
            return false;
        }
        if (app == registeredApp) {
            QLog.d(TAG, "Diagnostic registration fallback already active");
            return false;
        }
        try {
            registerAppEvents(device, app, "SDK installed IQApp");
            return true;
        } catch (InvalidStateException | ServiceUnavailableException | RuntimeException e) {
            QLog.e(TAG, "Diagnostic registration fallback failed", e);
            // Restore the original listener on a fresh registration in case the
            // SDK partially changed its registration before throwing.
            try {
                registerAppEvents(device, getApp(), "restore constructed IQApp");
            } catch (InvalidStateException | ServiceUnavailableException | RuntimeException restoreError) {
                QLog.e(TAG, "Diagnostic original registration restore failed", restoreError);
            }
            return false;
        }
    }

    static void restoreConstructedAppForDiagnostics() {
        IQDevice device = registeredDevice;
        if (device == null || !connectIqReady) return;
        try {
            registerAppEvents(device, getApp(), "restore original registration after diagnostics");
        } catch (InvalidStateException | ServiceUnavailableException | RuntimeException e) {
            QLog.e(TAG, "Diagnostic original registration restore failed", e);
        }
    }

    public void shutdown(Context applicationContext) {
        connectIqReady = false;
        unregisterApp(connectIQ);

        try {
            if (context != null) {
                QLog.d(TAG,  "Shutting down with wrapped context");
                connectIQ.shutdown(context);
            } else {
                QLog.d(TAG,  "Shutting down without wrapped context");
                connectIQ.shutdown(applicationContext);
            }
        } catch (InvalidStateException e) {
            // This is usually because the SDK was already shut down so no worries.
            QLog.e(TAG, "This is usually because the SDK was already shut down so no worries.", e);
        } catch (IllegalArgumentException e) {
            QLog.e(TAG, e.toString());
        } catch (RuntimeException e) {
            QLog.e(TAG, e.toString());
        }
    }

    private void unregisterApp(ConnectIQ connectIQ) {
        try {
            if (connectIQ != null) {
                IQDevice device = getDevice();
                if (device != null) {
                    IQApp app = registeredApp;
                    connectIQ.unregisterForApplicationEvents(device, app != null ? app : getApp());
                    connectIQ.unregisterForDeviceEvents(device);
                }
            }
        } catch (InvalidStateException | ServiceUnavailableException e) {
            QLog.e(TAG, "Failed to unregister Garmin app events", e);
        } catch (IllegalArgumentException e) {
            QLog.e(TAG, e.toString());
        } catch (RuntimeException e) {
            QLog.e(TAG, e.toString());
        }
    }
}
