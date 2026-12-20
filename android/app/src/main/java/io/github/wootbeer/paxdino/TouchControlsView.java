package io.github.wootbeer.paxdino;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.os.Looper;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.List;

/**
 * The on-screen touch controls, drawn over the game. The game says what to show
 * (src/android/touch_controls.cpp): nothing while it isn't reading the controller (the launcher,
 * the settings menu), menu buttons in its menus, and the FPS layout in a match:
 * <ul>
 * <li>left side: a move stick where the thumb lands (the C buttons);</li>
 * <li>right side: drag to look (also while holding Fire);</li>
 * <li>Fire (Z), Jump (R), Alt (B, the weapon's second function), L, the weapon arrows,
 * Start (pause) and Menu (the settings, F1).</li>
 * </ul>
 * In the menus a touch that hits no button goes through to the game, which takes it as the
 * mouse (pointing at and picking menu items).
 */
public class TouchControlsView extends View {
    // N64 button bits (as the game reads them).
    private static final int BTN_A = 0x8000;
    private static final int BTN_B = 0x4000;
    private static final int BTN_Z = 0x2000;
    private static final int BTN_START = 0x1000;
    private static final int BTN_L = 0x0020;
    private static final int BTN_R = 0x0010;
    private static final int BTN_C_UP = 0x0008;

    private static final int MODE_HIDDEN = 0;
    private static final int MODE_MENUS = 1;
    private static final int MODE_MATCH = 2;

    private static final int SHOW_AUTO = 0;
    private static final int SHOW_ON = 1;

    // Actions that aren't held N64 buttons.
    private static final int ACTION_NONE = 0;
    private static final int ACTION_WEAPON_NEXT = 1;
    private static final int ACTION_WEAPON_PREVIOUS = 2;
    private static final int ACTION_MENU = 3;

    private static native void nativeTouchInput(int buttons, float x, float y);
    private static native void nativeTouchLook(float dx, float dy);
    private static native void nativeTouchWeapon(int step);
    private static native int nativeTouchMode();
    private static native float[] nativeTouchSettings();

    private static final class Button {
        final String label;
        final int bits;
        final int action;
        final int modes;        // 1 << MODE_...
        final boolean looks;    // dragging it also looks (Fire)
        final float sizeScale;
        float x, y, radius;
        int pressCount;

        Button(String label, int bits, int action, int modes, boolean looks, float sizeScale) {
            this.label = label;
            this.bits = bits;
            this.action = action;
            this.modes = modes;
            this.looks = looks;
            this.sizeScale = sizeScale;
        }

        boolean shownIn(int mode) {
            return (modes & (1 << mode)) != 0;
        }

        boolean hit(float px, float py) {
            float dx = px - x, dy = py - y;
            float r = radius * 1.15f;
            return dx * dx + dy * dy <= r * r;
        }
    }

    /** What a finger on the screen is doing. */
    private static final class Pointer {
        static final int BUTTON = 0, STICK = 1, LOOK = 2, NOTHING = 3;
        int kind;
        Button button;
        float lastX, lastY;
    }

    private static final int MENUS = 1 << MODE_MENUS;
    private static final int MATCH = 1 << MODE_MATCH;
    private static final int BOTH = MENUS | MATCH;

    private final List<Button> buttons = new ArrayList<>();
    private final Button fire = new Button("FIRE", BTN_Z, ACTION_NONE, MATCH, true, 1.4f);
    private final Button jump = new Button("JUMP", BTN_R, ACTION_NONE, MATCH, false, 1.0f);
    private final Button alt = new Button("ALT", BTN_B, ACTION_NONE, MATCH, false, 0.85f);
    private final Button matchL = new Button("L", BTN_L, ACTION_NONE, MATCH, false, 0.7f);
    private final Button weaponPrevious = new Button("\u25C0", 0, ACTION_WEAPON_PREVIOUS, MATCH, false, 0.7f);
    private final Button weaponNext = new Button("\u25B6", 0, ACTION_WEAPON_NEXT, MATCH, false, 0.7f);
    private final Button a = new Button("A", BTN_A, ACTION_NONE, MENUS, false, 1.1f);
    private final Button b = new Button("B", BTN_B, ACTION_NONE, MENUS, false, 1.0f);
    private final Button cUp = new Button("C\u25B2", BTN_C_UP, ACTION_NONE, MENUS, false, 0.7f);
    private final Button menuL = new Button("L", BTN_L, ACTION_NONE, MENUS, false, 0.7f);
    private final Button menuR = new Button("R", BTN_R, ACTION_NONE, MENUS, false, 0.7f);
    private final Button menuZ = new Button("Z", BTN_Z, ACTION_NONE, MENUS, false, 0.7f);
    private final Button start = new Button("START", BTN_START, ACTION_NONE, BOTH, false, 0.6f);
    private final Button menu = new Button("MENU", 0, ACTION_MENU, BOTH, false, 0.6f);

