package io.github.wootbeer.paxdino;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.view.HapticFeedbackConstants;
import android.view.DisplayCutout;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;

/**
 * Netplay's Chat button: a small CHAT in the top right corner while the chat can open
 * (src/main/chat.cpp), above the game's frag count, or below the touch controls' R while the
 * menus show it. Shown with a controller connected too; the Touch tab's Chat Button turns it off.
 * Tapping it opens the chat line with the on-screen keyboard; Enter sends, Back clears and then
 * closes it. Touches anywhere else go on to the views below.
 */
public class ChatButtonView extends View {
    private static native int nativeChatState();
    private static native void nativeOpenChat();

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF pill = new RectF();
    private final RectF hit = new RectF();
    private final float density;
    private boolean shown;
    private boolean pressed;
    private boolean belowShoulder;

    /** The window lost focus: a press held now never gets its release here. */
    void releaseForFocusLoss() {
        if (pressed) {
            pressed = false;
            invalidate();
        }
    }

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            boolean show = nativeChatState() == 1;
            if (show != shown) {
                shown = show;
                pressed = false;
                setVisibility(show ? VISIBLE : GONE);
                if (show) {
                    layoutPill();
                }
            }
            boolean below = TouchControlsView.menuShouldersShown;
            if (below != belowShoulder) {
                belowShoulder = below;
                pressed = false;
                invalidate();
            }
            handler.postDelayed(this, 250);
        }
    };

    public ChatButtonView(Context context) {
        super(context);
        density = getResources().getDisplayMetrics().density;
        fill.setColor(Color.BLACK);
        ring.setStyle(Paint.Style.STROKE);
        ring.setColor(Color.WHITE);
        ring.setStrokeWidth(Math.max(1.5f, 2.0f * density));
        text.setColor(Color.WHITE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        setVisibility(GONE);
    }

    /** Starts asking the game whether the chat can open (once its library is loaded). */
    public void start() {
        handler.removeCallbacks(poll);
        handler.post(poll);
    }

    private void layoutPill() {
        int w = getWidth(), h = getHeight();
        float right = w, top = 0.0f;
        WindowInsets insets = getRootWindowInsets();
        DisplayCutout cutout = insets != null ? insets.getDisplayCutout() : null;
        if (cutout != null) {
            right -= cutout.getSafeInsetRight();
            top += cutout.getSafeInsetTop();
        }
        if (belowShoulder) {
            // The menus' R is in the corner (TouchControlsView: radius 0.7 r, 18 dp in).
            float r = TouchControlsView.buttonRadius;
            if (r <= 0.0f) {
                r = Math.min(34.0f * density, h / 12.0f);
            }
            float m = 18.0f * density;
            float height = 0.8f * r;
            float pillTop = m + 1.4f * r + 0.4f * r;
            pill.set(w - m - 2.0f * r, pillTop, w - m, pillTop + height);
        } else {
            // A match: the game's frag count starts about a tenth of the way down, so the pill
            // stays in the strip above it.
            float height = Math.min(0.06f * h, 30.0f * density);
            float margin = Math.max(0.015f * h, 3.0f * density);
            pill.set(right - margin - 2.4f * height, top + margin, right - margin, top + margin + height);
        }
        text.setTextSize(0.45f * pill.height());
    }

    @Override
    protected void onDraw(Canvas canvas) {
        layoutPill();
        float radius = pill.height() / 2.0f;
        fill.setAlpha(pressed ? 160 : 90);
        ring.setAlpha(200);
        text.setAlpha(230);
        canvas.drawRoundRect(pill, radius, radius, fill);
        canvas.drawRoundRect(pill, radius, radius, ring);
        canvas.drawText("CHAT", pill.centerX(), pill.centerY() - (text.descent() + text.ascent()) / 2.0f, text);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (!shown) {
            return false;
        }
        layoutPill();
        hit.set(pill);
        hit.inset(-8.0f * density, -8.0f * density);
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (!hit.contains(event.getX(), event.getY())) {
                    return false; // not ours: the touch controls or the game get it
                }
                pressed = true;
                invalidate();
                return true;
            case MotionEvent.ACTION_UP:
                if (pressed && hit.contains(event.getX(), event.getY())) {
                    performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
                    nativeOpenChat();
                }
                pressed = false;
                invalidate();
                return true;
            case MotionEvent.ACTION_CANCEL:
                pressed = false;
                invalidate();
                return true;
            default:
                return pressed;
        }
    }
}
