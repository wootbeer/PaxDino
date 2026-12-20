package io.github.wootbeer.paxdino;

import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Intent;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;

/**
 * Hosts the native game (libmain.so, built from the repo-root CMakeLists.txt) through SDL.
 */
public class PaxDinoActivity extends SDLActivity {
    private static final String TAG = "PaxDino";

    private static final int PICK_FILES = 1;
    /** Where files chosen for the game (Load ROM, Install Mods) are copied. */
    private static final String PICKED_FOLDER = "picked";

    /** The game runs once per process; its logs are rotated once, at its start. */
    private static boolean runStarted;

    private final Handler handler = new Handler(Looper.getMainLooper());
    /** Whether the on-screen keyboard was up at the last insets. */
    private boolean keyboardWasShown;
    /** The game's layout size, last logged. */
    private int loggedWidth, loggedHeight;
    private final Runnable rehideBars = this::hideSystemBars;

    private TouchControlsView touchControls;
    private ChatButtonView chatButton;
    // Keys and gamepad buttons down now, as (device << 32 | key code): let go of on focus loss.
    private final HashSet<Long> keysHeld = new HashSet<>();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        boolean lastRunCrashed = false;
        if (!runStarted) {
            runStarted = true;
            lastRunCrashed = LogFiles.startRun(this);
            LogFiles.catchJavaCrashes(getApplicationContext());
        }
        installAssets();
        super.onCreate(savedInstanceState);

