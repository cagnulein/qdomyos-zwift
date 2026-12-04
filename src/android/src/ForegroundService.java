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

         /**
          * Builds the QZ notification; the service and the live updates share it, so both look the same.
          *
          * @param chronometerBase wall-clock time (ms) the workout started from: above 0 the system shows
          *                        a running stopwatch from it, 0 keeps the default time of posting, below 0
          *                        shows no time (the paused time is in the title then)
          */
         static Notification build(Context context, String title, String text, long chronometerBase) {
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
                  return builder.build();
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
                          ? build(this, liveTitle, NotificationClient.liveText, NotificationClient.liveChronometerBase())
                          : build(this, input, input, 0);

                                        try {
                                             int serviceType = intent.getIntExtra(EXTRA_FOREGROUND_SERVICE_TYPE, FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE);
                                             if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                                                startForeground(NOTIFICATION_ID, notification, serviceType);
                                             } else {
                                                startForeground(NOTIFICATION_ID, notification);
                                             }
                                         } catch (Exception e) {
                                             QLog.e("ForegroundService", "Failed to start foreground service", e);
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
