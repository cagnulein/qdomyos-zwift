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

import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;

public class FloatingHandler {
    static Context _context;
    static public int _port = 0;
    static Intent _intent = null;
    // the size the user chose, in dp (floating_width_v2, floating_height_v2); the window is made smaller
    // while the screen is smaller (FloatingWindowGFG)
    static public int _width;
    static public int _height;
    static public int _alpha;
    static public String _htmlPage = "floating.htm";
    // TalkBack labels of the resize handle (FloatingWindowGFG), translated by QZ (homeform::floatingOpen)
    static public String _resizeLabel = "Resize window";
    static public String _largerLabel = "Larger window";
    static public String _smallerLabel = "Smaller window";

    public static void setResizeLabels(String resize, String larger, String smaller) {
        _resizeLabel = resize;
        _largerLabel = larger;
        _smallerLabel = smaller;
    }

    // the button that minimizes the window, and its bubble (FloatingBubble)
    static public String _minimizeLabel = "Minimize window";
    static public String _bubbleLabel = "QZ workout window, minimized";
    static public String _bubbleQuestionLabel = "Peloton question waiting for an answer";
    static public String _bubbleMoveLabel = "Move to the other side";
    static public String _bubbleCloseLabel = "Close window";
    // The window is minimized to its bubble. Only while it is open: the next one opens in full, except when a change
    // of theme opens it again (homeform::floatingRestyle)
    static public volatile boolean _minimized = false;
    // Opened from the bubble to answer the Peloton question: minimized again after the answer. A change of theme
    // before the answer opens it as the bubble again: the page asks again, and the bubble shows it
    static public volatile boolean _minimizeAfterAnswer = false;

    public static void setBubbleLabels(String minimize, String bubble, String question, String move, String close) {
        _minimizeLabel = minimize;
        _bubbleLabel = bubble;
        _bubbleQuestionLabel = question;
        _bubbleMoveLabel = move;
        _bubbleCloseLabel = close;
    }

    // true if the window opened; without the overlay permission its system screen opens instead
    public static boolean show(Context context, int port, int width, int height, int transparency, String htmlPage) {
        _context = context;
        _port = port;
        _width = width;
        _height = height;
        _alpha = transparency;
        _htmlPage = htmlPage;

        if (checkOverlayDisplayPermission()) {
            if (_intent == null)
                _intent = new Intent(context, FloatingWindowGFG.class);
            context.startService(_intent);
            return true;
        } else {
            Intent intent = new Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:" + _context.getPackageName()));
            Activity a = (Activity) _context;
            a.startActivityForResult(intent, -1);
            _minimized = false;
            _minimizeAfterAnswer = false;
            return false;
        }
    }

    public static void hide() {
        if(_intent != null)
            _context.stopService(_intent);
        _minimized = false;
        _minimizeAfterAnswer = false;
    }

   private static boolean checkOverlayDisplayPermission() {
		  // Android Version is lesser than Marshmallow
		    // or the API is lesser than 23
			// doesn't need 'Display over other apps' permission enabling.
		  if (Build.VERSION.SDK_INT > Build.VERSION_CODES.M) {
			   // If 'Display over other apps' is not enabled it
				  // will return false or else true
                                if (!Settings.canDrawOverlays(_context)) {
                                         return false;
					} else {
					 return true;
					}
			} else {
			   return true;
				}
	 }
}
