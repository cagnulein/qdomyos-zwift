package org.cagnulen.qdomyoszwift;

import android.animation.ValueAnimator;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.Button;
import java.util.Collections;

// The floating window (FloatingWindowGFG) while it is minimized: a round bubble with the QZ icon in an overlay
// window of its own. A tap opens the floating window again, a drag moves the bubble to the nearest side edge, or
// closes the floating window when it ends on the "x" shown at the bottom. There are no workout controls on it.
// The window has no FLAG_LAYOUT_IN_SCREEN, so Android keeps it off the status and navigation bars.
class FloatingBubble extends View {
    // the circle, with a margin around it for the ring and the badge of a waiting question
    private static final int CIRCLE_DP = 56;
    private static final int MARGIN_DP = 4;
    // from the window to the side edge: 8dp from the circle
    private static final int EDGE_DP = 4;
    private static final int TARGET_BOTTOM_DP = 24;
    // the finger closes the window this near to the middle of the "x"
    private static final int TARGET_REACH_DP = 48;
    private static final int BACKGROUND_COLOR = 0xFF202124;
    private static final int QUESTION_COLOR = 0xFFFFB300;

    private static final String PREF_RIGHT = "floatBubbleRight";
    private static final String PREF_Y = "floatBubbleY";

    private final FloatingWindowGFG owner;
    private final WindowManager windowManager;
    private final SharedPreferences preferences;
    private final WindowManager.LayoutParams params;
    private final CloseTarget target;
    private final WindowManager.LayoutParams targetParams;
    private final Drawable iconBackground;
    private final Drawable iconForeground;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path circle = new Path();
    private final int touchSlop;

    private boolean shown = false;
    private boolean question = false;
    // the position of a bubble that was never moved
    private int defaultY = 0;

    // a gesture: the finger is on the bubble, and it moved past the touch slop
    private boolean held = false;
    private boolean dragging = false;
    private float downRawX;
    private float downRawY;
    private int startX;
    private int startY;
    // where the bubble can be, on the screen (without the system bars)
    private final Rect area = new Rect();
    private ValueAnimator animator;

