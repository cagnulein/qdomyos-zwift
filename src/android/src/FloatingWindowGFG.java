// https://www.geeksforgeeks.org/how-to-make-a-floating-window-application-in-android/

package org.cagnulen.qdomyoszwift;

import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.text.Editable;
import android.text.TextWatcher;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.LayoutInflater;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.TextView;
import android.widget.Toast;
import android.webkit.WebView;
import android.webkit.WebSettings;
import android.webkit.WebViewClient;
import org.cagnulen.qdomyoszwift.QLog;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.webkit.JavascriptInterface;
import androidx.constraintlayout.widget.ConstraintLayout;

public class FloatingWindowGFG extends Service {

	 // The reference variables for the
	 // ViewGroup, WindowManager.LayoutParams,
	 // WindowManager, Button, EditText classes are created
	 private ViewGroup floatView;
	 private int LAYOUT_TYPE;
	 private WindowManager.LayoutParams floatWindowLayoutParam;
	 private WindowManager windowManager;
	 private Button maximizeBtn;
	 private Handler handler;
	 private Runnable paddingTimeoutRunnable;
	 private boolean isDraggingEnabled = false;
	 private boolean isExpanded = false;
	 private int expandedExtra = 0;
	 // The Peloton question of the page while it waits for an answer: its height in dp, 0 with no question.
	 // The window is at least that high, or its Yes and No are cut (setQuestionHeight)
	 private int questionHeightDp = 0;
	 // the screen size the window was last fitted to (onCreate, onConfigurationChanged)
	 private int screenWidthPx = 0;
	 private int screenHeightPx = 0;
	 private int screenDensityDpi = 0;
	 // The horizontal layout (hfloating.htm) sizes the window from its bar, in dp, not from the height setting:
	 // a fixed height left a black area above the bar, or cut it, depending on the page and the screen.
	 private boolean horizontalLayout = false;
	 private int horizontalBarDp = 70; // .horizontal-bar height in hfloating.htm
	 // Modern look (ui_modern): the window has rounded corners, Material 3 Corner Large
	 private boolean modernLook = false;
	 private static final int MODERN_CORNER_DP = 16;
	 private int currentMarginDp = 0;
	 // While the drag margins are shown the horizontal window is moved up by this much, so the bar stays
	 // where it was. The position at rest (saved, bounds) is y + marginShiftPx. Always 0 for the classic one.
	 private int marginShiftPx = 0;
	 private WebView webView;
	 private int originalMargin = 20; // in dp, matching the XML layout
	 private int reducedMargin = 2;   // minimal margin when not dragging
	 // Resize by the bottom right corner: a handle shown with the drag margins (Material 3 drag handle: a 4dp
	 // stroke, 6dp while dragged, a 48dp touch area). The size goes to floating_width_v2/floating_height_v2.
	 private static final int RESIZE_HANDLE_DP = 48;
	 private static final int MIN_SIZE_DP = 150;
	 private ResizeHandleView resizeHandle;
	 private TextView resizeSizeLabel;
	 private boolean resizing = false;
	 // The handle colours: classic - white, the blue of its buttons while dragged; modern - the muted text and
	 // the accent of the chosen theme, from the URL fragment of the page (main.qml floatingThemeFragment)
	 private int handleColor = 0xFFFFFFFF;
	 private int handleActiveColor = 0xFF4C70BF;

	 // the new size in dp, when a resize ends: QZ saves it (homeform.cpp)
	 private static native void nativeOnFloatingResized(int widthDp, int heightDp);

	 // Minimized (FloatingHandler._minimized): the window is transparent, its page stays connected, and the bubble
	 // shows instead. The button for it is in the top left corner, with the drag margins as the resize handle: the top
	 // right one has the buttons of the horizontal page.
	 private FloatingBubble bubble;
	 private MinimizeButtonView minimizeButton;
	 // The second tap of a double tap on the bubble must not press a button of the page that opens under the
	 // finger: the "+" of the treadmill speed, the Yes of a Peloton question
	 private long expandedAt = 0;
	 private View.OnTouchListener dragListener;

	 // the bubble was closed: QZ closes the window, as with the Close of the page (homeform.cpp)
	 private static native void nativeOnFloatingClosed();

         // Retrieve the user preference node for the package com.mycompany
         SharedPreferences sharedPreferences;

         // Preference key name
         final String PREF_NAME_X = "floatWindowLayoutUpdateParamX";
         final String PREF_NAME_Y = "floatWindowLayoutUpdateParamY";

	 // As FloatingWindowGFG inherits Service class,
	 // it actually overrides the onBind method
	 @Override
	 public IBinder onBind(Intent intent) {
		  return null;
		}

	 // Not sticky: QZ opens the window itself (FloatingHandler.show). With the default, START_STICKY, the system
	 // brought back an empty window, with no QZ behind it, after the process was killed (a swipe from Recents is
	 // covered by stopWithTask in the manifest).
	 @Override
	 public int onStartCommand(Intent intent, int flags, int startId) {
		  if (FloatingHandler._intent == null) {
		      // a start still pending when the process died, delivered to a new process without QZ
		      QLog.d("QZ", "floating window restarted without QZ: stopping");
		      stopSelf(startId);
		  }
		  return START_NOT_STICKY;
		}

