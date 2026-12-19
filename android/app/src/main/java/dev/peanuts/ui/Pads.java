package dev.peanuts.ui;

import android.content.Context;
import android.hardware.input.InputManager;
import android.os.Handler;
import android.os.Looper;
import android.view.InputDevice;

import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

/** Whether a controller is connected, by the game's own rule (GameActivity.gamepadLike), which glyphs its buttons wear, and calls when that changes */
public final class Pads {
    private static InputManager.InputDeviceListener listener;
    private static final List<Runnable> onChange = new CopyOnWriteArrayList<>();

    private Pads() {}

    public static boolean connected(Context c) {
        if (c.getSystemService(InputManager.class) == null) return true;   // unknown: the face buttons, as before
        return pad(c) != null;
    }

    /** The glyphs of the pad in use: an external pad before a handheld's built-in one ({@link PadGlyphs}) */
    static int style(Context c) {
        InputDevice d = pad(c);
        return d == null ? PadGlyphs.LETTERS : PadGlyphs.styleOf(d.getVendorId());
    }

    private static InputDevice pad(Context c) {
        InputManager im = c.getSystemService(InputManager.class);
        if (im == null) return null;
        InputDevice built = null;
        for (int id : im.getInputDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual() || !(d.supportsSource(InputDevice.SOURCE_GAMEPAD) || d.supportsSource(InputDevice.SOURCE_JOYSTICK))) continue;
            if (d.isExternal()) return d;
            if (built == null) built = d;
        }
        return built;
    }

    /** Once a process for the listener; every change runs on the main thread when a device comes, goes or changes */
    static void watch(Context app, Runnable change) {
        if (!onChange.contains(change)) onChange.add(change);
        if (listener != null) return;
        InputManager im = app.getSystemService(InputManager.class);
        if (im == null) return;
        listener = new InputManager.InputDeviceListener() {
            @Override public void onInputDeviceAdded(int id) { changed(); }
            @Override public void onInputDeviceRemoved(int id) { changed(); }
            @Override public void onInputDeviceChanged(int id) { changed(); }
        };
        im.registerInputDeviceListener(listener, new Handler(Looper.getMainLooper()));
    }

    /**
     * GANUPI: the names of the pads connected, the one in use first, by the game's rule (GameActivity.pad): a full pad (A, B and a stick) before a part of
     * one (a pad's media keys show as their own "Consumer Control" device), an external one before a built-in one. Parts are left out when a full pad is there
     */
    static String[] names(Context c) {
        InputManager im = c.getSystemService(InputManager.class);
        if (im == null) return new String[0];
        java.util.List<String> fullExt = new java.util.ArrayList<>(), fullBuilt = new java.util.ArrayList<>(), part = new java.util.ArrayList<>();
        for (int id : im.getInputDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual() || !(d.supportsSource(InputDevice.SOURCE_GAMEPAD) || d.supportsSource(InputDevice.SOURCE_JOYSTICK))) continue;
            String n = d.getName() == null ? "" : d.getName().trim().replaceAll("(?i)\\s+(Consumer Control|System Control|Keyboard|Mouse)$", "");
            if (n.isEmpty()) n = "Gamepad";   // a pad of several parts is named after its first one: "BSP-D11 Consumer Control" is the pad BSP-D11
            boolean[] keys = d.hasKeys(android.view.KeyEvent.KEYCODE_BUTTON_A, android.view.KeyEvent.KEYCODE_BUTTON_B);
            boolean full = keys[0] && keys[1] && d.getMotionRange(android.view.MotionEvent.AXIS_X, InputDevice.SOURCE_JOYSTICK) != null
                    && d.getMotionRange(android.view.MotionEvent.AXIS_Y, InputDevice.SOURCE_JOYSTICK) != null;
            java.util.List<String> into = !full ? part : d.isExternal() ? fullExt : fullBuilt;
            if (!into.contains(n)) into.add(n);
        }
        fullExt.addAll(fullBuilt);
        if (fullExt.isEmpty()) fullExt.addAll(part);
        return fullExt.toArray(new String[0]);
    }

    /** GANUPI: a watcher that no longer shows (its view left the window) */
    static void unwatch(Runnable change) { onChange.remove(change); }

    private static void changed() { for (Runnable r : onChange) r.run(); }
}
