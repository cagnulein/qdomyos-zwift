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
import android.content.BroadcastReceiver;
import android.content.ContextWrapper;
import android.content.IntentFilter;
import android.widget.Toast;

import org.jetbrains.annotations.Nullable;

import java.util.HashMap;
import java.util.List;

import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.AdvertiseData;
import android.bluetooth.le.AdvertiseCallback;
import android.bluetooth.le.AdvertiseSettings;
import android.os.ParcelUuid;
import java.util.UUID;

public class BleAdvertiser {
    private static final UUID SERVICE_UUID = UUID.fromString("00001826-0000-1000-8000-00805f9b34fb");
    private static final UUID RSC_SERVICE_UUID = UUID.fromString("00001814-0000-1000-8000-00805f9b34fb");
    private static final UUID CYCLING_POWER_SERVICE_UUID = UUID.fromString("00001818-0000-1000-8000-00805f9b34fb");
    private static final UUID ECHELON_SERVICE_UUID = UUID.fromString("0bf669f0-45f2-11e7-9598-0800200c9a66");
    private static final String ECHELON_DEVICE_NAME = "ECHEX-5s-160880";
    // PM5 Concept2 UUIDs
    private static final UUID PM5_DISCOVERY_SERVICE_UUID = UUID.fromString("CE060000-43E5-11E4-916C-0800200C9A66");
    private static final UUID PM5_ROWING_SERVICE_UUID = UUID.fromString("CE060030-43E5-11E4-916C-0800200C9A66");
    private static final byte[] SERVICE_DATA_ROWER = {0x01, 0x10, 0x00};
    private static final byte[] SERVICE_DATA_TREADMILL = {0x01, 0x01, 0x00};
    private static final byte[] SERVICE_DATA_BIKE = {0x01, 0x20, 0x00};
    private static final UUID TACX_ZWIFT_SERVICE_UUID = UUID.fromString("0000fc82-0000-1000-8000-00805f9b34fb");
    private static final UUID TACX_CYCLING_POWER_UUID = UUID.fromString("00001818-0000-1000-8000-00805f9b34fb");
    private static final UUID TACX_DEVICE_INFO_UUID = UUID.fromString("0000180a-0000-1000-8000-00805f9b34fb");
    private static final UUID TACX_CUSTOM_UUID = UUID.fromString("6e40fec1-b5a3-f393-e0a9-e50e24dcca9e");
    private static final byte[] TACX_ZWIFT_SERVICE_DATA = {0x01};

    public static void startAdvertisingEchelon(Context context, String deviceName) {
        try {
            if (context == null) {
                QLog.e("BleAdvertiser", "Context is null for Echelon advertising");
                return;
            }

            BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
            if (bluetoothManager != null) {
                android.bluetooth.BluetoothAdapter adapter = bluetoothManager.getAdapter();
                if (adapter == null) {
                    QLog.e("BleAdvertiser", "Bluetooth adapter is null for Echelon advertising");
                    return;
                }

                android.bluetooth.le.BluetoothLeAdvertiser advertiser = adapter.getBluetoothLeAdvertiser();

                AdvertiseSettings settings = new AdvertiseSettings.Builder()
                        .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                        .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                        .setConnectable(true)
                        .build();

                AdvertiseData advertiseData = new AdvertiseData.Builder()
                        .addServiceUuid(new ParcelUuid(ECHELON_SERVICE_UUID))
                        .build();

                AdvertiseData scanResponse = new AdvertiseData.Builder()
                        .setIncludeDeviceName(true)
                        .build();

                if (advertiser != null) {
                    try {
                        adapter.setName(deviceName != null && !deviceName.isEmpty() ? deviceName : ECHELON_DEVICE_NAME);
                    } catch (SecurityException | IllegalArgumentException e) {
                        QLog.e("BleAdvertiser", "Unable to set Echelon device name: " + e.getMessage());
                    }
                    advertiser.startAdvertising(settings, advertiseData, scanResponse, advertiseCallback);
                } else {
                    QLog.e("BleAdvertiser", "BluetoothLeAdvertiser is null for Echelon advertising");
                }
            }
        } catch (Throwable t) {
            QLog.e("BleAdvertiser", "Echelon advertising crash: " + t.toString());
        }
    }

