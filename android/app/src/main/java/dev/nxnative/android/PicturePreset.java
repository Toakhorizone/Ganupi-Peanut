package dev.nxnative.android;
// GANUPI: new file. Picture preset: one choice in a game's Picture settings that sets Console mode, Resolution scale and Output resolution together (the Upscaler stays the player's own choice),
// from the sharpest picture to the lightest on the GPU and the battery. Nothing of its own is stored: it writes those rows' per-game choices, and its value is
// the preset they match (else "Custom"). From the next start, as the rows it sets.

final class PicturePreset {
    private PicturePreset() {}

    private static final String[] NAMES = {
            "Sharpest: full size, 1x",
            "Balanced: 1x, output 1600p",
            "Power saver: 0.75x, output 1200p",
            "Most battery: 0.5x, output 900p"};
    private static final String[] SHORT = {"Sharpest", "Balanced", "Power saver", "Most battery"};
    private static final int[] QUARTERS = {4, 4, 3, 2};   // ResScale
    private static final int[] LINES = {0, 1600, 1200, 900};   // OutputRes
    static final String NOTE = "Sets Console mode (Docked), Resolution scale and Output resolution together; the Upscaler stays your own choice. Lighter presets keep the game cooler and the battery longer. From the next start.";

    /** The preset the game's rows match, or -1 */
    static int current(android.content.Context c, String id) {
        if (ScreenMode.fixed(id) == null && ScreenMode.mode(c, id) != 0) return -1;
        for (int i = 0; i < NAMES.length; i++)
            if (ResScale.quarters(c, id) == QUARTERS[i] && OutputRes.lines(c, id) == LINES[i]) return i;
        return -1;
    }

    static void apply(android.content.Context c, String id, int i) {
        if (ScreenMode.fixed(id) == null) ScreenMode.set(c, id, 0);   // Docked, unless the game's mode is fixed
        ResScale.set(c, id, QUARTERS[i]);
        OutputRes.set(c, id, LINES[i]);
    }

    /** Back to the defaults in Settings for the three rows */
    static void clear(android.content.Context c, String id) {
        ScreenMode.set(c, id, null);
        ResScale.set(c, id, null);
        OutputRes.set(c, id, null);
    }

    // ---- GANUPI: Settings › Graphics: the same presets for every game (the three rows' defaults in Settings) ----

    static int currentDefault(android.content.Context c) {
        if (ScreenMode.global(c) != 0) return -1;
        for (int i = 0; i < NAMES.length; i++)
            if (ResScale.global(c) == QUARTERS[i] && OutputRes.global(c) == LINES[i]) return i;
        return -1;
    }

    static String defaultValue(android.content.Context c) { int i = currentDefault(c); return i < 0 ? "Custom" : SHORT[i]; }

    static void applyDefault(android.content.Context c, int i) {
        ScreenMode.global(c, 0);
        ResScale.global(c, QUARTERS[i]);
        OutputRes.global(c, LINES[i]);
    }

    /** Settings › Graphics › Picture preset; done refreshes the page (the three rows it sets) */
    static Ui.Setting defaultRow(MainActivity a, Runnable done) {
        Ui.Setting s = new Ui.Setting(a, "🎚️", "Picture preset", v -> {
            String[] labels = new String[NAMES.length + 1];
            System.arraycopy(NAMES, 0, labels, 0, NAMES.length);
            labels[NAMES.length] = "Each game's own (Console mode, 1x, the screen's size)";
            new dev.peanuts.ui.Sheet(a).setTitle("Picture preset").setSingleChoiceItems(labels, currentDefault(a), (x, w) -> {
                if (w == NAMES.length) { ScreenMode.global(a, -1); ResScale.global(a, ResScale.ONE); OutputRes.global(a, 0); } else applyDefault(a, w);
                x.dismiss();
                done.run();
            }).setNegativeButton("Cancel", null).show();
        }).value(defaultValue(a)).chevron(a);
        return s.note(NOTE);
    }

    /** The game's row at the top of Picture */
    static Ui.Setting row(MainActivity a, Game g, Runnable done) {
        String id = g.titleId;
        int now = current(a, id);
        Ui.Setting s = new Ui.Setting(a, "🎚️", "Picture preset", v -> {
            String[] labels = new String[NAMES.length + 1];
            System.arraycopy(NAMES, 0, labels, 0, NAMES.length);
            labels[NAMES.length] = "Settings' defaults (clear this game's choices)";
            new dev.peanuts.ui.Sheet(a).setTitle("Picture preset \u00b7 " + g.name).setSingleChoiceItems(labels, current(a, id), (x, w) -> {
                if (w == NAMES.length) clear(a, id); else apply(a, id, w);
                x.dismiss();
                done.run();
            }).setNegativeButton("Cancel", null).show();
        }).value(now < 0 ? "Custom" : SHORT[now]).chevron(a);
        return s.note(NOTE);
    }
}
