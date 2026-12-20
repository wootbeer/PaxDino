package io.github.wootbeer.paxdino;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.View;

/**
 * Shown from Start Game until the game's first picture: what it's waiting for, with a progress
 * bar (src/android/loading_screen.cpp). On the first start the graphics take a while to prepare;
 * later starts are quicker. Drawn low on the screen with no background, so a message from the
 * game itself stays readable, and it never takes touches.
 */
public class LoadingView extends View {
    private static final int PHASE_NOT_STARTED = 0;
    private static final int PHASE_GRAPHICS = 1;
    private static final int PHASE_STARTING = 2;
    private static final int PHASE_DONE = 3;

    /** After this long without a picture, say how to share the log. */
    private static final float SLOW_SECONDS = 60.0f;

    private static native float[] nativeLoadingState();

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Paint title = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint barBack = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint barFill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();
    private final float density;

    private int phase = PHASE_NOT_STARTED;
    private int ready, total;
    private float seconds;

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            update();
            if (phase != PHASE_DONE) {
                handler.postDelayed(this, phase == PHASE_NOT_STARTED ? 250 : 50);
            }
        }
    };

    public LoadingView(Context context) {
        super(context);
        density = getResources().getDisplayMetrics().density;
        title.setColor(Color.WHITE);
        title.setTextAlign(Paint.Align.CENTER);
        title.setFakeBoldText(true);
        title.setTextSize(20.0f * density);
        text.setColor(Color.rgb(200, 200, 200));
        text.setTextAlign(Paint.Align.CENTER);
        text.setTextSize(14.0f * density);
        barBack.setColor(Color.rgb(60, 60, 60));
        barFill.setColor(Color.rgb(120, 200, 90));
        setVisibility(GONE);
    }

    /** Starts asking the game how far it is (once its library is loaded). */
    public void start() {
        handler.removeCallbacks(poll);
        handler.post(poll);
    }

    private void update() {
        float[] state = nativeLoadingState();
        if (state == null || state.length < 4) {
            return;
        }
        phase = (int) state[0];
        ready = (int) state[1];
        total = (int) state[2];
        seconds = state[3];
        boolean shown = phase == PHASE_GRAPHICS || phase == PHASE_STARTING;
        setVisibility(shown ? VISIBLE : GONE);
        if (shown) {
            invalidate();
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (phase != PHASE_GRAPHICS && phase != PHASE_STARTING) {
            return;
        }
        float w = getWidth(), h = getHeight();
        float cx = w / 2.0f;
        float barWidth = Math.min(w * 0.6f, 420.0f * density);
        float barHeight = 8.0f * density;
        float barTop = h * 0.72f;

        String status = phase == PHASE_GRAPHICS
                ? "Preparing graphics (" + ready + " of " + total + ")"
                : "Starting the game";
        canvas.drawText(status, cx, barTop - 14.0f * density, title);

        rect.set(cx - barWidth / 2, barTop, cx + barWidth / 2, barTop + barHeight);
        canvas.drawRoundRect(rect, barHeight / 2, barHeight / 2, barBack);
        if (phase == PHASE_GRAPHICS && total > 0) {
            // The graphics are most of the wait: they fill the bar to 90%.
            float part = 0.9f * ready / total;
            rect.set(cx - barWidth / 2, barTop, cx - barWidth / 2 + barWidth * part, barTop + barHeight);
            if (part > 0) {
                canvas.drawRoundRect(rect, barHeight / 2, barHeight / 2, barFill);
            }
        }
        else {
            // No count to show: the last part sweeps back and forth.
            float t = (SystemClock.uptimeMillis() % 1600) / 1600.0f;
            float sweep = t < 0.5f ? t * 2 : 2 - t * 2;
            float piece = barWidth * 0.25f;
            float left = cx - barWidth / 2 + (barWidth - piece) * sweep;
            rect.set(left, barTop, left + piece, barTop + barHeight);
            canvas.drawRoundRect(rect, barHeight / 2, barHeight / 2, barFill);
        }

        String hint = phase == PHASE_GRAPHICS
                ? "The first start takes longer. Later starts are quicker."
                : "";
        if (seconds > SLOW_SECONDS) {
            hint = "Taking a while? Long-press the app icon, then Share log.";
        }
        if (!hint.isEmpty()) {
            canvas.drawText(hint, cx, barTop + barHeight + 26.0f * density, text);
        }
    }
}
