package org.cagnulen.qdomyoszwift;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbManager;
import android.os.Build;

import com.hoho.android.usbserial.driver.FtdiSerialDriver;
import com.hoho.android.usbserial.driver.UsbSerialPort;

import java.io.IOException;
import java.util.Arrays;

public final class RealAxiomUsb {
    private static final String USB_PERMISSION = "org.cagnulen.qdomyoszwift.REALAXIOM_USB_PERMISSION";
    private final Context context;
    private final UsbManager manager;
    private final byte[] input = new byte[512];
    private UsbSerialPort port;
    private int permissionRequestedFor = -1;

    public RealAxiomUsb(Context context) {
        this.context = context;
        this.manager = (UsbManager) context.getSystemService(Context.USB_SERVICE);
    }

    public boolean open() {
        UsbDevice candidate = null;
        for (UsbDevice device : manager.getDeviceList().values()) {
            if (device.getVendorId() != 0x0403 || device.getProductId() != 0x6001)
                continue;
            // Many unrelated adapters use this FTDI ID. Avoid choosing an arbitrary one.
            if (candidate != null)
                return false;
            candidate = device;
        }
        if (candidate == null) {
            permissionRequestedFor = -1;
            return false;
        }
        if (!manager.hasPermission(candidate)) {
            if (permissionRequestedFor != candidate.getDeviceId()) {
                permissionRequestedFor = candidate.getDeviceId();
                Intent intent = new Intent(USB_PERMISSION).setPackage(context.getPackageName());
                int flags = Build.VERSION.SDK_INT >= Build.VERSION_CODES.M ? PendingIntent.FLAG_IMMUTABLE : 0;
                manager.requestPermission(candidate, PendingIntent.getBroadcast(context, 0, intent, flags));
            }
            return false;
        }

        UsbDeviceConnection connection = manager.openDevice(candidate);
        if (connection == null)
            return false;

        port = new FtdiSerialDriver(candidate).getPorts().get(0);
        try {
            port.open(connection);
            port.setParameters(9600, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_EVEN);
            port.setDTR(false);
            port.setRTS(false);
            return true;
        } catch (IOException | RuntimeException e) {
            QLog.d("QZ", "RealAxiom USB open failed: " + e.getMessage());
            close();
            connection.close();
            return false;
        }
    }

    public byte[] read() {
        if (port == null)
            return null;
        try {
            int length = port.read(input, 5);
            return length > 0 ? Arrays.copyOf(input, length) : null;
        } catch (IOException e) {
            QLog.d("QZ", "RealAxiom USB read failed: " + e.getMessage());
            close();
            return null;
        }
    }

    public boolean write(byte[] command) {
        if (port == null)
            return false;
        try {
            port.write(command, 40);
            return true;
        } catch (IOException e) {
            QLog.d("QZ", "RealAxiom USB write failed: " + e.getMessage());
            return false;
        }
    }

    public void close() {
        if (port == null)
            return;
        try {
            port.close();
        } catch (IOException e) {
            QLog.d("QZ", "RealAxiom USB close failed: " + e.getMessage());
        } finally {
            port = null;
        }
    }
}
