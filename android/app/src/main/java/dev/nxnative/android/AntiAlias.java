package dev.nxnative.android;

import android.content.Context;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;

/**
 * GANUPI: Anti-aliasing: SMAA 1x over the game's finished picture (dm/gfx/vk_android/vka_smaa.inc, DM_VK_SMAA), before the upscaler and before frame generation.
 * Settings › Graphics › Picture holds the default for every game, Game settings › Anti-aliasing each game's own, and the in-game panel's Display tab changes it live for
 * every game (a DM_CTL line, as CrtFilter sends its choice).
 */
final class AntiAlias {
    private AntiAlias() {}

    /** The choices in the order shown; the index is DM_VK_SMAA's value. New choices go at the end: the stored choice is an index into this list */
    static final String[] MODES = {"Off", "SMAA Medium (lightest)", "SMAA High (recommended)", "SMAA Ultra (finds the faintest edges)"};
    static final int OFF = 0;
    private static final String KEY = "smaa";

    /** The default for every game (Settings › Graphics › Picture) */
    static int mode(Context c) { return clamp(Prefs.of(c).getInt(KEY, OFF)); }
    static void modeDefault(Context c, int m) { Prefs.of(c).edit().putInt(KEY, m).commit(); }
    static boolean ownMode(Context c, String titleId) { return Prefs.of(c).contains(Prefs.gameKey(KEY, titleId)); }
    /** The game's own choice, else the default */
    static int mode(Context c, String titleId) { return clamp(Prefs.of(c).getInt(Prefs.gameKey(KEY, titleId), mode(c))); }
    /** The game's own choice (null: follow the default), sent to a running game at once */
    static void mode(Context c, String titleId, Integer m) {
        if (m == null) Prefs.of(c).edit().remove(Prefs.gameKey(KEY, titleId)).commit(); else Prefs.of(c).edit().putInt(Prefs.gameKey(KEY, titleId), m).commit();
        push(c, titleId);
    }
    static String label(int m) { return GameSettings.shortName(MODES[clamp(m)]); }
    private static int clamp(int m) { return m >= 0 && m < MODES.length ? m : OFF; }

    /** The host's switch for a run (env.txt lines come after it and win) */
    static String line(Context c, String titleId) { return "DM_VK_SMAA=" + mode(c, titleId); }

    private static void push(Context c, String titleId) {
        File ext = c.getExternalFilesDir(null);   // GameActivity's DM_CTL: <app files>/ctl.txt (only the running game reads it)
        if (ext == null) return;
        try (FileWriter w = new FileWriter(new File(ext, "ctl.txt"), true)) {
            w.write("env " + line(c, titleId) + "\n");
        } catch (IOException e) { Native.note("[RED] anti-aliasing: the setting could not be sent to the game (" + e.getMessage() + "); it applies at the next start"); }
    }

    /** The in-game panel's rows (Display tab, under its "Anti-aliasing" heading): one choice, applied at once, for every game */
    static void rows(Context c, LinearLayout box, String titleId) {
        RadioGroup g = new RadioGroup(c);
        for (int i = 0; i < MODES.length; i++) { RadioButton b = new RadioButton(c); b.setText(MODES[i]); b.setId(3500 + i); g.addView(b); if (i == mode(c, titleId)) b.setChecked(true); }
        g.setOnCheckedChangeListener((gr, id) -> { GfxProfile.everyGame(c, KEY, id - 3500); push(c, titleId); });
        box.addView(g);
    }
}
