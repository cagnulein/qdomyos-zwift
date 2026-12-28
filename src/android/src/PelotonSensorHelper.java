package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.IBinder;
import android.os.Bundle;
import android.os.Build;
import android.os.SystemClock;
import org.afferfree.client.AfferFree;
import org.afferfree.QzBikePlusService;
import android.util.Log;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;

import org.cagnulen.qdomyoszwift.QLog;
import org.cagnulen.qdomyoszwift.PelotonSensorBinder;

/**
 * Simplified Peloton sensor helper class combining the approaches from 
 * Grupetto's sensor interfaces with our existing architecture
 */
public class PelotonSensorHelper {
    
    private static final String TAG = "PelotonSensorHelper";
    
    // Singleton instance for static access
    private static volatile PelotonSensorHelper instance = null;
    private static Context staticContext = null;
    
    // Update intervals
    private static final int SENSOR_UPDATE_INTERVAL_MS = 200;
    
    // Threading components
    private Handler mainHandler;
    private ExecutorService executorService;
    private Runnable sensorUpdateRunnable;
    
    // Sensor components
    private volatile BikePlusProvider provider;
    private volatile long lastNativeSample;
    private long startedAt;
    private boolean attemptedEmbedded;
    private volatile Bundle providerSample;
    private volatile PelotonSensorBinder sensorBinder;
    private PelotonSensorBinder.PowerSensor powerSensor;
    private PelotonSensorBinder.RpmSensor rpmSensor;
    private PelotonSensorBinder.ResistanceSensor resistanceSensor;
    
    // Control flags and current values
    private volatile boolean isInitialized = false;
    private volatile boolean isUpdating = false;
    private volatile float currentPower = 0.0f;
    private volatile float currentCadence = 0.0f;
    private volatile float currentResistance = 0.0f;
    private volatile float currentSpeed = 0.0f;
    
    // Context for accessing system services
    private Context context;
    
    public PelotonSensorHelper(Context context) {
        this.context = context;
        this.mainHandler = new Handler(Looper.getMainLooper());
        this.executorService = Executors.newSingleThreadExecutor();

    }
    
    private void initializeInstance() throws Exception {
        QLog.i(TAG, "Initializing Peloton sensor connection...");
        
        if (Build.VERSION.SDK_INT < 24) return;
        if (useProvider(BikePlusProvider.external(context))) return;
        if (QzBikePlusService.hasUsbSession() && useProvider(BikePlusProvider.local(context))) return;
        QzBikePlusService.setStockInUse(true);
        sensorBinder = new PelotonSensorBinder(context);
        IBinder serviceBinder;
        try {
            serviceBinder = sensorBinder.getBinder().get(3, TimeUnit.SECONDS);
            if (serviceBinder == null) throw new IllegalStateException("No stock Bike+ service");
        } catch (Exception error) {
            sensorBinder.close();
            sensorBinder = null;
            QzBikePlusService.setStockInUse(false);
            if (useProvider(BikePlusProvider.local(context))) return;
            throw error;
        }

        // Initialize individual sensors
        powerSensor = new PelotonSensorBinder.PowerSensor(serviceBinder);
        rpmSensor = new PelotonSensorBinder.RpmSensor(serviceBinder);
        resistanceSensor = new PelotonSensorBinder.ResistanceSensor(serviceBinder);
        
        startedAt = SystemClock.elapsedRealtime();
        isInitialized = true;
        QLog.i(TAG, "Peloton sensor initialization completed");
    }
    
    private boolean useProvider(BikePlusProvider candidate) {
        if (candidate == null || !candidate.bind()) return false;
        provider = candidate;
        isInitialized = true;
        return true;
    }

    private void startSensorUpdatesInstance() {
        if (isUpdating || !isInitialized) {
            QLog.w(TAG, "Cannot start sensor updates - not ready");
            return;
        }
        
        isUpdating = true;
        
        sensorUpdateRunnable = new Runnable() {
            @Override
            public void run() {
                if (!isUpdating || !isInitialized) return;
                
                executorService.execute(() -> {
                    readAllSensorValues();
                    
                    if (isUpdating && isInitialized) {
                        mainHandler.postDelayed(sensorUpdateRunnable, SENSOR_UPDATE_INTERVAL_MS);
                    }
                });
            }
        };
        
        mainHandler.post(sensorUpdateRunnable);
        QLog.i(TAG, "Started periodic sensor updates");
    }
    
    private void stopSensorUpdatesInstance() {
        isUpdating = false;
        
        if (sensorUpdateRunnable != null) {
            mainHandler.removeCallbacks(sensorUpdateRunnable);
        }
        
        QLog.i(TAG, "Stopped periodic sensor updates");
    }
    
    private void readAllSensorValues() {
        if (provider != null) {
            providerSample = provider.latest();
            return;
        }
        try {
            // Read power
            if (powerSensor != null) {
                float newPower = powerSensor.readValue();
                currentPower = newPower;
                
                // Calculate speed from power using Peloton V1 formula (from Grupetto)
                currentSpeed = calculateSpeedFromPelotonV1Power(newPower);
            }
            
            // Read cadence (RPM)
            if (rpmSensor != null) {
                currentCadence = rpmSensor.readValue();
            }
            
            // Read resistance (with built-in filtering)
            if (resistanceSensor != null) {
                currentResistance = resistanceSensor.readValue();
            }
            
            lastNativeSample = SystemClock.elapsedRealtime();
        } catch (Exception e) {
            QLog.w(TAG, "Error reading sensor values", e);
            long lastGood = lastNativeSample != 0 ? lastNativeSample : startedAt;
            if (!attemptedEmbedded && isUpdating && SystemClock.elapsedRealtime() - lastGood > 5000) {
                attemptedEmbedded = true;
                BikePlusProvider local = BikePlusProvider.local(context);
                if (local != null) {
                    sensorBinder.close();
                    sensorBinder = null;
                    QzBikePlusService.setStockInUse(false);
                    useProvider(local);
                }
            }
        }
    }
    
