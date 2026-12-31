package org.cagnulen.qdomyoszwift;

import android.app.Notification;
import android.app.NotificationManager;
import android.content.Context;
import android.content.Intent;
import android.app.PendingIntent;
import android.graphics.Color;
import android.graphics.BitmapFactory;
import android.app.NotificationChannel;

public class NotificationClient
{
	 private static NotificationManager m_notificationManager;
	 private static Notification.Builder m_builder;
         private static Context _context;
         // set on the Qt thread, read by ForegroundService on the main thread
         private static volatile Intent serviceIntent = null;

         private static final String EXTRA_FOREGROUND_SERVICE_TYPE = "FOREGROUND_SERVICE_TYPE";
         private static final int FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE = 0x10;

	 public NotificationClient() {}

         // set by the notification's delete intent; until the service is started again, live updates would
         // only bring back what the user swiped away
         private static volatile boolean dismissed = false;
         private static volatile long chronometerBase = 0;
         // the last live line: a service (re)started after it shows it instead of the plain title, because
         // the caller posts only when the line changes and a paused line does not
         static volatile String liveTitle = null;
         static volatile String liveText = null;
         static volatile String liveChip = null;

         static long liveChronometerBase() {
             return chronometerBase;
         }

	 public static void notify(Context context, String message) {
                  _context = context;
                  dismissed = false;
                  serviceIntent = new Intent(context, ForegroundService.class);
		  serviceIntent.putExtra("inputExtra", message);
                  serviceIntent.putExtra(EXTRA_FOREGROUND_SERVICE_TYPE,
                                         FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);

		  if (android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.O) {
			   context.startForegroundService(serviceIntent);
		  } else {
		      context.startService(serviceIntent);
		  }
	 }

         public static void hide() {
             if(serviceIntent != null) {
                _context.stopService(serviceIntent);
                serviceIntent = null;
             }
         }

         /**
          * True while QZ, in this process, wants the service: notify() was called and hide() was not.
          * False in a new process the system started only to restart the service (QZ was swiped away from
          * Recents or killed): nothing of QZ runs there.
          */
         static boolean isRequested() {
             return serviceIntent != null;
         }

         static void onDismissed() {
             dismissed = true;
         }

         /**
          * Replaces the text of the running notification (same id, no sound: setOnlyAlertOnce).
          * Posts nothing until notify() asked for the service (or after hide()) and after the user swiped the
          * notification away, but always remembers the line for the next start of the service.
          *
          * @param elapsedMs workout time; while running the system stopwatch counts on from it
          * @param running   false on pause or stop: no stopwatch, the caller puts the time in the title
          * @param chip      Android 16 and newer: the status bar chip during a workout - its text, "" for the
          *                  stopwatch, null for no chip (see ForegroundService.build)
          */
         public static void update(Context context, String title, String text, long elapsedMs, boolean running,
                                   String chip) {
             long base = -1;
             if (running) {
                 // elapsed comes in whole seconds and the call is not exactly periodic: keep the previous base
                 // unless it drifted, otherwise the stopwatch would jump back and forth by a second
                 long candidate = System.currentTimeMillis() - elapsedMs;
                 base = (chronometerBase > 0 && Math.abs(candidate - chronometerBase) < 2000) ? chronometerBase : candidate;
             }
             chronometerBase = base;
             liveTitle = title;
             liveText = text;
             liveChip = chip;
             if (serviceIntent == null || dismissed)
                 return;
             NotificationManager manager = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
             if (manager != null)
                 manager.notify(ForegroundService.NOTIFICATION_ID,
                                ForegroundService.build(context, title, text, base, chip));
         }
}
