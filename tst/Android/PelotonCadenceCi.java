package org.cagnulen.qdomyoszwift;

import android.app.Activity;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.util.Log;
import java.lang.reflect.Field;

// Copied into the debug source set only by the Peloton CI build.
public final class PelotonCadenceCi {
    private static final String TAG = "QZPelotonV1CI";
    private static PelotonSensorHelper helper;

    public static boolean requested(Activity activity) {
        boolean enabled = activity != null
            && (activity.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0
            && activity.getIntent().getBooleanExtra("qz_peloton_cadence_ci", false);
        if (enabled) Log.i(TAG, "JAVA_ENTRY");
        return enabled;
    }

    private static Field field(String name) throws ReflectiveOperationException {
        Field f = PelotonSensorHelper.class.getDeclaredField(name);
        f.setAccessible(true);
        return f;
    }

    // Replace only the console hardware boundary; keep the real static JNI
    // getters, their volatile fields and the C++ driver intact.
    public static boolean install(Activity activity) {
        try {
            helper = new PelotonSensorHelper(activity);
            field("sensorBinder").set(helper, new PelotonSensorBinder(activity) {
                @Override public boolean isConnected() { return true; }
            });
            field("instance").set(null, helper);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "FAIL installing sensor stub", e);
            return false;
        }
    }

    public static boolean sample(float rpm) {
        try {
            field("currentCadence").setFloat(helper, rpm);
            field("currentPower").setFloat(helper, rpm > 0 ? 42f : 0f);
            field("currentResistance").setFloat(helper, 25f);
            field("currentSpeed").setFloat(helper, rpm > 0 ? 10f : 0f);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "FAIL setting sensor sample", e);
            return false;
        }
    }

    public static void report(String text) {
        Log.i(TAG, text);
    }
}
