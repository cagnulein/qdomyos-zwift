package org.cagnulen.qdomyoszwift;

import android.app.AlarmManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.Log;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

// Optional, best-effort dashboard launch. No iFIT or exercise-control commands.
public final class BootLaunchReceiver extends BroadcastReceiver {
    private static final String TAG = "QZBoot";
    private static final String LAUNCH = "org.cagnulen.qdomyoszwift.BOOT_LAUNCH";
    private static final long DELAY_MS = 30000;
    private static final String DIAGNOSTICS = "qz-boot-launch.txt";

    // Qt's default Android QSettings file, also used by the existing emulator tests.
    // Read the explicit opt-in only from [General], and fail closed on missing/unreadable data.
    static boolean enabled(Context context) {
        File settings = new File(context.getFilesDir(), ".config/Roberto Viola/qDomyos-Zwift.conf");
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                new FileInputStream(settings), StandardCharsets.UTF_8))) {
            boolean general = false;
            String line;
            while ((line = reader.readLine()) != null) {
                line = line.trim();
                if (line.startsWith("[") && line.endsWith("]")) {
                    general = "[General]".equals(line);
                } else if (general && line.startsWith("android_launch_on_boot=")) {
                    return "true".equals(line.substring("android_launch_on_boot=".length()).trim());
                }
            }
        } catch (Exception e) {
            Log.d(TAG, "Settings unavailable", e);
        }
        return false;
    }

    private static void record(Context context, String message, boolean append) {
        Log.i(TAG, message);
        try (FileOutputStream stream = context.openFileOutput(DIAGNOSTICS,
                append ? Context.MODE_APPEND : Context.MODE_PRIVATE)) {
            stream.write((System.currentTimeMillis() + " " + message + "\n").getBytes(StandardCharsets.UTF_8));
        } catch (Exception e) {
            Log.w(TAG, "Cannot save boot diagnostics", e);
        }
    }

    public static String getDiagnostics(Context context) {
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                context.openFileInput(DIAGNOSTICS), StandardCharsets.UTF_8))) {
            StringBuilder result = new StringBuilder();
            String line;
            while ((line = reader.readLine()) != null) {
                result.append(line).append('\n');
            }
            return result.toString();
        } catch (Exception e) {
            return "";
        }
    }

    private static PendingIntent launchAlarm(Context context, int flags) {
        Intent intent = new Intent(context, BootLaunchReceiver.class).setAction(LAUNCH);
        return PendingIntent.getBroadcast(context, 6068, intent,
                flags | PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_ONE_SHOT);
    }

    // If the user opens QZ during the grace period, do not bring it back a second time.
    public static void cancelPendingLaunch(Context context) {
        try {
            PendingIntent pending = launchAlarm(context, PendingIntent.FLAG_NO_CREATE);
            if (pending != null) {
                AlarmManager alarms = (AlarmManager) context.getSystemService(Context.ALARM_SERVICE);
                if (alarms != null) alarms.cancel(pending);
                pending.cancel();
                record(context, "Canceled pending launch: QZ opened", true);
            }
        } catch (RuntimeException e) {
            Log.w(TAG, "Cannot cancel boot alarm", e);
        }
    }

    @Override public void onReceive(Context context, Intent intent) {
        String action = intent.getAction();
        if (Intent.ACTION_BOOT_COMPLETED.equals(action)) {
            if (!enabled(context)) {
                Log.i(TAG, "Boot received; disabled");
                return;
            }
            record(context, "Boot received; scheduling dashboard launch", false);
            try {
                AlarmManager alarms = (AlarmManager) context.getSystemService(Context.ALARM_SERVICE);
                if (alarms == null) {
                    record(context, "AlarmManager unavailable", true);
                    return;
                }
                PendingIntent pending = launchAlarm(context, PendingIntent.FLAG_CANCEL_CURRENT);
                long when = SystemClock.elapsedRealtime() + DELAY_MS;
                // Inexact by design: no new exact-alarm permission. Android may defer delivery.
                if (Build.VERSION.SDK_INT >= 23) {
                    alarms.setAndAllowWhileIdle(AlarmManager.ELAPSED_REALTIME_WAKEUP, when, pending);
                } else {
                    alarms.set(AlarmManager.ELAPSED_REALTIME_WAKEUP, when, pending);
                }
            } catch (RuntimeException e) {
                record(context, "Scheduling failed: " + e, true);
            }
        } else if (LAUNCH.equals(action)) {
            if (!enabled(context)) {
                record(context, "Launch skipped; disabled", true);
                return;
            }
            try {
                boolean overlay = Build.VERSION.SDK_INT < 23 || Settings.canDrawOverlays(context);
                record(context, "Launch attempt; overlay permission=" + overlay, true);
                Intent dashboard = new Intent(context, CustomQtActivity.class)
                        .setAction(Intent.ACTION_MAIN)
                        .addCategory(Intent.CATEGORY_LAUNCHER)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
                context.startActivity(dashboard);
                // Android may silently deny background activity starts; this is not proof of success.
                record(context, "Launch requested", true);
            } catch (RuntimeException e) {
                record(context, "Launch failed: " + e, true);
            }
        }
    }
}