        if (!mBrokenLibraries) {
            // The on-screen controls, over the game's surface.
            touchControls = new TouchControlsView(this);
            mLayout.addView(touchControls, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            touchControls.start();

            // Netplay's Chat button, over the touch controls.
            chatButton = new ChatButtonView(this);
            mLayout.addView(chatButton, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            chatButton.start();

            // What the game is waiting for between Start Game and its first picture.
            LoadingView loading = new LoadingView(this);
            mLayout.addView(loading, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            loading.start();
        }

        if (!mBrokenLibraries) {
            keepGameFullScreen();
            noFocusHighlight();
        }

        if (lastRunCrashed && !mBrokenLibraries) {
            offerLogAfterCrash();
        }
    }

    /**
     * Asks whether to share the log of the run that crashed, before the game starts again: SDL
     * starts the game once the activity's window has focus, which the dialog holds until it's
     * closed. So a game that crashes at once still lets the player share its log.
     */
    private void offerLogAfterCrash() {
        mHasFocus = false;
        new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle("The game closed unexpectedly")
                .setMessage("Share its log to help fix the problem? It has your device's model, its "
                        + "graphics driver and the game's messages (in netplay, the network addresses "
                        + "used to connect too).\n\n"
                        + "You can share it later too: long-press the app icon, then Share log.")
                .setPositiveButton("Share", (dialog, which) -> {
                    Intent share = LogFiles.shareIntent(this);
                    if (share != null) {
                        try {
                            startActivity(share);
                        } catch (ActivityNotFoundException e) {
                            Log.e(TAG, "Nothing to share the log with", e);
                        }
                    }
                })
                .setNegativeButton("Not now", null)
                .show();
    }

    @Override
    protected void onResume() {
        super.onResume();
        LogFiles.markRunning(this);
    }

    @Override
    protected void onPause() {
        LogFiles.markNotRunning(this);
        super.onPause();
    }

    /**
     * The on-screen keyboard brings the navigation bar with it. Left alone, the window lays the
     * game out above the bar while it shows, and keeps a black band where the bar was after the
     * keyboard closes. So the bars and the keyboard never take space from the game (the chat box
     * moves up above the keyboard while typing), and the bars are hidden again once the keyboard
     * closes, however it was closed.
     */
    private void keepGameFullScreen() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
        }
        getWindow().setNavigationBarColor(Color.TRANSPARENT);
        getWindow().setStatusBarColor(Color.TRANSPARENT);
        View decor = getWindow().getDecorView();
        decor.setOnApplyWindowInsetsListener((v, insets) -> {
            boolean keyboard;
            WindowInsets kept;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                keyboard = insets.isVisible(WindowInsets.Type.ime());
                kept = new WindowInsets.Builder(insets)
                        .setInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.ime(), Insets.NONE)
                        .build();
            } else {
                keyboard = mScreenKeyboardShown;
                kept = insets.replaceSystemWindowInsets(0, 0, 0, 0);
            }
            if (keyboardWasShown && !keyboard) {
                // Put away (Back, a swipe) with the chat still open: the chat closes too, rather
                // than wait raised for a keyboard that's gone.
                try {
                    nativeKeyboardClosed();
                } catch (UnsatisfiedLinkError e) {
                    Log.w(TAG, "nativeKeyboardClosed", e);
                }
                handler.removeCallbacks(rehideBars);
                handler.postDelayed(rehideBars, 150);
                handler.postDelayed(rehideBars, 600);
                handler.postDelayed(rehideBars, 1200);
            }
            keyboardWasShown = keyboard;
            return v.onApplyWindowInsets(kept);
        });
        // The game's size in the log, each time it changes: a band shows as a smaller height.
        mLayout.addOnLayoutChangeListener((v, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom) -> {
            int w = right - left, h = bottom - top;
            if (w != loggedWidth || h != loggedHeight) {
                loggedWidth = w;
                loggedHeight = h;
                View root = getWindow().getDecorView();
                logLine("[TRW] screen: game " + w + "x" + h + ", window " + root.getWidth() + "x" + root.getHeight()
                        + (keyboardWasShown ? ", keyboard up" : ""));
            }
        });
    }

    /**
     * Android 8+ draws a thin coloured box around whichever view has focus when the last input was
     * a key or a controller: here SDL's game surface, or its hidden text field after the keyboard
     * closes. Nothing in PaxDino is picked by focus (the game reads the controller itself), so the
     * box is turned off on every view, including views that get focus later (SDL makes its text
     * field when the keyboard first opens).
     */
    private void noFocusHighlight() {
        View decor = getWindow().getDecorView();
        decor.setDefaultFocusHighlightEnabled(false);
        mLayout.setDefaultFocusHighlightEnabled(false);
        if (mSurface != null) {
            mSurface.setDefaultFocusHighlightEnabled(false);
        }
        for (int i = 0; i < mLayout.getChildCount(); i++) {
            mLayout.getChildAt(i).setDefaultFocusHighlightEnabled(false);
        }
        decor.getViewTreeObserver().addOnGlobalFocusChangeListener((oldFocus, newFocus) -> {
            if (newFocus != null) {
                newFocus.setDefaultFocusHighlightEnabled(false);
            }
        });
    }

    static void logLine(String line) {
        try {
            nativeLogLine(line);
        } catch (UnsatisfiedLinkError e) {
            Log.i(TAG, line);
        }
    }

    // SDL hides the system bars once, when the game's window goes fullscreen (mFullscreenModeActive).
    // Hide them again whenever the window gets focus back.
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemBars();
        } else {
            releaseHeldInput();
        }
    }

    // SDL hides the bars again 2 s after they show; do it straight away.
    @Override
    public void onSystemUiVisibilityChange(int visibility) {
        super.onSystemUiVisibilityChange(visibility);
        if ((visibility & View.SYSTEM_UI_FLAG_HIDE_NAVIGATION) == 0
                || (visibility & View.SYSTEM_UI_FLAG_FULLSCREEN) == 0) {
            hideSystemBars();
        }
    }

    private void hideSystemBars() {
        if (!mFullscreenModeActive) {
            return;
        }
        int flags = View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE;
        getWindow().getDecorView().setSystemUiVisibility(flags);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        }
        if (mLayout != null) {
            mLayout.requestLayout();
        }
    }

    /** The game's own menu opens (and closes) on Escape; Back sends it. */
    private void openGameMenu() {
        onNativeKeyDown(KeyEvent.KEYCODE_ESCAPE);
        onNativeKeyUp(KeyEvent.KEYCODE_ESCAPE);
    }

    // Back opens and closes the game's menu instead of closing the app (SDL's default), which on a
    // handheld is one press away in the middle of a level. The launcher's Exit closes the app.
    // Not a gamepad's own Back (some controllers send B as one): SDL hands that to the game.
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && !isGamepadEvent(event.getSource())) {
            if (event.getAction() == KeyEvent.ACTION_UP) {
                openGameMenu();
            }
            return true;
        }
        long key = ((long) event.getDeviceId() << 32) | (event.getKeyCode() & 0xFFFFFFFFL);
        if (event.getAction() == KeyEvent.ACTION_DOWN) {
            keysHeld.add(key);
        } else if (event.getAction() == KeyEvent.ACTION_UP) {
            keysHeld.remove(key);
        }
        return super.dispatchKeyEvent(event);
    }

    /**
     * The window lost focus (the notification shade, a system dialog, another app): the releases
     * of whatever is held now go to that window instead, so without this a button or key held at
     * that moment stays down in the game (running, firing) until it's pressed again. Lets go of
     * the touch controls, the Chat button, and every key and gamepad button down, as SDL would
     * have had them released.
     */
    private void releaseHeldInput() {
        if (mBrokenLibraries) {
            return;
        }
        if (touchControls != null) {
            touchControls.releaseForFocusLoss();
        }
        if (chatButton != null) {
            chatButton.releaseForFocusLoss();
        }
        SDLControllerManager.releaseAllAxes(); // sticks, triggers, D-pad hats
        if (keysHeld.isEmpty()) {
            return;
        }
        for (long key : keysHeld) {
            int device = (int) (key >> 32);
            int keyCode = (int) key;
            if (SDLControllerManager.isDeviceSDLJoystick(device) && SDLControllerManager.onNativePadUp(device, keyCode) == 0) {
                continue;
            }
            onNativeKeyUp(keyCode);
        }
        logLine("[TRW] focus lost: let go of " + keysHeld.size() + " held key(s) and button(s)");
        keysHeld.clear();
    }

    /**
     * Called by the game (src/android/nfd_android.cpp, its file dialogs) to have the user choose a file,
     * or several: shows the system document picker, copies the choices into the app's storage under
     * their own names (Install Mods goes by them) and hands the copies' paths back through
     * nativeFilesPicked, or null if nothing was chosen.
     */
    public void pickFilesForNative(boolean multiple) {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*"); // ROM dumps and mods have no registered MIME type
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multiple);
            try {
                startActivityForResult(intent, PICK_FILES);
            } catch (ActivityNotFoundException e) {
                Log.e(TAG, "No document picker", e);
                Toast.makeText(this, "No file picker on this device", Toast.LENGTH_LONG).show();
                nativeFilesPicked(null);
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != PICK_FILES) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        List<Uri> uris = new ArrayList<>();
        if (resultCode == RESULT_OK && data != null) {
            ClipData clips = data.getClipData();
            if (clips != null) {
                for (int i = 0; i < clips.getItemCount(); i++) {
                    uris.add(clips.getItemAt(i).getUri());
                }
            } else if (data.getData() != null) {
                uris.add(data.getData());
            }
        }
        if (uris.isEmpty()) {
            nativeFilesPicked(null);
            return;
        }
        new Thread(() -> {
            // A fresh folder each time; the game has finished with the last pick's copies by now.
            File folder = new File(getFilesDir(), PICKED_FOLDER);
            deleteRecursively(folder);
            folder.mkdirs();
            List<String> paths = new ArrayList<>();
            for (int i = 0; i < uris.size(); i++) {
                File target = new File(folder, displayName(uris.get(i), "file" + i));
                if (copyToFile( uris.get(i), target)) {
                    paths.add(target.getAbsolutePath());
                }
            }
            if (paths.isEmpty()) {
                // Not a cancel: say so (a cloud file that couldn't be downloaded, storage full).
                runOnUiThread(() -> Toast.makeText(this, "Couldn't read the chosen file", Toast.LENGTH_LONG).show());
            }
            nativeFilesPicked(paths.isEmpty() ? null : paths.toArray(new String[0]));
        }).start();
    }

    /** The document's file name, made safe as one; `fallback` if it has none. */
    private String displayName(Uri uri, String fallback) {
        String name = null;
        try (Cursor cursor = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME },
                null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                name = cursor.getString(0);
            }
        } catch (Exception e) {
            Log.w(TAG, "No name for " + uri, e);
        }
        if (name == null || name.isEmpty()) {
            return fallback;
        }
        return name.replace('/', '_');
    }

    private static native void nativeFilesPicked(String[] paths);
    // src/main/chat.cpp: the on-screen keyboard went away.
    private static native void nativeKeyboardClosed();
    private static native void nativeLogLine(String line);

    /**
     * For src/main/http_get.cpp (netplay's join codes and public games; Android has no curl):
     * a GET of an http or https URL, on the caller's thread (the game's, never the UI's). The body
     * (at most 64 KB), a line break and the status code, or null if it couldn't be fetched.
     */
    public static String httpGet(String url, int timeoutSeconds) {
        java.net.HttpURLConnection connection = null;
        try {
            java.net.URL target = new java.net.URL(url);
            String protocol = target.getProtocol();
            if (!protocol.equals("https") && !protocol.equals("http")) {
                return null;
            }
            connection = (java.net.HttpURLConnection) target.openConnection();
            int timeout = Math.max(1, timeoutSeconds) * 1000;
            connection.setConnectTimeout(timeout);
            connection.setReadTimeout(timeout);
            connection.setInstanceFollowRedirects(false);
            connection.setUseCaches(false);
            int status = connection.getResponseCode();
            InputStream in = status >= 400 ? connection.getErrorStream() : connection.getInputStream();
            java.io.ByteArrayOutputStream body = new java.io.ByteArrayOutputStream();
            if (in != null) {
                try (InputStream stream = in) {
                    byte[] buf = new byte[4096];
                    int n;
                    while ((n = stream.read(buf)) > 0 && body.size() < 65536) {
                        body.write(buf, 0, n);
                    }
                }
            }
            return new String(body.toByteArray(), StandardCharsets.UTF_8) + "\n" + status;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "HTTP GET failed: " + e.getClass().getSimpleName());
            return null;
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }

    /** For src/android/android_gpu.cpp: where the APK's native libraries are, libadrenotools' hooks among them. */
    public static String nativeLibraryDir() {
        return getContext().getApplicationInfo().nativeLibraryDir;
    }

    /**
     * For src/android/android_gpu.cpp: installs the GPU driver file at path (a copy the picker made).
     * "ok:NAME" with its folder's name, or "error:WHY".
     */
    public static String installGpuDriver(String path) {
        try {
            return "ok:" + GpuDriverInstaller.install(getContext(), new File(path));
        } catch (IOException | RuntimeException e) {
            Log.e(TAG, "Couldn't install the GPU driver", e);
            String why = e.getMessage();
            return "error:" + (why == null || why.isEmpty() ? "it couldn't be read" : why);
        }
    }

    private static boolean isGamepadEvent(int source) {
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    /** Copies a picked document to a file; on failure deletes what was written. */
    private boolean copyToFile(Uri uri, File target) {
        try (InputStream in = getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(target)) {
            if (in == null) {
                return false;
            }
            byte[] buf = new byte[1024 * 1024];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
            return true;
        } catch (IOException e) {
            Log.e(TAG, "Couldn't copy the chosen file", e);
            target.delete();
            return false;
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    // src/main/main.cpp keeps its own main() (SDL_MAIN_HANDLED) rather than SDL_main.
    @Override
    protected String getMainFunction() {
        return "main";
    }

    /**
     * The game reads its fonts, icons and stylesheet from assets/ in its working directory,
     * which on Android is the app's private storage (see src/android/android_startup.cpp).
     * Copies the repo's assets/ folder, packaged as the APK's assets, there whenever the app
     * was installed or updated since the last copy.
     */
    private void installAssets() {
        File target = new File(getFilesDir(), "assets");
        File stamp = new File(getFilesDir(), "assets.stamp");
        String installed;
        try {
            installed = Long.toString(getPackageManager()
                    .getPackageInfo(getPackageName(), 0).lastUpdateTime);
        } catch (Exception e) {
            installed = "unknown";
        }
        if (installed.equals(readText(stamp)) && target.isDirectory()) {
            return;
        }

        try {
            deleteRecursively(target);
            copyAssetTree(getAssets(), "", target);
            writeText(stamp, installed);
        } catch (IOException e) {
            Log.e(TAG, "Couldn't copy the game's assets", e);
        }
    }

    private static void copyAssetTree(AssetManager assets, String path, File target) throws IOException {
        String[] children = assets.list(path);
        if (children == null || children.length == 0) {
            // A file (or an empty folder, which the packager drops anyway).
            try (InputStream in = assets.open(path); OutputStream out = new FileOutputStream(target)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                }
            }
            return;
        }
        if (!target.isDirectory() && !target.mkdirs()) {
            throw new IOException("Couldn't create " + target);
        }
        for (String child : children) {
            // Folders the system adds to every APK's assets.
            if (path.isEmpty() && (child.equals("images") || child.equals("webkit"))) {
                continue;
            }
            copyAssetTree(assets, path.isEmpty() ? child : path + "/" + child, new File(target, child));
        }
    }

    private static void deleteRecursively(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteRecursively(child);
            }
        }
        file.delete();
    }

    private static String readText(File file) {
        try {
            return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return null;
        }
    }

    private static void writeText(File file, String text) throws IOException {
        try (OutputStream out = new FileOutputStream(file)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }
}
