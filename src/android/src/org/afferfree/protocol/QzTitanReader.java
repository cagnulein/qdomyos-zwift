package org.afferfree.protocol;

import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.SystemClock;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Calendar;

/** Bike+ telemetry only. Adapted from AfferFree UsbPort, BikeSession and Control (MIT). */
public final class QzTitanReader implements Transport {
    private final UsbDeviceConnection connection;
    private final UsbInterface control;
    private final UsbInterface data;
    private final UsbEndpoint input;
    private final UsbEndpoint output;
    private boolean controlClaimed;
    private boolean dataClaimed;
    private Titan platform;

    public static UsbDevice find(UsbManager manager) {
        if (manager == null) return null;
        UsbDevice match = null;
        for (UsbDevice device : manager.getDeviceList().values()) {
            if (device.getVendorId() != Titan.VENDOR || device.getProductId() != Titan.PRODUCT) continue;
            if (match != null) return null;
            match = device;
        }
        return match;
    }

    private static UsbEndpoint bulk(UsbInterface iface, int direction) {
        for (int i = 0; i < iface.getEndpointCount(); i++) {
            UsbEndpoint endpoint = iface.getEndpoint(i);
            if (endpoint.getType() == UsbConstants.USB_ENDPOINT_XFER_BULK &&
                    endpoint.getDirection() == direction && endpoint.getMaxPacketSize() > 0) return endpoint;
        }
        return null;
    }

    public QzTitanReader(UsbManager manager, UsbDevice device) throws IOException {
        if (device.getInterfaceCount() != 2) throw new IOException("Unexpected Titan USB layout");
        control = device.getInterface(0);
        data = device.getInterface(1);
        input = bulk(data, UsbConstants.USB_DIR_IN);
        output = bulk(data, UsbConstants.USB_DIR_OUT);
        if (control.getId() != 0 || data.getId() != 1 ||
                control.getInterfaceClass() != UsbConstants.USB_CLASS_COMM ||
                data.getInterfaceClass() != UsbConstants.USB_CLASS_CDC_DATA ||
                input == null || output == null) throw new IOException("Unexpected Titan USB interfaces");
        connection = manager.openDevice(device);
        if (connection == null) throw new IOException("Could not open Titan USB");
        try {
            controlClaimed = connection.claimInterface(control, true);
            dataClaimed = controlClaimed && connection.claimInterface(data, true);
            if (!dataClaimed) throw new IOException("Titan USB interfaces busy");
            configure(0x20, 0, ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
                    .putInt(Titan.BAUD).put((byte) 0).put((byte) 0).put((byte) 8).array());
            configure(0x22, 3, null);
            platform = new Titan(Exchange.request(this, Titan.identify(), Titan.SIZE,
                    Titan.IDENTIFY_TIMEOUT_MS, System::nanoTime));
            Calendar clock = Calendar.getInstance();
            byte[] time = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN)
                    .put((byte) (clock.get(Calendar.YEAR) % 100))
                    .put((byte) (clock.get(Calendar.MONTH) + 1))
                    .put((byte) clock.get(Calendar.DAY_OF_MONTH)).put((byte) clock.get(Calendar.HOUR_OF_DAY))
                    .put((byte) clock.get(Calendar.MINUTE)).put((byte) clock.get(Calendar.SECOND))
                    .putShort((short) clock.get(Calendar.MILLISECOND)).array();
            write(Titan.packet(0x6d62, time));
        } catch (IOException | RuntimeException failure) {
            close();
            throw failure;
        }
    }

    private void configure(int request, int value, byte[] bytes) throws IOException {
        int length = bytes == null ? 0 : bytes.length;
        if (connection.controlTransfer(0x21, request, value, control.getId(), bytes, length,
                Titan.TIMEOUT_MS) != length) throw new IOException("Titan USB configuration failed");
    }

    public BikeStatus poll() throws IOException {
        return new BikeStatus(Exchange.request(this, Titan.poll(), Titan.SIZE, Titan.TIMEOUT_MS,
                System::nanoTime), platform);
    }

    @Override public void write(byte[] request) throws IOException {
        if (connection.bulkTransfer(output, request, request.length, Titan.TIMEOUT_MS) != request.length)
            throw new IOException("Incomplete Titan request");
    }

    @Override public int read(byte[] buffer, int timeoutMs) throws IOException {
        long deadline = SystemClock.elapsedRealtime() + timeoutMs;
        int length = Math.min(input.getMaxPacketSize(), buffer.length);
        while (timeoutMs > 0) {
            int count = connection.bulkTransfer(input, buffer, length, timeoutMs);
            if (count < 0) throw new IOException("Titan USB timeout or disconnect");
            if (count > 0) return count;
            timeoutMs = (int) (deadline - SystemClock.elapsedRealtime());
        }
        return 0;
    }

    @Override public void close() {
        try {
            if (dataClaimed) connection.releaseInterface(data);
        } finally {
            try {
                if (controlClaimed) connection.releaseInterface(control);
            } finally {
                connection.close();
            }
        }
    }
}
