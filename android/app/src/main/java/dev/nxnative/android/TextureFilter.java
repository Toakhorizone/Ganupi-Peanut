package dev.nxnative.android;

import android.content.Context;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;

/**
 * GANUPI: texture filtering, one setting for every game (Settings › Graphics › Picture, and the in-game panel's Display tab, live): how many texels along a slant the textures of a
 * game's world take at least (the host's DM_VK_ANISO, vka_aniso.h). A road or a floor stays sharp into the distance; the size the game draws at stays as it is. A game that asks
 * for more keeps its own.
 */
final class TextureFilter {
    private TextureFilter() {}

    static final int[] VALUES = {0, 4, 8, 16};
    static final String[] NAMES = {"The game's own", "4x", "8x (recommended)", "16x (sharpest far away)"};
    /** 8x (owner 2026-12-24, sharper textures in every game): on an Adreno 840 it cost 0.1 ms of GPU time at most, and 16x smoothed the grain of a road close by */
    static final int DEFAULT = 8;
    private static final String KEY = "tex_aniso";

    static int value(Context c) { return VALUES[index(Prefs.of(c).getInt(KEY, DEFAULT))]; }
    static int index(int value) { for (int i = 0; i < VALUES.length; i++) if (VALUES[i] == value) return i; return index(DEFAULT); }
    static int index(Context c) { return index(value(c)); }
    static void pick(Context c, int index) { Prefs.of(c).edit().putInt(KEY, VALUES[index]).commit(); }
    static String label(int index) { return GameSettings.shortName(NAMES[index]); }

    /** The host's switch for a run (env.txt lines come after it and win) */
    static String line(Context c) { return "DM_VK_ANISO=" + value(c); }

    /** The in-game panel's rows (Display tab, under its "Texture filtering" heading): applied at once, for every game */
    static void rows(Context c, LinearLayout box) {
        RadioGroup g = new RadioGroup(c);
        for (int i = 0; i < NAMES.length; i++) { RadioButton b = new RadioButton(c); b.setText(NAMES[i]); b.setId(3450 + i); g.addView(b); if (i == index(c)) b.setChecked(true); }
        g.setOnCheckedChangeListener((gr, id) -> { pick(c, id - 3450); push(c); });
        box.addView(g);
        TextView note = new TextView(c);
        note.setText("Sharper roads, floors and grass in the distance, in every game. The resolution stays the same.");
        note.setTextSize(12);
        note.setTextColor(android.graphics.Color.LTGRAY);
        box.addView(note);
    }

    private static void push(Context c) {
        File ext = c.getExternalFilesDir(null);   // GameActivity's DM_CTL: <app files>/ctl.txt (only the running game reads it)
        if (ext == null) return;
        try (FileWriter w = new FileWriter(new File(ext, "ctl.txt"), true)) {
            w.write("env " + line(c) + "\n");
        } catch (IOException e) { Native.note("[RED] texture filtering: the setting could not be sent to the game (" + e.getMessage() + "); it applies at the next start"); }
    }
}
