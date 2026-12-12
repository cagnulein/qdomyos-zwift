package org.cagnulen.qdomyoszwift;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.os.IBinder;
import androidx.core.app.NotificationCompat;
import android.content.pm.ServiceInfo;
import org.cagnulen.qdomyoszwift.QLog;

public class ForegroundService extends Service {
	 public static final String CHANNEL_ID = "ForegroundServiceChannel";
         private static final String EXTRA_FOREGROUND_SERVICE_TYPE = "FOREGROUND_SERVICE_TYPE";
         private static final int FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE = 0x10;

         // own id: ShellService (iFit over adb) puts its placeholder on 1, and the live updates repost often
         public static final int NOTIFICATION_ID = 1338;
         static final String ACTION_DISMISSED = "org.cagnulen.qdomyoszwift.NOTIFICATION_DISMISSED";
         // Notification.EXTRA_REQUEST_PROMOTED_ONGOING: androidx.core 1.17 setRequestPromotedOngoing() puts
         // just this extra, so it works with the androidx.core in use and is ignored below Android 16
         private static final String EXTRA_REQUEST_PROMOTED_ONGOING = "android.requestPromotedOngoing";

         /**
          * Builds the QZ notification; the service and the live updates share it, so both look the same.
          *
          * @param chronometerBase wall-clock time (ms) the workout started from: above 0 the system shows
          *                        a running stopwatch from it, 0 keeps the default time of posting, below 0
          *                        shows no time (the paused time is in the title then)
          * @param chip            Android 16 and newer, during a workout: asks for a Live Update, a chip in the
          *                        status bar; its text (up to ~7 characters), or "" for the system default
          *                        (the stopwatch, else the icon only); null - a plain notification, no chip
          */
         static Notification build(Context context, String title, String text, long chronometerBase, String chip) {
                  // the same launch as the app icon: brings the running task to the front, no second activity
                  Intent notificationIntent = new Intent(context, CustomQtActivity.class)
                          .setAction(Intent.ACTION_MAIN)
                          .addCategory(Intent.CATEGORY_LAUNCHER)
                          .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                  PendingIntent pendingIntent = PendingIntent.getActivity(context,
                          0, notificationIntent, PendingIntent.FLAG_IMMUTABLE);
                  Intent dismissIntent = new Intent(context, ForegroundService.class).setAction(ACTION_DISMISSED);
                  PendingIntent deleteIntent = PendingIntent.getService(context,
                          1, dismissIntent, PendingIntent.FLAG_IMMUTABLE);
                  NotificationCompat.Builder builder = new NotificationCompat.Builder(context, CHANNEL_ID)
                          .setContentTitle(title)
                          .setContentText(text)
                          .setSmallIcon(R.drawable.ic_stat_qz)
                          .setContentIntent(pendingIntent)
                          .setDeleteIntent(deleteIntent)
                          .setOnlyAlertOnce(true);
                  if (chronometerBase > 0) {
                      builder.setWhen(chronometerBase).setUsesChronometer(true).setShowWhen(true);
                  } else if (chronometerBase < 0) {
                      builder.setShowWhen(false);
                  }
                  boolean liveUpdate = chip != null && Build.VERSION.SDK_INT >= 36;
                  if (liveUpdate) {
                      // a Live Update must be ongoing; from Android 14 the user can still swipe it away
                      builder.setOngoing(true);
                      builder.getExtras().putBoolean(EXTRA_REQUEST_PROMOTED_ONGOING, true);
                  }
                  Notification notification = builder.build();
                  if (Build.VERSION.SDK_INT >= 36 && liveUpdate && !chip.isEmpty()) {
                      // the chip text has no setter in androidx.core 1.12: set it on the platform builder (API 36)
                      notification = Notification.Builder.recoverBuilder(context, notification)
                              .setShortCriticalText(chip)
                              .build();
                  }
                  return notification;
         }

	 @Override
	 public void onCreate() {
		  super.onCreate();
		}
	 @Override
	 public int onStartCommand(Intent intent, int flags, int startId) {
                  if (intent != null && ACTION_DISMISSED.equals(intent.getAction())) {
                      // the user swiped the notification away (possible from Android 14): stop the live updates,
                      // otherwise the next one would bring it back
                      NotificationClient.onDismissed();
                      return START_NOT_STICKY;
                  }
		  String input = intent.getStringExtra("inputExtra");
		  createNotificationChannel();
                  String liveTitle = NotificationClient.liveTitle;
                  Notification notification = liveTitle != null
                          ? build(this, liveTitle, NotificationClient.liveText, NotificationClient.liveChronometerBase(),
                                  NotificationClient.liveChip)
                          : build(this, input, input, 0, null);

                                        try {
                                             int serviceType = intent.getIntExtra(EXTRA_FOREGROUND_SERVICE_TYPE, FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
                                             if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                                                startForeground(NOTIFICATION_ID, notification, serviceType);
                                             } else {
                                                startForeground(NOTIFICATION_ID, notification);
                                             }
                                         } catch (Exception e) {
                                             QLog.e("ForegroundService", "Failed to start foreground service", e);
                                             if (!NotificationClient.isRequested())
                                                 stopSelf(startId);
                                             return START_NOT_STICKY;
                                         }
                  if (!NotificationClient.isRequested()) {
                      // The system restarted the service after the process was killed (low memory, a crash; a
                      // swipe from Recents is covered by stopWithTask in the manifest) and delivered a start still
                      // pending from then. QZ does not run in this process, so the notification would stay with
                      // nothing behind it. Stop here; startForeground() above is still needed, because a start
                      // from startForegroundService() that never reaches it crashes the app.
                      QLog.d("ForegroundService", "restarted without QZ: stopping");
                      stopForeground(true);
                      stopSelf(startId);
                      return START_NOT_STICKY;
                  }
		  //do heavy work on a background thread
		  //stopSelf();
		  return START_NOT_STICKY;
		}
	 @Override
	 public void onDestroy() {
		  super.onDestroy();
		}

	 @Override
	 public IBinder onBind(Intent intent) {
		  return null;
		}
	 private void createNotificationChannel() {
		  if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
			   NotificationChannel serviceChannel = new NotificationChannel(
				        CHANNEL_ID,
						  "Foreground Service Channel",
						  NotificationManager.IMPORTANCE_DEFAULT
						);
				NotificationManager manager = getSystemService(NotificationManager.class);
				manager.createNotificationChannel(serviceChannel);
				}
	 }
}