    private final SparseArray<Pointer> pointers = new SparseArray<>();
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final float density;

    /** The buttons' base radius as last laid out, for the Chat button beside them (ChatButtonView). */
    static volatile float buttonRadius;
    /** Whether the menus' L and R (the top corners) are on screen now: ChatButtonView goes below R. */
    static volatile boolean menuShouldersShown;

    private int mode = MODE_HIDDEN;
    private int show = SHOW_AUTO;
    private float size = 1.0f;
    private float opacity = 0.5f;
    private boolean gamepadConnected;

    // The stick: its resting place, its centre while held (where the thumb landed in a match),
    // and its radius.
    private float stickHomeX, stickHomeY, stickRadius;
    private float stickCentreX, stickCentreY;
    private float stickX, stickY;   // -1..1, up +y
    private int stickPointer = -1;

    private int sentButtons = -1;
    private float sentX, sentY;

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            update();
            handler.postDelayed(this, 100);
        }
    };

    public TouchControlsView(Context context) {
        super(context);
        density = getResources().getDisplayMetrics().density;
        buttons.add(fire);
        buttons.add(jump);
        buttons.add(alt);
        buttons.add(matchL);
        buttons.add(weaponPrevious);
        buttons.add(weaponNext);
        buttons.add(a);
        buttons.add(b);
        buttons.add(cUp);
        buttons.add(menuL);
        buttons.add(menuR);
        buttons.add(menuZ);
        buttons.add(start);
        buttons.add(menu);
        ring.setStyle(Paint.Style.STROKE);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        setVisibility(GONE);

        InputManager inputManager = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(new InputManager.InputDeviceListener() {
                @Override public void onInputDeviceAdded(int deviceId) { checkGamepads(); }
                @Override public void onInputDeviceRemoved(int deviceId) { checkGamepads(); }
                @Override public void onInputDeviceChanged(int deviceId) { checkGamepads(); }
            }, handler);
        }
        checkGamepads();
    }

    /** Starts asking the game what to show (once its library is loaded). */
    public void start() {
        handler.removeCallbacks(poll);
        handler.post(poll);
    }

    private void checkGamepads() {
        boolean found = false;
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual()) {
                continue;
            }
            int sources = device.getSources();
            if ((sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) {
                found = true;
                break;
            }
        }
        gamepadConnected = found;
    }

    private void update() {
        int newMode = nativeTouchMode();
        float[] settings = nativeTouchSettings();
        boolean changed = false;
        if (settings != null && settings.length >= 3) {
            show = (int) settings[0];
            float newSize = settings[1];
            float newOpacity = Math.max(0.05f, Math.min(1.0f, settings[2]));
            if (newSize != size) {
                size = newSize;
                layoutControls(getWidth(), getHeight());
                changed = true;
            }
            if (newOpacity != opacity) {
                opacity = newOpacity;
                changed = true;
            }
        }
        boolean shown = newMode != MODE_HIDDEN && (show == SHOW_ON || (show == SHOW_AUTO && !gamepadConnected));
        if (!shown) {
            newMode = MODE_HIDDEN;
        }
        if (newMode != mode) {
            mode = newMode;
            releaseAll();
            setVisibility(mode == MODE_HIDDEN ? GONE : VISIBLE);
            menuShouldersShown = mode == MODE_MENUS;
            changed = true;
        }
        // Touches redraw on their own; the overlay over the game is only redrawn when it changes.
        if (changed) {
            invalidate();
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        layoutControls(w, h);
    }

    private void layoutControls(int w, int h) {
        if (w <= 0 || h <= 0) {
            return;
        }
        float r = 34.0f * density * Math.max(0.3f, size);
        // Never so big that the layout runs off a small screen.
        r = Math.min(r, h / 12.0f);
        buttonRadius = r;
        float m = 18.0f * density;
        for (Button button : buttons) {
            button.radius = r * button.sizeScale;
        }
        // A match: Fire by the right thumb, Jump in the corner, Alt above it, the weapon arrows
        // over Fire, L at the top of the column.
        place(jump, w - m - jump.radius, h - m - jump.radius);
        place(fire, w - m - 2.0f * jump.radius - 0.4f * r - fire.radius, h - m - 1.3f * r);
        place(alt, w - m - jump.radius, h - m - 2.0f * jump.radius - 0.5f * r - alt.radius);
        place(weaponPrevious, fire.x - 1.05f * r, fire.y - fire.radius - 0.5f * r - weaponPrevious.radius);
        place(weaponNext, fire.x + 1.05f * r, weaponPrevious.y);
        place(matchL, alt.x, alt.y - alt.radius - 0.4f * r - matchL.radius);
        // The menus: A and B like a pad's face buttons, C-up over B, the shoulders along the top.
        place(a, w - m - a.radius, h - m - 1.6f * r - a.radius);
        place(b, a.x - a.radius - 0.6f * r - b.radius, h - m - b.radius);
        place(cUp, b.x, b.y - b.radius - 0.5f * r - cUp.radius);
        place(menuL, m + menuL.radius, m + menuL.radius);
        place(menuZ, menuL.x + menuL.radius + 0.5f * r + menuZ.radius, menuL.y);
        place(menuR, w - m - menuR.radius, m + menuR.radius);
        // Both: Start and Menu at the top centre.
        place(menu, w / 2.0f - 1.3f * r, m + menu.radius);
        place(start, w / 2.0f + 1.3f * r, m + start.radius);
        // The stick at rest, bottom left.
        stickRadius = 1.9f * r;
        stickHomeX = m + stickRadius + 0.3f * r;
        stickHomeY = h - m - stickRadius - 0.3f * r;
        if (stickPointer < 0) {
            stickCentreX = stickHomeX;
            stickCentreY = stickHomeY;
        }
        text.setTextSize(0.42f * r);
        ring.setStrokeWidth(Math.max(1.5f, 2.0f * density));
    }

    private static void place(Button button, float x, float y) {
        button.x = x;
        button.y = y;
    }

    private Button buttonAt(float x, float y) {
        Button best = null;
        float bestDistance = Float.MAX_VALUE;
        for (Button button : buttons) {
            if (!button.shownIn(mode) || !button.hit(x, y)) {
                continue;
            }
            float dx = x - button.x, dy = y - button.y;
            float distance = dx * dx + dy * dy;
            if (distance < bestDistance) {
                best = button;
                bestDistance = distance;
            }
        }
        return best;
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (mode == MODE_HIDDEN) {
            return false;
        }
        int action = event.getActionMasked();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int index = event.getActionIndex();
                Pointer pointer = press(event.getX(index), event.getY(index), event.getPointerId(index));
                if (pointer.kind == Pointer.NOTHING && action == MotionEvent.ACTION_DOWN) {
                    // Nothing of ours under the first finger: the game gets the touch (the menus).
                    pointers.clear();
                    return false;
                }
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < event.getPointerCount(); i++) {
                    move(event.getPointerId(i), event.getX(i), event.getY(i));
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int index = event.getActionIndex();
                release(event.getPointerId(index));
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                break;
            default:
                break;
        }
        send();
        invalidate();
        return true;
    }

    private Pointer press(float x, float y, int id) {
        Pointer pointer = new Pointer();
        pointer.lastX = x;
        pointer.lastY = y;
        Button button = buttonAt(x, y);
        if (button != null) {
            pointer.kind = Pointer.BUTTON;
            pointer.button = button;
            button.pressCount++;
            performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            runAction(button.action);
        }
        else if (stickPointer < 0 && startsStick(x, y)) {
            pointer.kind = Pointer.STICK;
            stickPointer = id;
            if (mode == MODE_MATCH) {
                // Where the thumb lands, kept whole on the screen.
                stickCentreX = Math.max(stickRadius, Math.min(x, getWidth() - stickRadius));
                stickCentreY = Math.max(stickRadius, Math.min(y, getHeight() - stickRadius));
            }
            else {
                stickCentreX = stickHomeX;
                stickCentreY = stickHomeY;
            }
            moveStick(x, y);
        }
        else if (mode == MODE_MATCH) {
            pointer.kind = Pointer.LOOK;
        }
        else {
            pointer.kind = Pointer.NOTHING;
        }
        pointers.put(id, pointer);
        return pointer;
    }

    private boolean startsStick(float x, float y) {
        if (mode == MODE_MATCH) {
            // The left part of the screen, below Start and Menu.
            return x < getWidth() * 0.4f && y > getHeight() * 0.2f;
        }
        float dx = x - stickHomeX, dy = y - stickHomeY;
        float r = stickRadius * 1.3f;
        return dx * dx + dy * dy <= r * r;
    }

    private void move(int id, float x, float y) {
        Pointer pointer = pointers.get(id);
        if (pointer == null) {
            return;
        }
        if (pointer.kind == Pointer.STICK) {
            moveStick(x, y);
        }
        else if (pointer.kind == Pointer.LOOK || (pointer.kind == Pointer.BUTTON && pointer.button.looks)) {
            float dx = x - pointer.lastX, dy = y - pointer.lastY;
            if (dx != 0.0f || dy != 0.0f) {
                nativeTouchLook(dx / density, dy / density);
            }
        }
        pointer.lastX = x;
        pointer.lastY = y;
    }

    private void moveStick(float x, float y) {
        float dx = (x - stickCentreX) / stickRadius;
        float dy = (stickCentreY - y) / stickRadius;
        float length = (float) Math.sqrt(dx * dx + dy * dy);
        if (length > 1.0f) {
            dx /= length;
            dy /= length;
        }
        // A small dead zone, so a resting thumb doesn't walk.
        if (length < 0.12f) {
            dx = dy = 0.0f;
        }
        stickX = dx;
        stickY = dy;
    }

    private void release(int id) {
        Pointer pointer = pointers.get(id);
        if (pointer == null) {
            return;
        }
        if (pointer.kind == Pointer.BUTTON && pointer.button.pressCount > 0) {
            pointer.button.pressCount--;
        }
        if (pointer.kind == Pointer.STICK) {
            stickPointer = -1;
            stickX = stickY = 0.0f;
            stickCentreX = stickHomeX;
            stickCentreY = stickHomeY;
        }
        pointers.remove(id);
    }

    /** The window lost focus: nothing more of a touch held now comes here. */
    void releaseForFocusLoss() {
        if (pointers.size() != 0) {
            releaseAll();
            invalidate();
        }
    }

    private void releaseAll() {
        pointers.clear();
        for (Button button : buttons) {
            button.pressCount = 0;
        }
        stickPointer = -1;
        stickX = stickY = 0.0f;
        stickCentreX = stickHomeX;
        stickCentreY = stickHomeY;
        send();
    }

    private void runAction(int action) {
        switch (action) {
            case ACTION_WEAPON_NEXT:
                nativeTouchWeapon(1);
                break;
            case ACTION_WEAPON_PREVIOUS:
                nativeTouchWeapon(-1);
                break;
            case ACTION_MENU:
                // The settings menu opens and closes on F1.
                SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_F1);
                SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_F1);
                break;
            default:
                break;
        }
    }

    private void send() {
        int held = 0;
        for (Button button : buttons) {
            if (button.pressCount > 0) {
                held |= button.bits;
            }
        }
        if (held != sentButtons || stickX != sentX || stickY != sentY) {
            sentButtons = held;
            sentX = stickX;
            sentY = stickY;
            nativeTouchInput(held, stickX, stickY);
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (mode == MODE_HIDDEN) {
            return;
        }
        int alpha = Math.round(255 * opacity);
        // The stick: its ring, and the knob where it's pushed.
        ring.setColor(Color.WHITE);
        ring.setAlpha(alpha);
        canvas.drawCircle(stickCentreX, stickCentreY, stickRadius, ring);
        fill.setColor(Color.WHITE);
        fill.setAlpha(Math.round(alpha * (stickPointer >= 0 ? 0.6f : 0.35f)));
        canvas.drawCircle(stickCentreX + stickX * stickRadius, stickCentreY - stickY * stickRadius,
                stickRadius * 0.45f, fill);

        for (Button button : buttons) {
            if (!button.shownIn(mode)) {
                continue;
            }
            boolean pressed = button.pressCount > 0;
            fill.setColor(pressed ? Color.WHITE : Color.BLACK);
            fill.setAlpha(Math.round(alpha * (pressed ? 0.55f : 0.45f)));
            canvas.drawCircle(button.x, button.y, button.radius, fill);
            canvas.drawCircle(button.x, button.y, button.radius, ring);
            text.setColor(pressed ? Color.BLACK : Color.WHITE);
            text.setAlpha(Math.min(255, Math.round(alpha * 1.6f)));
            float textSize = text.getTextSize();
            float scale = Math.min(1.0f, button.sizeScale * 1.1f);
            text.setTextSize(textSize * scale);
            float baseline = button.y - (text.descent() + text.ascent()) / 2.0f;
            canvas.drawText(button.label, button.x, baseline, text);
            text.setTextSize(textSize);
        }
    }
}
