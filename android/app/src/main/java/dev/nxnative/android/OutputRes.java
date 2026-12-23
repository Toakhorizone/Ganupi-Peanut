package dev.nxnative.android;
// GANUPI: new file. Output resolution: the size of the game's surface on the device's own screen, below the screen's own. The upscaler (SGSR / FSR at the
// present, vka_present.c) scales the game's picture up to this size, and the display hardware scales the surface on to the whole screen at no GPU cost, as a
// TV's picture is (dev.peanuts.TvPicture, ScreenRole.deviceSurface). Lines are the surface's short side; its shape stays the window's. A default in Settings ›
// Graphics › Picture and a row in each game's Picture settings, from the next start. Laid out as ResScale.

import android.content.Context;

final class OutputRes {
    private OutputRes() {}

    static final String KEY = "out_res";   // int: the surface's short side in lines (0 = the screen's own); absent: the default (the game's own key: Prefs.gameKey)
    private static final int[] LINES = {0, 1600, 1440, 1200, 1080, 900, 720};
    private static final String[] NAMES = {"Screen (full size)", "1600p", "1440p", "1200p", "1080p", "900p", "720p"};
    private static final String[] SHORT = {"Screen", "1600p", "1440p", "1200p", "1080p", "900p", "720p"};
    static final String NOTE = "The size of the finished picture for your screen, not the size the game draws at: the upscaler enlarges the game's picture to this many lines. The screen's own hardware scales it on to the whole screen, so below the screen's size the GPU does less work. From the next start.";

    private static int index(int lines) {
        for (int i = 0; i < LINES.length; i++) if (LINES[i] == lines) return i;
        return 0;   // anything else stored: the screen's size
    }

    /** The default for every game, in lines (0: the screen's size) */
    static int global(Context c) { return LINES[index(Prefs.of(c).getInt(KEY, 0))]; }

    static void global(Context c, int lines) {
        if (lines == 0) Prefs.of(c).edit().remove(KEY).commit();
        else Prefs.of(c).edit().putInt(KEY, lines).commit();
    }

    static boolean own(Context c, String id) { return Prefs.of(c).contains(Prefs.gameKey(KEY, id)); }

    /** The lines a game's surface has on the device's screen (0: the screen's size) */
    static int lines(Context c, String id) { return LINES[index(Prefs.of(c).getInt(Prefs.gameKey(KEY, id), global(c)))]; }

    static void set(Context c, String id, Integer lines) {
        if (lines == null) Prefs.of(c).edit().remove(Prefs.gameKey(KEY, id)).commit();
        else Prefs.of(c).edit().putInt(Prefs.gameKey(KEY, id), lines).commit();
    }

    /** The game's row in Picture */
    static Ui.Setting row(MainActivity a, Game g, Runnable done) {
        String id = g.titleId;
        Ui.Setting s = new Ui.Setting(a, "📐", "Output resolution", v -> {
            String[] labels = new String[NAMES.length + 1];
            labels[0] = "Default (Settings: " + SHORT[index(global(a))] + ")";
            System.arraycopy(NAMES, 0, labels, 1, NAMES.length);
            new dev.peanuts.ui.Sheet(a).setTitle("Output resolution \u00b7 " + g.name).setSingleChoiceItems(labels, own(a, id) ? index(lines(a, id)) + 1 : 0, (x, w) -> {
                set(a, id, w == 0 ? null : LINES[w - 1]);
                x.dismiss();
                done.run();
            }).setNegativeButton("Cancel", null).show();
        }).value(SHORT[index(lines(a, id))] + (own(a, id) ? "" : " (default)")).chevron(a);
        return s.note(NOTE);
    }

    /** GANUPI: Settings' value, as its row shows it */
    static String globalValue(android.content.Context c) { return NAMES[index(global(c))]; }

    /** Settings › Performance and picture */
    static Ui.Setting defaultRow(MainActivity a) {
        Ui.Setting[] s = new Ui.Setting[1];
        s[0] = new Ui.Setting(a, "📐", "Output resolution", v -> new dev.peanuts.ui.Sheet(a).setTitle("Output resolution")
                .setSingleChoiceItems(NAMES, index(global(a)), (d, w) -> {
                    global(a, LINES[w]);
                    s[0].value(NAMES[index(global(a))]);
                    d.dismiss();
                    a.refreshPicture();   // GANUPI: the Picture preset row says whether this is still a preset
                }).setNegativeButton("Cancel", null).show()).chevron(a);
        return s[0].value(NAMES[index(global(a))]).note(NOTE);
    }
}