	 @Override
	 public void onCreate() {
		  super.onCreate();

		  // Initialize handler for timeout operations
		  handler = new Handler(Looper.getMainLooper());
		  // the page may carry the theme of the modern look as its URL fragment (homeform::floatingOpen)
		  horizontalLayout = FloatingHandler._htmlPage.startsWith("hfloating.htm");
		  modernLook = FloatingHandler._htmlPage.contains("modern=1");
		  if (modernLook) {
		      handleColor = themeColor("muted", 0xFFA2A8B3);
		      handleActiveColor = themeColor("accent", 0xFFB69DF8);
		  }

		  // The screen height and width are calculated, cause
		  // the height and width of the floating window is set depending on this
                  /*DisplayMetrics metrics = getApplicationContext().getResources().getDisplayMetrics();
		  int width = metrics.widthPixels;
                  int height = metrics.heightPixels;*/

		  // To obtain a WindowManager of a different Display,
		  // we need a Context for that display, so WINDOW_SERVICE is used
		  windowManager = (WindowManager) getSystemService(WINDOW_SERVICE);

		  // A LayoutInflater instance is created to retrieve the
		  // LayoutInflater for the floating_layout xml
		  LayoutInflater inflater = (LayoutInflater) getBaseContext().getSystemService(LAYOUT_INFLATER_SERVICE);

		  // inflate a new view hierarchy from the floating_layout xml
		  floatView = (ViewGroup) inflater.inflate(R.layout.floating_layout, null);
		  if (modernLook) {
		      // the same colour as the layout (#CC000000), with rounded corners; the page inside is clipped to
		      // them as well
		      GradientDrawable background = new GradientDrawable();
		      background.setColor(0xCC000000);
		      background.setCornerRadius(MODERN_CORNER_DP * getResources().getDisplayMetrics().density);
		      floatView.setBackground(background);
		      floatView.setClipToOutline(true);
		  }

                  webView = (WebView)floatView.findViewById(R.id.webview);
		  webView.setWebViewClient(new WebViewClient(){
			   public boolean shouldOverrideUrlLoading(WebView view, String url) {
					 view.loadUrl(url);
					 return true;
					}
		  });
                  WebSettings settings = webView.getSettings();
                  settings.setJavaScriptEnabled(true);
                  
                  // Add JavaScript interface for communication with HTML
                  webView.addJavascriptInterface(new WebAppInterface(), "Android");
                  
                  webView.loadUrl("http://localhost:" + FloatingHandler._port + "/floating/" + FloatingHandler._htmlPage);
                  webView.clearView();
                  webView.measure(100, 100);
                  webView.setAlpha(Float.valueOf(FloatingHandler._alpha) / 100.0f);
                  settings.setBuiltInZoomControls(true);
                  settings.setDisplayZoomControls(false);
                  settings.setUseWideViewPort(true);
                  settings.setDomStorageEnabled(true);
                  QLog.d("QZ","loadurl");
                  
                  // Initially set reduced margin for normal operation
                  setWebViewMargin(reducedMargin);


		  // WindowManager.LayoutParams takes a lot of parameters to set the
		  // the parameters of the layout. One of them is Layout_type.
		  if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
			   // If API Level is more than 26, we need TYPE_APPLICATION_OVERLAY
				LAYOUT_TYPE = WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY;
				} else if (Build.VERSION.SDK_INT == Build.VERSION_CODES.N_MR1) {
				// Android 7.1.1 refuses a TYPE_TOAST window of an app with targetSdk over 25: addView() throws a
				// BadTokenException and QZ closes. TYPE_PHONE needs the overlay permission, which FloatingHandler
				// has already checked
				LAYOUT_TYPE = WindowManager.LayoutParams.TYPE_PHONE;
				} else {
				// API 21-24: TYPE_TOAST works best
				LAYOUT_TYPE = WindowManager.LayoutParams.TYPE_TOAST;
				}

			// Now the Parameter of the floating-window layout is set.
		  // 1) The Width of the window will be 55% of the phone width.
		  // 2) The Height of the window will be 58% of the phone height.
		  // 3) Layout_Type is already set.
		  // 4) Next Parameter is Window_Flag. Here FLAG_NOT_FOCUSABLE is used. But
		  // problem with this flag is key inputs can't be given to the EditText.
		  // This problem is solved later.
		  // 5) Next parameter is Layout_Format. System chooses a format that supports
		  // translucency by PixelFormat.TRANSLUCENT

		  floatWindowLayoutParam = new WindowManager.LayoutParams(
                                         currentWidth(),
                                         currentHeight(),
					 LAYOUT_TYPE,
					 WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
					 PixelFormat.TRANSLUCENT
					);

		  // The Gravity of the Floating Window is set.
		  // Use TOP | LEFT for free positioning without constraints
		  floatWindowLayoutParam.gravity = Gravity.TOP | Gravity.LEFT;

		  // X and Y value of the window is set
		  floatWindowLayoutParam.x = 0;
		  floatWindowLayoutParam.y = 0;

                  sharedPreferences = getSharedPreferences("FloatingWindowGFG",MODE_PRIVATE);
                  floatWindowLayoutParam.x = sharedPreferences.getInt(PREF_NAME_X, floatWindowLayoutParam.x);
                  floatWindowLayoutParam.y = sharedPreferences.getInt(PREF_NAME_Y, floatWindowLayoutParam.y);
                  // The window can be taller than when its position was saved, or the screen smaller (rotated,
                  // folded): kept inside it, without saving the position, so it goes back there when it fits
                  keepInsideScreen();
                  screenWidthPx = getResources().getDisplayMetrics().widthPixels;
                  screenHeightPx = getResources().getDisplayMetrics().heightPixels;
                  screenDensityDpi = getResources().getDisplayMetrics().densityDpi;

		  // The ViewGroup that inflates the floating_layout.xml is
		  // added to the WindowManager with all the parameters
		  windowManager.addView(floatView, floatWindowLayoutParam);
		  addResizeHandle();
		  addMinimizeButton();
		  bubble = new FloatingBubble(this, windowManager, sharedPreferences, LAYOUT_TYPE);
		  if (FloatingHandler._minimized) {
		      // opened again by a change of theme while it was minimized (homeform::floatingRestyle)
		      minimize();
		  }
		  webView.setOnTouchListener(new View.OnTouchListener() {
			   @Override
			   public boolean onTouch(View v, MotionEvent event) {
				    return event.getDownTime() - expandedAt < ViewConfiguration.getDoubleTapTimeout();
				}
		  });