    /**
     * Calculate speed from power using Peloton V1 bike formula
     * Based on Grupetto's exact implementation from Peloton.kt
     * Source: https://ihaque.org/posts/2020/12/25/pelomon-part-ib-computing-speed/
     */
    private float calculateSpeedFromPelotonV1Power(float power) {
        if (power < 0.1f) {
            return 0.0f;
        }
        
        // Use exact formula from Grupetto Peloton.kt (returns mph)
        double pwrSqrt = Math.sqrt(power);
        float speedMph;
        if (power < 26f) {
            speedMph = (float)(0.057f - (0.172f * pwrSqrt) + (0.759f * Math.pow(pwrSqrt, 2)) - (0.079f * Math.pow(pwrSqrt, 3)));
        } else {
            speedMph = (float)(-1.635f + (2.325f * pwrSqrt) - (0.064f * Math.pow(pwrSqrt, 2)) + (0.001f * Math.pow(pwrSqrt, 3)));
        }
        
        // Convert from mph to km/h
        return speedMph * 1.60934f;
    }
    
    private void shutdownInstance() {
        stopSensorUpdates();
        
        if (executorService != null) {
            executorService.shutdown();
            try {
                if (!executorService.awaitTermination(2, TimeUnit.SECONDS)) {
                    executorService.shutdownNow();
                }
            } catch (InterruptedException e) {
                QLog.e(TAG, "Error shutting down executor service", e);
                executorService.shutdownNow();
            }
        }
        
        if (provider != null) provider.close();
        if (sensorBinder != null) sensorBinder.close();
        QzBikePlusService.setStockInUse(false);
        providerSample = null;
        // Clean up sensors
        powerSensor = null;
        rpmSensor = null;
        resistanceSensor = null;
        sensorBinder = null;
        
        isInitialized = false;
    }
    
    // Static wrapper methods for JNI calls
    public static void initialize() {
        try {
            if (staticContext == null) {
                QLog.e(TAG, "Context not set. Call setContext() first.");
                return;
            }
            
            if (instance == null) {
                instance = new PelotonSensorHelper(staticContext);
            }
            
            instance.initializeInstance();
            QLog.i(TAG, "Static initialize completed");
        } catch (Exception e) {
            QLog.e(TAG, "Static initialize failed", e);
        }
    }
    
    public static void setContext(Context context) {
        staticContext = context.getApplicationContext();
    }
    
    public static void startSensorUpdates() {
        if (instance != null) {
            instance.startSensorUpdatesInstance();
        } else {
            QLog.e(TAG, "Helper not initialized. Call initialize() first.");
        }
    }
    
    public static void stopSensorUpdates() {
        if (instance != null) {
            instance.stopSensorUpdatesInstance();
        } else {
            QLog.e(TAG, "Helper not initialized. Call initialize() first.");
        }
    }
    
    /** One consistent JNI snapshot. Null means the provider has no fresh reading. */
    public static float[] currentSample() {
        PelotonSensorHelper helper = instance;
        if (helper == null) return null;
        if (helper.provider != null) {
            Bundle sample = helper.providerSample;
            if (!AfferFree.isFresh(sample)) return null;
            float power = (float) sample.getDouble(AfferFree.WATTS);
            return new float[] {power, sample.getInt(AfferFree.RPM), sample.getInt(AfferFree.RESISTANCE),
                    helper.calculateSpeedFromPelotonV1Power(power)};
        }
        if (!isConnected()) return null;
        return new float[] {helper.currentPower, helper.currentCadence, helper.currentResistance,
                helper.currentSpeed};
    }

    public static boolean canWriteResistance() {
        return instance != null && instance.provider == null && isConnected();
    }

    /**
     * Writes a native Peloton Bike+ resistance target (0..100).
     * Called from the Qt/C++ backend through JNI.
     */
    public static boolean setResistance(int resistance) {
        PelotonSensorHelper helper = instance;
        PelotonSensorBinder stock = helper == null ? null : helper.sensorBinder;
        if (stock == null || !canWriteResistance()) {
            QLog.w(TAG, "Cannot set resistance: helper is not initialized");
            return false;
        }

        boolean result = stock.setResistance(resistance);
        if (!result) {
            QLog.w(TAG, "Failed to set Peloton resistance to " + resistance);
        }
        return result;
    }
    
    public static boolean isConnected() {
        PelotonSensorHelper helper = instance;
        if (helper == null) return false;
        if (helper.provider != null) return AfferFree.isFresh(helper.providerSample);
        PelotonSensorBinder stock = helper.sensorBinder;
        if (stock != null) {
            return stock.isConnected() && helper.lastNativeSample != 0 &&
                    SystemClock.elapsedRealtime() - helper.lastNativeSample <= 1500;
        }
        return false;
    }
    
    public static boolean isInitialized() {
        if (instance != null) {
            return instance.isInitialized;
        }
        return false;
    }
    
    public static void shutdown() {
        if (instance != null) {
            instance.shutdownInstance();
            instance = null;
        }
    }
}