    FloatingBubble(FloatingWindowGFG owner, WindowManager windowManager, SharedPreferences preferences, int layoutType) {
        super(owner);
        this.owner = owner;
        this.windowManager = windowManager;
        this.preferences = preferences;
        touchSlop = ViewConfiguration.get(owner).getScaledTouchSlop();
        iconBackground = owner.getResources().getDrawable(R.drawable.ic_launcher_background, null);
        iconForeground = owner.getResources().getDrawable(R.drawable.ic_launcher_foreground, null);
        params = new WindowManager.LayoutParams(0, 0, layoutType, WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
                PixelFormat.TRANSLUCENT);
        target = new CloseTarget(owner);
        targetParams = new WindowManager.LayoutParams(0, 0, layoutType,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE,
                PixelFormat.TRANSLUCENT);
        targetParams.gravity = Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL;
        setClickable(true);
        setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                owner.expandFromBubble();
            }
        });
        updateDescription();
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    // windowY: the place of the floating window, for a bubble that has no place of its own yet
    void show(int windowY, boolean questionWaiting) {
        if (shown) {
            return;
        }
        shown = true;
        defaultY = windowY;
        question = questionWaiting;
        updateDescription();
        rest();
        windowManager.addView(this, params);
    }

    void hide() {
        if (!shown) {
            return;
        }
        shown = false;
        endGesture();
        windowManager.removeView(this);
    }

    // The screen was rotated, folded or changed its density: a drag ends, the bubble goes back to its place on the
    // new screen. Android keeps it inside when the saved y is below the bottom.
    void screenChanged() {
        if (!shown) {
            return;
        }
        endGesture();
        rest();
        windowManager.updateViewLayout(this, params);
    }

    // The Peloton question of the page waits for an answer, or not any more
    void setQuestion(boolean waiting) {
        if (waiting == question) {
            return;
        }
        question = waiting;
        updateDescription();
        invalidate();
        if (shown && waiting) {
            announceForAccessibility(FloatingHandler._bubbleQuestionLabel);
        }
    }

    private void updateDescription() {
        setContentDescription(question ? FloatingHandler._bubbleLabel + ". " + FloatingHandler._bubbleQuestionLabel
                : FloatingHandler._bubbleLabel);
    }

    // At the saved side edge
    private void rest() {
        params.width = dp(CIRCLE_DP + 2 * MARGIN_DP);
        params.height = params.width;
        params.gravity = Gravity.TOP | (preferences.getBoolean(PREF_RIGHT, true) ? Gravity.RIGHT : Gravity.LEFT);
        params.x = dp(EDGE_DP);
        params.y = preferences.getInt(PREF_Y, defaultY);
    }

    private void endGesture() {
        held = false;
        if (dragging) {
            dragging = false;
            windowManager.removeView(target);
        }
        if (animator != null) {
            // the last frame of a cancelled animation is not drawn: rest() or the next drag places the bubble
            animator.removeAllUpdateListeners();
            animator.cancel();
            animator = null;
        }
    }

    // From here the bubble is placed from the left edge, where it is now on the screen
    private void placeFromLeft() {
        int[] position = new int[2];
        getLocationOnScreen(position);
        getWindowVisibleDisplayFrame(area);
        startX = position[0] - area.left;
        startY = position[1] - area.top;
        params.gravity = Gravity.TOP | Gravity.LEFT;
        params.x = startX;
        params.y = startY;
    }

    private void startDrag() {
        dragging = true;
        placeFromLeft();
        targetParams.width = dp(CIRCLE_DP + 2 * MARGIN_DP);
        targetParams.height = targetParams.width;
        targetParams.y = dp(TARGET_BOTTOM_DP);
        target.setActive(false);
        windowManager.addView(target, targetParams);
    }

    private void dragTo(float rawX, float rawY) {
        int x = startX + Math.round(rawX - downRawX);
        int y = startY + Math.round(rawY - downRawY);
        params.x = Math.max(0, Math.min(x, area.width() - params.width));
        params.y = Math.max(0, Math.min(y, area.height() - params.height));
        windowManager.updateViewLayout(this, params);
        target.setActive(overTarget(rawX, rawY));
    }

    private boolean overTarget(float rawX, float rawY) {
        if (!target.isLaidOut()) {
            return false; // not on the screen yet
        }
        int[] position = new int[2];
        target.getLocationOnScreen(position);
        float dx = rawX - position[0] - target.getWidth() / 2f;
        float dy = rawY - position[1] - target.getHeight() / 2f;
        float reach = dp(TARGET_REACH_DP);
        return dx * dx + dy * dy < reach * reach;
    }

    // To the nearest side edge; the place is saved
    private void settle() {
        endGesture();
        boolean right = params.x + params.width / 2 > area.width() / 2;
        preferences.edit().putBoolean(PREF_RIGHT, right).putInt(PREF_Y, params.y).apply();
        QLog.d("QZ", "Floating bubble moved to y " + params.y + (right ? ", right" : ", left") + " in " + area);
        int edgeX = right ? area.width() - params.width - dp(EDGE_DP) : dp(EDGE_DP);
        animator = ValueAnimator.ofInt(params.x, edgeX);
        animator.setDuration(200);
        animator.addUpdateListener(new ValueAnimator.AnimatorUpdateListener() {
            @Override
            public void onAnimationUpdate(ValueAnimator animation) {
                params.x = (Integer) animation.getAnimatedValue();
                if (animation.getAnimatedFraction() >= 1) {
                    // held by the edge itself, so that it stays there on another screen
                    rest();
                }
                windowManager.updateViewLayout(FloatingBubble.this, params);
            }
        });
        animator.start();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                endGesture();
                held = true;
                downRawX = event.getRawX();
                downRawY = event.getRawY();
                break;
            case MotionEvent.ACTION_MOVE:
                if (!held) {
                    break;
                }
                if (!dragging && (Math.abs(event.getRawX() - downRawX) > touchSlop
                        || Math.abs(event.getRawY() - downRawY) > touchSlop)) {
                    startDrag();
                }
                if (dragging) {
                    dragTo(event.getRawX(), event.getRawY());
                }
                break;
            case MotionEvent.ACTION_POINTER_UP:
                // the finger that holds the bubble was lifted before another one
                if (event.getActionIndex() == 0) {
                    release();
                }
                break;
            case MotionEvent.ACTION_CANCEL:
                release();
                break;
            case MotionEvent.ACTION_UP:
                if (!held) {
                    break;
                }
                if (!dragging) {
                    // on the release, not on the touch: the finger is off the screen when the window opens under it
                    held = false;
                    performClick();
                } else if (overTarget(event.getRawX(), event.getRawY())) {
                    owner.closeFromBubble();
                } else {
                    settle();
                }
                break;
        }
        return true;
    }

    // The gesture ends without a tap or a close
    private void release() {
        if (dragging) {
            settle();
        } else if (held) {
            // a touch may have stopped the bubble on its way to the edge
            endGesture();
            rest();
            windowManager.updateViewLayout(this, params);
        }
    }

    // The bubble is next to the side edge, where the back gesture of Android 10+ starts: a drag that starts on the
    // bubble moves it instead of going back in the app under it
    @Override
    protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
        super.onLayout(changed, left, top, right, bottom);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            setSystemGestureExclusionRects(Collections.singletonList(new Rect(0, 0, right - left, bottom - top)));
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float density = getResources().getDisplayMetrics().density;
        float center = getWidth() / 2f;
        float radius = CIRCLE_DP / 2f * density;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(BACKGROUND_COLOR);
        canvas.drawCircle(center, center, radius, paint);

        // the launcher icon: 72dp of its 108dp are the visible part
        canvas.save();
        circle.reset();
        circle.addCircle(center, center, radius - density, Path.Direction.CW);
        canvas.clipPath(circle);
        int half = Math.round(radius * 108 / 72);
        int middle = Math.round(center);
        iconBackground.setBounds(middle - half, middle - half, middle + half, middle + half);
        iconForeground.setBounds(middle - half, middle - half, middle + half, middle + half);
        iconBackground.draw(canvas);
        iconForeground.draw(canvas);
        canvas.restore();

        if (question) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(4 * density);
            paint.setColor(QUESTION_COLOR);
            canvas.drawCircle(center, center, radius, paint);
            float badgeRadius = 10 * density;
            float badgeX = getWidth() - badgeRadius;
            float badgeY = badgeRadius;
            paint.setStyle(Paint.Style.FILL);
            canvas.drawCircle(badgeX, badgeY, badgeRadius, paint);
            paint.setColor(Color.BLACK);
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setTypeface(Typeface.DEFAULT_BOLD);
            paint.setTextSize(15 * density);
            canvas.drawText("!", badgeX, badgeY - (paint.ascent() + paint.descent()) / 2, paint);
        }
    }

    @Override
    public CharSequence getAccessibilityClassName() {
        return Button.class.getName();
    }

    // TalkBack: a double tap opens the window (the click); moving and closing need a drag, so they are actions too
    @Override
    public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.addAction(new AccessibilityNodeInfo.AccessibilityAction(R.id.floating_bubble_move,
                FloatingHandler._bubbleMoveLabel));
        info.addAction(new AccessibilityNodeInfo.AccessibilityAction(R.id.floating_bubble_close,
                FloatingHandler._bubbleCloseLabel));
    }

    @Override
    public boolean performAccessibilityAction(int action, Bundle arguments) {
        if (action == R.id.floating_bubble_move) {
            endGesture();
            preferences.edit().putBoolean(PREF_RIGHT, !preferences.getBoolean(PREF_RIGHT, true)).apply();
            rest();
            windowManager.updateViewLayout(this, params);
            return true;
        }
        if (action == R.id.floating_bubble_close) {
            owner.closeFromBubble();
            return true;
        }
        return super.performAccessibilityAction(action, arguments);
    }

    // The "x" at the bottom of the screen while the bubble is dragged; it only shows where to drop it
    private static class CloseTarget extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private boolean active = false;

        CloseTarget(Context context) {
            super(context);
            setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        }

        void setActive(boolean value) {
            if (active != value) {
                active = value;
                invalidate();
            }
        }

        @Override
        protected void onDraw(Canvas canvas) {
            float density = getResources().getDisplayMetrics().density;
            float center = getWidth() / 2f;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(active ? 0xFFD93025 : 0xCC202124);
            canvas.drawCircle(center, center, (active ? CIRCLE_DP + 2 * MARGIN_DP : CIRCLE_DP) / 2f * density, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeWidth(3 * density);
            paint.setColor(Color.WHITE);
            float arm = 9 * density;
            canvas.drawLine(center - arm, center - arm, center + arm, center + arm, paint);
            canvas.drawLine(center - arm, center + arm, center + arm, center - arm, paint);
        }
    }
}