    public static void stopAdvertising(Context context) {
        try {
            if (context == null) {
                return;
            }

            BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
            if (bluetoothManager == null || bluetoothManager.getAdapter() == null) {
                return;
            }

            android.bluetooth.le.BluetoothLeAdvertiser advertiser =
                    bluetoothManager.getAdapter().getBluetoothLeAdvertiser();
            if (advertiser != null) {
                advertiser.stopAdvertising(advertiseCallback);
            }
        } catch (Throwable t) {
            QLog.e("BleAdvertiser", "stopAdvertising crash: " + t.toString());
        }
    }

    public static void startAdvertisingRower(Context context) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager != null) {
            android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                    .setConnectable(true)
                    .build();

            AdvertiseData advertiseData = new AdvertiseData.Builder()
                    .setIncludeDeviceName(true)
                    .addServiceUuid(new ParcelUuid(SERVICE_UUID))
                    .addServiceData(new ParcelUuid(SERVICE_UUID), SERVICE_DATA_ROWER)
                    .build();

            if (advertiser != null) {
                advertiser.startAdvertising(settings, advertiseData, advertiseCallback);
            }
        }
    }

    public static void startAdvertisingRowerPM5(Context context) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager != null) {
            android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                    .setConnectable(true)
                    .build();

            // PM5 advertising data - device name only (to save space)
            // Full name "PM5 430000000" is set via Bluetooth adapter
            AdvertiseData advertiseData = new AdvertiseData.Builder()
                    .setIncludeDeviceName(true)
                    .build();

            // Scan response contains the PM5 discovery service UUID (CE060000)
            // This is how real PM5 devices advertise - UUID in scan response
            AdvertiseData scanResponse = new AdvertiseData.Builder()
                    .addServiceUuid(new ParcelUuid(PM5_DISCOVERY_SERVICE_UUID))
                    .build();

            if (advertiser != null) {
                QLog.d("BleAdvertiser", "Starting PM5 advertising with scan response UUID: " + PM5_DISCOVERY_SERVICE_UUID.toString());
                advertiser.startAdvertising(settings, advertiseData, scanResponse, advertiseCallback);
            }
        }
    }

    public static void startAdvertisingTreadmill(Context context) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager != null) {
            android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                    .setConnectable(true)
                    .build();

            AdvertiseData advertiseData = new AdvertiseData.Builder()
                    .setIncludeDeviceName(true)
                    .addServiceUuid(new ParcelUuid(SERVICE_UUID))
                    .addServiceData(new ParcelUuid(SERVICE_UUID), SERVICE_DATA_TREADMILL)
                    .build();

            if (advertiser != null) {
                advertiser.startAdvertising(settings, advertiseData, advertiseCallback);
            }
        }
    }

    // Garmin watches look for a foot pod by the RSC UUID in the main advertising packet.
    public static void startAdvertisingFootPod(Context context) {
        startAdvertisingGarminSensor(context, RSC_SERVICE_UUID);
    }

    // Same for a power meter: the Qt advertiser on Android advertises only once a second,
    // and a Garmin watch did not find the power meter in that advertising.
    public static void startAdvertisingCyclingPower(Context context) {
        startAdvertisingGarminSensor(context, CYCLING_POWER_SERVICE_UUID);
    }

    private static void startAdvertisingGarminSensor(Context context, UUID serviceUuid) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager != null) {
            android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                    .setConnectable(true)
                    .build();

            AdvertiseData advertiseData = new AdvertiseData.Builder()
                    .setIncludeDeviceName(true)
                    .addServiceUuid(new ParcelUuid(serviceUuid))
                    .build();

            if (advertiser != null) {
                advertiser.startAdvertising(settings, advertiseData, advertiseCallback);
            }
        }
    }

    public static void startAdvertisingBike(Context context) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager != null) {
            android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();

            AdvertiseSettings settings = new AdvertiseSettings.Builder()
                    .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                    .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                    .setConnectable(true)
                    .build();

            AdvertiseData advertiseData = new AdvertiseData.Builder()
                    .setIncludeDeviceName(true)
                    .addServiceUuid(new ParcelUuid(SERVICE_UUID))
                    .addServiceData(new ParcelUuid(SERVICE_UUID), SERVICE_DATA_BIKE)
                    .build();

            if (advertiser != null) {
                advertiser.startAdvertising(settings, advertiseData, advertiseCallback);
            }
        }
    }

    // The same fields as from the Qt advertiser (name, TX power, services), but every 100 ms and not once a second,
    // and with the power of the virtual treadmill and rower.
    // UUIDs separated by spaces; without scanResponseUuids the scan response repeats the main packet, as in Qt.
    public static void startAdvertisingServices(Context context, String serviceUuids, String scanResponseUuids) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager == null || bluetoothManager.getAdapter() == null) {
            return;
        }
        android.bluetooth.le.BluetoothLeAdvertiser advertiser = bluetoothManager.getAdapter().getBluetoothLeAdvertiser();
        if (advertiser == null) {
            QLog.e("BleAdvertiser", "BluetoothLeAdvertiser is null");
            return;
        }

        AdvertiseSettings settings = new AdvertiseSettings.Builder()
                .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                .setConnectable(true)
                .build();

        AdvertiseData advertiseData = servicesData(serviceUuids, true);
        AdvertiseData scanResponse =
                scanResponseUuids.isEmpty() ? advertiseData : servicesData(scanResponseUuids, false);
        // the virtual treadmill and rower do not stop theirs, and a second start with the same callback is refused
        stopAdvertising(context);
        try {
            advertiser.startAdvertising(settings, advertiseData, scanResponse, advertiseCallback);
        } catch (RuntimeException e) { // no permission, or Bluetooth has just been switched off
            QLog.e("BleAdvertiser", "Services advertising failed: " + e.toString());
        }
    }

    private static AdvertiseData servicesData(String serviceUuids, boolean includeTxPower) {
        AdvertiseData.Builder data = new AdvertiseData.Builder()
                .setIncludeDeviceName(true)
                .setIncludeTxPowerLevel(includeTxPower);
        for (String uuid : serviceUuids.split(" ")) {
            if (!uuid.isEmpty()) {
                data.addServiceUuid(ParcelUuid.fromString(uuid));
            }
        }
        return data.build();
    }

    public static void startAdvertisingTacxNeo2T(Context context) {
        BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bluetoothManager == null || bluetoothManager.getAdapter() == null) {
            return;
        }

        BluetoothAdapter adapter = bluetoothManager.getAdapter();
        android.bluetooth.le.BluetoothLeAdvertiser advertiser = adapter.getBluetoothLeAdvertiser();
        if (advertiser == null) {
            QLog.e("BleAdvertiser", "BluetoothLeAdvertiser is null");
            return;
        }

        AdvertiseSettings settings = new AdvertiseSettings.Builder()
                .setAdvertiseMode(AdvertiseSettings.ADVERTISE_MODE_LOW_LATENCY)
                .setTxPowerLevel(AdvertiseSettings.ADVERTISE_TX_POWER_HIGH)
                .setConnectable(true)
                .build();

        AdvertiseData advertiseData = new AdvertiseData.Builder()
                .setIncludeDeviceName(true)
                .addServiceData(new ParcelUuid(TACX_ZWIFT_SERVICE_UUID), TACX_ZWIFT_SERVICE_DATA)
                .build();

        AdvertiseData scanResponse = new AdvertiseData.Builder()
                .addServiceUuid(new ParcelUuid(TACX_CYCLING_POWER_UUID))
                .addServiceUuid(new ParcelUuid(TACX_ZWIFT_SERVICE_UUID))
                .addServiceUuid(new ParcelUuid(TACX_DEVICE_INFO_UUID))
                .addServiceUuid(new ParcelUuid(TACX_CUSTOM_UUID))
                .build();

        QLog.d("BleAdvertiser", "Starting Tacx Neo 2T advertising");
        advertiser.startAdvertising(settings, advertiseData, scanResponse, advertiseCallback);
    }

    // The addresses of the Bluetooth LE devices linked to the phone, whoever made the link, separated by spaces
    public static String linkedDevices(Context context) {
        StringBuilder addresses = new StringBuilder();
        try {
            BluetoothManager bluetoothManager = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
            for (BluetoothDevice device : bluetoothManager.getConnectedDevices(BluetoothProfile.GATT_SERVER)) {
                addresses.append(device.getAddress()).append(' ');
            }
        } catch (Exception e) {
            QLog.e("BleAdvertiser", "linkedDevices: " + e.toString());
        }
        return addresses.toString();
    }

    private static AdvertiseCallback advertiseCallback = new AdvertiseCallback() {
        @Override
        public void onStartSuccess(AdvertiseSettings settingsInEffect) {
          QLog.d("BleAdvertiser", "Advertising started successfully");
        }

        @Override
        public void onStartFailure(int errorCode) {
          QLog.e("BleAdvertiser", "Advertising failed with error code: " + errorCode);
        }
    };
}