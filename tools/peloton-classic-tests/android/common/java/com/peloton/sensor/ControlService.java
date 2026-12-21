package com.peloton.sensor;
import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

// Keep statistics in the vendor process without keeping the actual sensor Service alive.
public final class ControlService extends Service {
    public IBinder onBind(Intent intent) { return SensorService.control; }
}