		  // Another feature of the floating window is, the window is movable.
		  // The window can be moved at any position on the screen.
		  dragListener = new View.OnTouchListener() {
			   final WindowManager.LayoutParams floatWindowLayoutUpdateParam = floatWindowLayoutParam;
				int initialX;
				int initialY;
				float initialTouchX;
				float initialTouchY;
				boolean isDragging = false;
				final int TOUCH_THRESHOLD = ViewConfiguration.get(FloatingWindowGFG.this).getScaledTouchSlop(); // density-aware threshold for distinguishing tap vs drag

				@Override
				public boolean onTouch(View v, MotionEvent event) {

                                         QLog.d("QZ","onTouch action: " + event.getAction());

					 switch (event.getAction()) {
						  case MotionEvent.ACTION_DOWN:
						      // Store initial positions
						      initialX = floatWindowLayoutUpdateParam.x;
								// at rest: the drag margins shown by this touch move the horizontal window up
								initialY = floatWindowLayoutUpdateParam.y + marginShiftPx;
								initialTouchX = event.getRawX();
								initialTouchY = event.getRawY();
								isDragging = false;
								
								// Enable dragging for 5 seconds
								enableDraggingTemporarily();
								break;

						  case MotionEvent.ACTION_MOVE:
						      // Calculate distance moved
						      float deltaX = event.getRawX() - initialTouchX;
								float deltaY = event.getRawY() - initialTouchY;
								
								// Check if we've moved enough to consider this a drag
								if (!isDragging && (Math.abs(deltaX) > TOUCH_THRESHOLD || Math.abs(deltaY) > TOUCH_THRESHOLD)) {
								    isDragging = true;
								}
								
								// Only allow dragging if it's temporarily enabled
								if (isDragging && isDraggingEnabled) {
								    // Get screen dimensions for boundary checking
								    DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
								    int screenWidth = displayMetrics.widthPixels;
								    int screenHeight = displayMetrics.heightPixels;
								    
								    // Calculate new position
								    int newX = initialX + (int) deltaX;
								    int newY;
								    
								    // Apply boundary constraints
								    // Keep window within screen bounds
								    // (the horizontal window: as it is at rest, without the drag margins)
								    int windowWidth = floatWindowLayoutUpdateParam.width;
								    int windowHeight = horizontalLayout ? horizontalHeight(reducedMargin) : floatWindowLayoutUpdateParam.height;
								    int restY = initialY + (int) deltaY;
								    
								    if (newX < 0) newX = 0;
								    if (restY < 0) restY = 0;
								    if (newX + windowWidth > screenWidth) newX = screenWidth - windowWidth;
								    if (restY + windowHeight > screenHeight) restY = screenHeight - windowHeight;
								    if (marginShiftPx > restY) marginShiftPx = Math.max(restY, 0);
								    newY = restY - marginShiftPx;
								    
								    // Update position
								    floatWindowLayoutUpdateParam.x = newX;
								    floatWindowLayoutUpdateParam.y = newY;

                                                                    // Save position to preferences
                                                                    SharedPreferences.Editor myEdit = sharedPreferences.edit();
                                                                    myEdit.putInt(PREF_NAME_X, floatWindowLayoutUpdateParam.x);
                                                                    myEdit.putInt(PREF_NAME_Y, floatWindowLayoutUpdateParam.y + marginShiftPx);
                                                                    myEdit.apply(); // Use apply() instead of commit() for better performance

								    // Apply updated parameter to the WindowManager
								    windowManager.updateViewLayout(floatView, floatWindowLayoutUpdateParam);
								}
								break;

						  case MotionEvent.ACTION_UP:
						      // If it wasn't a drag, it's a tap - let the WebView handle it
						      if (!isDragging) {
						          return false; // Let the event propagate to WebView
						      }
						      isDragging = false;
						      break;
								}
							return isDragging && isDraggingEnabled; // Consume the event only if we're dragging and dragging is enabled
					}
			};
		  floatView.setOnTouchListener(dragListener);
	 }

    // It is called when stopService()
	 // method is called in MainActivity
	 @Override
	 public void onDestroy() {
		  super.onDestroy();
		  stopSelf();
		  // Window is removed from the screen
		  windowManager.removeView(floatView);
		  bubble.hide();
		  // and its page with it: otherwise the page stays alive (its timers, its connection to QZ) after the
		  // window is gone, and a change of theme closes and opens the window again (homeform::floatingRestyle);
		  // first the delayed tasks of the window (paddingTimeoutRunnable sets the margins of the WebView 5 s
		  // after a touch, and a touch of Close comes just before this)
		  handler.removeCallbacksAndMessages(null);
		  if (webView != null) {
			   webView.destroy();
		  }
		}
	 
	 // Method to enable dragging temporarily for 5 seconds
	 private void enableDraggingTemporarily() {
	     if (FloatingHandler._minimized) {
	         return;  // asked by the page for the tap on the answer that has just minimized the window
	     }
	     isDraggingEnabled = true;
	     
	     // Increase margin for better dragging experience
	     setWebViewMargin(originalMargin);
	     
	     // Cancel any existing timeout
	     if (paddingTimeoutRunnable != null) {
	         handler.removeCallbacks(paddingTimeoutRunnable);
	     }
	     
	     // Create new timeout runnable
	     paddingTimeoutRunnable = new Runnable() {
	         @Override
	         public void run() {
	             isDraggingEnabled = false;
	             // Restore reduced margin for normal operation
	             setWebViewMargin(reducedMargin);
	             QLog.d("QZ", "Dragging disabled after timeout, margin restored");
	         }
	     };
	     
	     // Schedule timeout for 5 seconds
	     handler.postDelayed(paddingTimeoutRunnable, 5000);
	 }
	 
	 // Method to expand window height dynamically
	 private void expandWindow(int additionalHeight) {
	     if (!isExpanded) {
	         isExpanded = true;
	         expandedExtra = additionalHeight;
	         floatWindowLayoutParam.height = currentHeight();
	         keepInsideScreen();
	         windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	         placeMinimizeButton();
	         QLog.d("QZ", "Window expanded to height: " + floatWindowLayoutParam.height);
	     }
	 }
	 
	 // Method to restore original window height
	 private void restoreWindow() {
	     if (isExpanded) {
	         isExpanded = false;
	         floatWindowLayoutParam.height = currentHeight();
	         // a panel opened at the bottom of the screen has moved the window up
	         moveToSavedY();
	         keepInsideScreen();
	         windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	         placeMinimizeButton();
	         QLog.d("QZ", "Window restored to height: " + floatWindowLayoutParam.height);
	     }
	 }

	 // The horizontal page measures its open panel again when its width changes (the drag margins narrow it
	 // and the labels wrap): keep the window as high as the panel. Another panel opened from this one keeps
	 // the height, as before (expandWindow does nothing while expanded).
	 private void resizeExpandedWindow(int additionalHeight) {
	     if (!horizontalLayout || !isExpanded || additionalHeight == expandedExtra
	             || floatView == null || !floatView.isAttachedToWindow()) {
	         return;
	     }
	     expandedExtra = additionalHeight;
	     // keep the bottom of the window, so the bar under the panel stays in place
	     int oldHeight = floatWindowLayoutParam.height;
	     floatWindowLayoutParam.height = currentHeight();
	     floatWindowLayoutParam.y += oldHeight - floatWindowLayoutParam.height;
	     if (floatWindowLayoutParam.y < 0) {
	         floatWindowLayoutParam.y = 0;
	     }
	     keepInsideScreen();
	     windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	     QLog.d("QZ", "Expanded window resized to height: " + floatWindowLayoutParam.height);
	 }
	 
	 // The page shows or closes its Peloton question (0), or the question wraps to another height. The window
	 // grows from where the user dragged it to, up from the bottom of the screen if needed, and goes back
	 // there. A window that is high enough already stays as it is.
	 private void fitToQuestion(int heightDp) {
	     if (heightDp == questionHeightDp || floatView == null || !floatView.isAttachedToWindow()) {
	         return;
	     }
	     questionHeightDp = heightDp;
	     // while minimized the window does not open by itself: the bubble shows that a question waits
	     bubble.setQuestion(heightDp > 0);
	     int height = currentHeight();
	     if (height != floatWindowLayoutParam.height) {
	         floatWindowLayoutParam.height = height;
	         moveToSavedY();
	         keepInsideScreen();
	         windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	         QLog.d("QZ", "Window for a question of " + heightDp + " dp: height " + floatWindowLayoutParam.height);
	     }
	     if (heightDp == 0 && FloatingHandler._minimizeAfterAnswer) {
	         minimize();
	     }
	 }

	 // The window gives its place to the bubble. It stays there, transparent and without touches: its page keeps
	 // running, so its numbers are current when the window comes back, and it still tells when a Peloton question
	 // comes. In a window that is not visible Chromium freezes the page after a while.
	 private void minimize() {
	     FloatingHandler._minimized = true;
	     FloatingHandler._minimizeAfterAnswer = false;
	     // the drag margins end now, not when their 5 s are over
	     if (paddingTimeoutRunnable != null) {
	         handler.removeCallbacks(paddingTimeoutRunnable);
	     }
	     isDraggingEnabled = false;
	     setWebViewMargin(reducedMargin);
	     showWindow(false);
	     bubble.show(floatWindowLayoutParam.y, questionHeightDp > 0);
	     QLog.d("QZ", "Floating window minimized");
	 }

	 private void showWindow(boolean show) {
	     floatWindowLayoutParam.alpha = show ? 1 : 0;
	     if (show) {
	         floatWindowLayoutParam.flags &= ~WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
	     } else {
	         floatWindowLayoutParam.flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
	     }
	     floatView.setImportantForAccessibility(show ? View.IMPORTANT_FOR_ACCESSIBILITY_AUTO
	             : View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
	     windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	 }

	 // A tap on the bubble: the window comes back at its place and size
	 void expandFromBubble() {
	     FloatingHandler._minimized = false;
	     FloatingHandler._minimizeAfterAnswer = questionHeightDp > 0;
	     expandedAt = SystemClock.uptimeMillis();
	     showWindow(true);
	     bubble.hide();
	     QLog.d("QZ", "Floating window expanded");
	 }

	 // The bubble was dropped on the "x", or closed by TalkBack
	 void closeFromBubble() {
	     bubble.hide();
	     QLog.d("QZ", "Floating window closed from its bubble");
	     nativeOnFloatingClosed();
	 }

	 private int dpToPx(int dp) {
	     return Math.round(dp * getResources().getDisplayMetrics().density);
	 }

	 // Window width in pixels: the width the user chose (dp), no wider than the screen. Only the window gets
	 // narrower: the chosen width comes back when the screen is wide enough again (onConfigurationChanged).
	 private int currentWidth() {
	     return Math.min(dpToPx(FloatingHandler._width), getResources().getDisplayMetrics().widthPixels);
	 }

	 // Window height in pixels. The classic layout uses the height the user chose (dp), no taller than the
	 // screen, and adds the panel height asked by the page as pixels. The horizontal layout is the bar plus
	 // the WebView margins plus the panel height asked by the page, all in dp (CSS px of the page), so the
	 // window fits the bar on any density. Both are at least as high as the Peloton question of the page; the
	 // classic layout keeps its height when the drag margins show, so they are counted from the start.
	 private int currentHeight() {
	     if (!horizontalLayout) {
	         DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	         int height = dpToPx(FloatingHandler._height) + (isExpanded ? expandedExtra : 0);
	         if (questionHeightDp > 0) {
	             height = Math.max(height, (int) Math.ceil(questionHeightDp * displayMetrics.density)
	                     + 2 * (int) (originalMargin * displayMetrics.density));
	         }
	         return Math.min(height, displayMetrics.heightPixels);
	     }
	     return horizontalHeight(currentMarginDp);
	 }

	 // Height of the horizontal window with the given WebView margin; no taller than the screen (landscape
	 // with the full controls panel). The bar is rounded up so a fractional density does not cut its last row.
	 private int horizontalHeight(int marginDp) {
	     DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	     int extra = isExpanded ? expandedExtra : 0;
	     int height = (int) Math.ceil(Math.max(horizontalBarDp + extra, questionHeightDp) * displayMetrics.density)
	             + 2 * (int) (marginDp * displayMetrics.density);
	     return Math.min(height, displayMetrics.heightPixels);
	 }

	 // Back to the y saved by the last drag; keepInsideScreen() goes after it. Not the x: a resize by the handle
	 // can move the window left without saving it, and a change of height has no reason to undo that.
	 private void moveToSavedY() {
	     // the saved y is the horizontal window at rest; while the drag margins show it stays moved up by them
	     int restY = sharedPreferences.getInt(PREF_NAME_Y, 0);
	     if (horizontalLayout) {
	         float density = getResources().getDisplayMetrics().density;
	         int shift = (int) (currentMarginDp * density) - (int) (reducedMargin * density);
	         marginShiftPx = Math.max(Math.min(shift, restY), 0);
	     }
	     floatWindowLayoutParam.y = restY - marginShiftPx;
	 }

	 // Adjust the position to keep the window within screen bounds
	 private void keepInsideScreen() {
	     DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	     // the horizontal window at rest, without its extra drag margins, fits the screen (while the margins
	     // show at the bottom edge Android keeps the bigger window on the screen and the bar goes up)
	     int screenHeight = displayMetrics.heightPixels + marginShiftPx;

	     if (floatWindowLayoutParam.y + floatWindowLayoutParam.height > screenHeight) {
	         floatWindowLayoutParam.y = screenHeight - floatWindowLayoutParam.height;
	         if (floatWindowLayoutParam.y < 0) {
	             floatWindowLayoutParam.y = 0;
	         }
	     }
	     if (floatWindowLayoutParam.x + floatWindowLayoutParam.width > displayMetrics.widthPixels) {
	         floatWindowLayoutParam.x = displayMetrics.widthPixels - floatWindowLayoutParam.width;
	     }
	     if (floatWindowLayoutParam.x < 0) {
	         floatWindowLayoutParam.x = 0;
	     }
	 }

	 // A rotation or a fold/unfold changes the screen size: the window takes again the size the user chose and
	 // the position saved by the last drag, as much as the new screen allows. Nothing is saved here, so a
	 // window made smaller or moved by a small screen gets its size and place back on a bigger one.
	 @Override
	 public void onConfigurationChanged(Configuration newConfig) {
	     super.onConfigurationChanged(newConfig);
	     if (floatView == null || !floatView.isAttachedToWindow()) {
	         return;
	     }
	     // only a new screen size or density: a change of theme, font or language keeps the window where it is (an
	     // open panel of the horizontal window has moved it from the saved position)
	     DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	     if (displayMetrics.widthPixels == screenWidthPx && displayMetrics.heightPixels == screenHeightPx
	             && displayMetrics.densityDpi == screenDensityDpi) {
	         return;
	     }
	     boolean newDensity = displayMetrics.densityDpi != screenDensityDpi;
	     screenWidthPx = displayMetrics.widthPixels;
	     screenHeightPx = displayMetrics.heightPixels;
	     screenDensityDpi = displayMetrics.densityDpi;
	     if (newDensity) {
	         // the sizes in px that the window keeps (the WebView margins, the rounded corners) were set for the
	         // old density; the shift of the drag margins is counted again in moveToSavedY()
	         ConstraintLayout.LayoutParams params = (ConstraintLayout.LayoutParams) webView.getLayoutParams();
	         int marginPx = (int) (currentMarginDp * displayMetrics.density);
	         params.setMargins(marginPx, marginPx, marginPx, marginPx);
	         webView.setLayoutParams(params);
	         if (modernLook && floatView.getBackground() instanceof GradientDrawable) {
	             ((GradientDrawable) floatView.getBackground()).setCornerRadius(MODERN_CORNER_DP * displayMetrics.density);
	         }
	         sizeResizeHandle();
	         placeMinimizeButton();
	     }
	     bubble.screenChanged();
	     // a drag of the handle goes on from the new screen
	     if (resizeHandle != null) {
	         resizeHandle.restartFromHere();
	     }
	     floatWindowLayoutParam.x = sharedPreferences.getInt(PREF_NAME_X, 0);
	     moveToSavedY();
	     floatWindowLayoutParam.width = currentWidth();
	     floatWindowLayoutParam.height = currentHeight();
	     keepInsideScreen();
	     windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	     QLog.d("QZ", "Floating window fitted to the screen: " + floatWindowLayoutParam.width + "x"
	             + floatWindowLayoutParam.height + " at " + floatWindowLayoutParam.x + "," + floatWindowLayoutParam.y);
	 }

	 // A colour of the theme in the URL fragment of the page ("floating.htm#modern=1&...&accent=%23B69DF8&..."),
	 // or the fallback when it is missing or not a colour
	 private static int themeColor(String key, int fallback) {
	     String page = FloatingHandler._htmlPage;
	     int hash = page.indexOf('#');
	     if (hash < 0) {
	         return fallback;
	     }
	     String fragment = "&" + page.substring(hash + 1) + "&";
	     int start = fragment.indexOf("&" + key + "=");
	     if (start < 0) {
	         return fallback;
	     }
	     start += key.length() + 2;
	     String value = Uri.decode(fragment.substring(start, fragment.indexOf('&', start)));
	     if (value.isEmpty()) {
	         return fallback;
	     }
	     try {
	         return Color.parseColor(value);
	     } catch (IllegalArgumentException e) {
	         return fallback;
	     }
	 }

	 // The resize handle over the bottom right corner of the page, and the size shown while it is dragged
	 private void addResizeHandle() {
	     resizeHandle = new ResizeHandleView(this);
	     ConstraintLayout.LayoutParams handleParams = new ConstraintLayout.LayoutParams(0, 0);
	     handleParams.endToEnd = ConstraintLayout.LayoutParams.PARENT_ID;
	     handleParams.bottomToBottom = ConstraintLayout.LayoutParams.PARENT_ID;
	     floatView.addView(resizeHandle, handleParams);

	     resizeSizeLabel = new TextView(this);
	     resizeSizeLabel.setTextColor(0xFFFFFFFF);
	     resizeSizeLabel.setTextSize(14);
	     resizeSizeLabel.setBackground(new GradientDrawable());
	     ((GradientDrawable) resizeSizeLabel.getBackground()).setColor(0xEB202124);
	     resizeSizeLabel.setVisibility(View.GONE);
	     ConstraintLayout.LayoutParams labelParams = new ConstraintLayout.LayoutParams(
	             ConstraintLayout.LayoutParams.WRAP_CONTENT, ConstraintLayout.LayoutParams.WRAP_CONTENT);
	     labelParams.startToStart = ConstraintLayout.LayoutParams.PARENT_ID;
	     labelParams.endToEnd = ConstraintLayout.LayoutParams.PARENT_ID;
	     labelParams.topToTop = ConstraintLayout.LayoutParams.PARENT_ID;
	     floatView.addView(resizeSizeLabel, labelParams);
	     sizeResizeHandle();
	 }

	 // The sizes in px of the handle and the size label, for the current density
	 private void sizeResizeHandle() {
	     ConstraintLayout.LayoutParams handleParams = (ConstraintLayout.LayoutParams) resizeHandle.getLayoutParams();
	     handleParams.width = dpToPx(RESIZE_HANDLE_DP);
	     handleParams.height = dpToPx(RESIZE_HANDLE_DP);
	     resizeHandle.setLayoutParams(handleParams);
	     resizeSizeLabel.setPadding(dpToPx(12), dpToPx(6), dpToPx(12), dpToPx(6));
	     ((GradientDrawable) resizeSizeLabel.getBackground()).setCornerRadius(dpToPx(16));
	     ConstraintLayout.LayoutParams labelParams = (ConstraintLayout.LayoutParams) resizeSizeLabel.getLayoutParams();
	     labelParams.topMargin = dpToPx(4);
	     resizeSizeLabel.setLayoutParams(labelParams);
	 }

	 private void addMinimizeButton() {
	     minimizeButton = new MinimizeButtonView(this);
	     ConstraintLayout.LayoutParams params = new ConstraintLayout.LayoutParams(0, 0);
	     params.leftToLeft = ConstraintLayout.LayoutParams.PARENT_ID;
	     floatView.addView(minimizeButton, params);
	     placeMinimizeButton();
	 }

	 // In the top left corner of the window. An open panel of the horizontal page has its Start/Pause there: the
	 // button is on the bar under the panel then.
	 private void placeMinimizeButton() {
	     ConstraintLayout.LayoutParams params = (ConstraintLayout.LayoutParams) minimizeButton.getLayoutParams();
	     boolean onBar = horizontalLayout && isExpanded;
	     params.topToTop = onBar ? ConstraintLayout.LayoutParams.UNSET : ConstraintLayout.LayoutParams.PARENT_ID;
	     params.bottomToBottom = onBar ? ConstraintLayout.LayoutParams.PARENT_ID : ConstraintLayout.LayoutParams.UNSET;
	     params.bottomMargin = onBar ? dpToPx(currentMarginDp + horizontalBarDp - RESIZE_HANDLE_DP) : 0;
	     params.width = dpToPx(RESIZE_HANDLE_DP);
	     params.height = dpToPx(RESIZE_HANDLE_DP);
	     minimizeButton.setLayoutParams(params);
	 }

	 // The button that minimizes the window to the bubble: drawn and touched only with the drag margins, at rest
	 // the corner of the page works as before. A drag that starts on it moves the window, as on the margin around.
	 private class MinimizeButtonView extends View {
	     private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
	     private final int touchSlop;
	     private float downRawX;
	     private float downRawY;
	     private boolean moved;

	     MinimizeButtonView(Context context) {
	         super(context);
	         touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
	         setContentDescription(FloatingHandler._minimizeLabel);
	         setClickable(true);
	         setOnClickListener(new OnClickListener() {
	             @Override
	             public void onClick(View v) {
	                 minimize();
	             }
	         });
	     }

	     @Override
	     protected void onDraw(Canvas canvas) {
	         if (!isDraggingEnabled) {
	             return;
	         }
	         float density = getResources().getDisplayMetrics().density;
	         float center = 20 * density;
	         paint.setStyle(Paint.Style.FILL);
	         paint.setColor(0xFF202124);
	         canvas.drawCircle(center, center, 14 * density, paint);
	         paint.setStyle(Paint.Style.STROKE);
	         paint.setStrokeWidth(2 * density);
	         paint.setColor(handleColor);
	         canvas.drawCircle(center, center, 14 * density, paint);
	         paint.setStrokeCap(Paint.Cap.ROUND);
	         paint.setStrokeWidth(2.5f * density);
	         canvas.drawLine(center - 6 * density, center, center + 6 * density, center, paint);
	     }

	     @Override
	     public boolean onTouchEvent(MotionEvent event) {
	         if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
	             if (!isDraggingEnabled) {
	                 return false;
	             }
	             moved = false;
	             downRawX = event.getRawX();
	             downRawY = event.getRawY();
	         } else if (Math.abs(event.getRawX() - downRawX) > touchSlop
	                 || Math.abs(event.getRawY() - downRawY) > touchSlop) {
	             moved = true;
	         }
	         dragListener.onTouch(floatView, event);
	         if (event.getActionMasked() == MotionEvent.ACTION_UP && !moved) {
	             performClick();
	         }
	         return true;
	     }

	     @Override
	     public CharSequence getAccessibilityClassName() {
	         return Button.class.getName();
	     }
	 }

	 // The screen in dp: the largest size the window can take
	 private int screenWidthDp() {
	     DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	     return (int) (displayMetrics.widthPixels / displayMetrics.density);
	 }

	 private int screenHeightDp() {
	     DisplayMetrics displayMetrics = getResources().getDisplayMetrics();
	     return (int) (displayMetrics.heightPixels / displayMetrics.density);
	 }

	 // A new size in dp for the window: within MIN_SIZE_DP and the screen; the horizontal window takes the width
	 // only (its height follows the bar and the open panel). The top left corner stays where it is.
	 private void applyResize(int widthDp, int heightDp) {
	     FloatingHandler._width = Math.max(MIN_SIZE_DP, Math.min(widthDp, screenWidthDp()));
	     if (!horizontalLayout) {
	         FloatingHandler._height = Math.max(MIN_SIZE_DP, Math.min(heightDp, screenHeightDp()));
	     }
	     floatWindowLayoutParam.width = currentWidth();
	     floatWindowLayoutParam.height = currentHeight();
	     keepInsideScreen();
	     windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	     updateSizeLabel(FloatingHandler._width, FloatingHandler._height);
	 }

	 private void updateSizeLabel(int widthDp, int heightDp) {
	     resizeSizeLabel.setText(horizontalLayout ? widthDp + " dp" : widthDp + " × " + heightDp + " dp");
	 }

	 private class ResizeHandleView extends View {
	     private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
	     private final RectF arc = new RectF();
	     private float startRawX;
	     private float startRawY;
	     private int startWidthDp;
	     private int startHeightDp;
	     // the size before the gesture, to save only a change; the finger that holds the handle
	     private int oldWidthDp;
	     private int oldHeightDp;
	     private int pointerId;
	     private boolean restart;
	     // held: a finger is on the handle; the resize starts (resizing) only when it moves past the touch slop,
	     // so that a tap goes to the page under the handle (the Close button of a page scrolled to its end)
	     private boolean held;
	     private float downRawX;
	     private float downRawY;
	     private long downTime;
	     private final int touchSlop;

	     ResizeHandleView(Context context) {
	         super(context);
	         touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
	         paint.setStyle(Paint.Style.STROKE);
	         paint.setStrokeCap(Paint.Cap.ROUND);
	         setContentDescription(FloatingHandler._resizeLabel);
	     }

	     @Override
	     protected void onDraw(Canvas canvas) {
	         // only with the drag margins: at rest the corner of the page shows as before
	         if (!isDraggingEnabled && !resizing) {
	             return;
	         }
	         float density = getResources().getDisplayMetrics().density;
	         paint.setColor(resizing ? handleActiveColor : handleColor);
	         paint.setStrokeWidth((resizing ? 6 : 4) * density);
	         // a quarter of a circle in the margin, around the corner of the page
	         float radius = 14 * density;
	         float inset = 8 * density;
	         float cx = getWidth() - inset - radius;
	         float cy = getHeight() - inset - radius;
	         arc.set(cx - radius, cy - radius, cx + radius, cy + radius);
	         canvas.drawArc(arc, 0, 90, false, paint);
	     }

	     // The screen changed while the handle is held: the next move starts from there, not from the old screen
	     void restartFromHere() {
	         restart = held;
	     }

	     // The gesture starts or goes on from the finger at the size on the screen: a size bigger than this screen
	     // (set for the other orientation) is not saved by a touch that does not move
	     private void startFrom(MotionEvent event, int index) {
	         // the raw position of a finger other than the first one (getRawX(int) is API 29+)
	         startRawX = event.getX(index) + event.getRawX() - event.getX();
	         startRawY = event.getY(index) + event.getRawY() - event.getY();
	         startWidthDp = Math.min(FloatingHandler._width, screenWidthDp());
	         startHeightDp = Math.min(FloatingHandler._height, screenHeightDp());
	     }

	     @Override
	     public boolean onTouchEvent(MotionEvent event) {
	         switch (event.getActionMasked()) {
	             case MotionEvent.ACTION_DOWN:
	                 // at rest the touch goes to the page under the handle
	                 if (!isDraggingEnabled) {
	                     return false;
	                 }
	                 held = true;
	                 resizing = false;
	                 restart = false;
	                 // the margins stay while the handle is held
	                 if (paddingTimeoutRunnable != null) {
	                     handler.removeCallbacks(paddingTimeoutRunnable);
	                 }
	                 pointerId = event.getPointerId(0);
	                 startFrom(event, 0);
	                 downRawX = startRawX;
	                 downRawY = startRawY;
	                 downTime = event.getDownTime();
	                 oldWidthDp = startWidthDp;
	                 oldHeightDp = startHeightDp;
	                 return true;
	             case MotionEvent.ACTION_MOVE:
	                 // only the finger that took the handle moves it
	                 int index = held ? event.findPointerIndex(pointerId) : -1;
	                 if (index >= 0) {
	                     if (restart) {
	                         restart = false;
	                         startFrom(event, index);
	                         downRawX = startRawX;
	                         downRawY = startRawY;
	                     }
	                     float rawX = event.getX(index) + event.getRawX() - event.getX();
	                     float rawY = event.getY(index) + event.getRawY() - event.getY();
	                     if (!resizing && (Math.abs(rawX - downRawX) > touchSlop || Math.abs(rawY - downRawY) > touchSlop)) {
	                         resizing = true;
	                         resizeSizeLabel.setVisibility(View.VISIBLE);
	                         invalidate();
	                     }
	                     if (resizing) {
	                         float density = getResources().getDisplayMetrics().density;
	                         applyResize(startWidthDp + Math.round((rawX - startRawX) / density),
	                                 startHeightDp + Math.round((rawY - startRawY) / density));
	                     }
	                 }
	                 return held;
	             case MotionEvent.ACTION_POINTER_UP:
	                 // another finger lifted: the gesture goes on
	                 if (event.getPointerId(event.getActionIndex()) != pointerId) {
	                     return held;
	                 }
	                 // the finger on the handle lifted first: the gesture ends here
	             case MotionEvent.ACTION_UP:
	             case MotionEvent.ACTION_CANCEL:
	                 if (!held) {
	                     return false;
	                 }
	                 held = false;
	                 enableDraggingTemporarily();
	                 if (resizing) {
	                     resizing = false;
	                     resizeSizeLabel.setVisibility(View.GONE);
	                     invalidate();
	                     saveSize(oldWidthDp, oldHeightDp);
	                 } else if (event.getActionMasked() == MotionEvent.ACTION_UP && !restart) {
	                     // (restart: the screen turned under the finger, its down point is from the old one)
	                     tapPage(event.getEventTime());
	                 }
	                 return true;
	         }
	         return held;
	     }

	     // A tap on the handle that did not move: the page under it gets it, as without the handle. Not with
	     // TalkBack: its double tap on the handle comes as a tap on it, and the elements of the page have their own
	     // nodes there
	     private void tapPage(long upTime) {
	         AccessibilityManager accessibility = (AccessibilityManager) getSystemService(Context.ACCESSIBILITY_SERVICE);
	         if (accessibility != null && accessibility.isTouchExplorationEnabled()) {
	             return;
	         }
	         int[] page = new int[2];
	         webView.getLocationOnScreen(page);
	         float x = downRawX - page[0];
	         float y = downRawY - page[1];
	         if (x < 0 || y < 0 || x >= webView.getWidth() || y >= webView.getHeight()) {
	             return;  // on the drag margin
	         }
	         // a finger on the touchscreen, as the real one
	         MotionEvent.PointerProperties[] finger = { new MotionEvent.PointerProperties() };
	         finger[0].id = 0;
	         finger[0].toolType = MotionEvent.TOOL_TYPE_FINGER;
	         MotionEvent.PointerCoords[] point = { new MotionEvent.PointerCoords() };
	         point[0].x = x;
	         point[0].y = y;
	         point[0].pressure = 1;
	         point[0].size = 1;
	         MotionEvent down = MotionEvent.obtain(downTime, downTime, MotionEvent.ACTION_DOWN, 1, finger, point,
	                 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0);
	         MotionEvent up = MotionEvent.obtain(downTime, upTime, MotionEvent.ACTION_UP, 1, finger, point,
	                 0, 0, 1, 1, 0, 0, InputDevice.SOURCE_TOUCHSCREEN, 0);
	         webView.dispatchTouchEvent(down);
	         webView.dispatchTouchEvent(up);
	         down.recycle();
	         up.recycle();
	     }

	     // TalkBack: Larger and Smaller window, by a tenth of the size, as actions of the handle. Custom actions,
	     // not ACTION_EXPAND/COLLAPSE: for those TalkBack shows its own names (Expand, Collapse) instead of these
	     // labels and reads the handle as "collapsed"
	     @Override
	     public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
	         super.onInitializeAccessibilityNodeInfo(info);
	         info.addAction(new AccessibilityNodeInfo.AccessibilityAction(R.id.floating_resize_larger,
	                 FloatingHandler._largerLabel));
	         info.addAction(new AccessibilityNodeInfo.AccessibilityAction(R.id.floating_resize_smaller,
	                 FloatingHandler._smallerLabel));
	         info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_CLICK);
	     }

	     @Override
	     public boolean performAccessibilityAction(int action, Bundle arguments) {
	         if (action == R.id.floating_resize_larger || action == R.id.floating_resize_smaller) {
	             int oldWidth = Math.min(FloatingHandler._width, screenWidthDp());
	             int oldHeight = Math.min(FloatingHandler._height, screenHeightDp());
	             float factor = action == R.id.floating_resize_larger ? 1.1f : 1 / 1.1f;
	             applyResize(Math.round(oldWidth * factor), Math.round(oldHeight * factor));
	             saveSize(oldWidth, oldHeight);
	             // without the "×" of the label, that TalkBack reads as "times"
	             announceForAccessibility(horizontalLayout ? FloatingHandler._width + " dp"
	                     : FloatingHandler._width + " dp, " + FloatingHandler._height + " dp");
	             return true;
	         }
	         // A double tap of TalkBack on the handle shows it with the drag margins, as a touch on the window does.
	         // Without the click action the system taps the middle of the handle instead, and at rest (no margins)
	         // that tap goes to the page under it: the Close button of a page scrolled to its end closed the window
	         if (action == AccessibilityNodeInfo.ACTION_CLICK) {
	             enableDraggingTemporarily();
	             invalidate();
	             return true;
	         }
	         return super.performAccessibilityAction(action, arguments);
	     }
	 }

	 // QZ saves the new size, so the settings show it and the next window opens with it
	 private void saveSize(int oldWidthDp, int oldHeightDp) {
	     if (FloatingHandler._width == oldWidthDp && FloatingHandler._height == oldHeightDp) {
	         return;
	     }
	     QLog.d("QZ", "Floating window resized to " + FloatingHandler._width + "x" + FloatingHandler._height + " dp");
	     nativeOnFloatingResized(FloatingHandler._width, FloatingHandler._height);
	 }

	 // Method to set WebView margin dynamically
	 private void setWebViewMargin(int marginDp) {
	     currentMarginDp = marginDp;
	     if (webView != null) {
	         ConstraintLayout.LayoutParams params = (ConstraintLayout.LayoutParams) webView.getLayoutParams();
	         int marginPx = (int) (marginDp * getResources().getDisplayMetrics().density);
	         params.setMargins(marginPx, marginPx, marginPx, marginPx);
	         webView.setLayoutParams(params);
	         QLog.d("QZ", "WebView margin set to: " + marginDp + "dp (" + marginPx + "px)");
	     }
	     // The horizontal window grows with the drag margins instead of shrinking the bar inside it.
	     // The first call comes before the window is added (its height is set when it is created); the drag
	     // timeout can come after the window is removed.
	     if (horizontalLayout && floatView != null && floatView.isAttachedToWindow()) {
	         // Keep the bar in place: move the window up by the extra top margin, and back when it shrinks
	         float density = getResources().getDisplayMetrics().density;
	         int restY = floatWindowLayoutParam.y + marginShiftPx;
	         int shift = (int) (marginDp * density) - (int) (reducedMargin * density);
	         if (shift < 0) shift = 0;
	         if (shift > restY) shift = Math.max(restY, 0);
	         marginShiftPx = shift;
	         floatWindowLayoutParam.y = restY - shift;
	         floatWindowLayoutParam.height = currentHeight();
	         windowManager.updateViewLayout(floatView, floatWindowLayoutParam);
	     }
	     // the handle shows with the drag margins only
	     if (resizeHandle != null) {
	         resizeHandle.invalidate();
	     }
	     if (minimizeButton != null) {
	         placeMinimizeButton();
	         minimizeButton.invalidate();
	     }
	 }
	 
	 // JavaScript interface class
	 public class WebAppInterface {
	     @JavascriptInterface
	     public void expandFloatingWindow(int additionalHeight) {
	         handler.post(new Runnable() {
	             @Override
	             public void run() {
	                 expandWindow(additionalHeight);
	             }
	         });
	     }
	     
	     @JavascriptInterface
	     public void resizeExpandedFloatingWindow(int additionalHeight) {
	         handler.post(new Runnable() {
	             @Override
	             public void run() {
	                 resizeExpandedWindow(additionalHeight);
	             }
	         });
	     }

	     // The Peloton question of the page: its height in dp (CSS px), 0 when it is closed
	     @JavascriptInterface
	     public void setQuestionHeight(int heightDp) {
	         handler.post(new Runnable() {
	             @Override
	             public void run() {
	                 fitToQuestion(heightDp);
	             }
	         });
	     }

	     @JavascriptInterface
	     public void restoreFloatingWindow() {
	         handler.post(new Runnable() {
	             @Override
	             public void run() {
	                 restoreWindow();
	             }
	         });
	     }
	     
	     @JavascriptInterface
	     public void enableDraggingMargins() {
	         handler.post(new Runnable() {
	             @Override
	             public void run() {
	                 enableDraggingTemporarily();
	             }
	         });
	     }
	 }
}
