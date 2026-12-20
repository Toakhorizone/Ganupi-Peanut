package dev.nxnative.android;
// GANUPI: new file. Settings profile: a game's Graphics settings are its own (This game), or they are Settings › Graphics, for every game (Global). Switching to
// Global copies the game's own graphics choices into Settings and clears them from the game, so the game and every other game follow Settings; while a game is
// Global, a graphics choice made on its page (or in its in-game panel) goes to Settings the same way (sync: the launcher's preference listener, and the game's
// start). Switching back to This game keeps the game on Settings' values until one of its rows is changed.

import android.content.Context;
import android.content.SharedPreferences;

final class GfxProfile {
    private GfxProfile() {}

    /** boolean, per game ("gfx_global@<title ID>"): true = Global */
    static final String KEY = "gfx_global";
    static final String[] NAMES = {"This game: its own graphics settings", "Global: Settings › Graphics, for every game"};
    static final String[] SHORT = {"This game", "Global"};
    static final String NOTE = "This game keeps its own graphics settings. Global copies them to Settings › Graphics, for every game, and a change made here goes there too.";

    /** A game's graphics setting and the Settings key that holds its value for every game (the same name, but Display's Fill) */
    static final String[][] KEYS = {
            {"console_mode", "console_mode"}, {"res_scale", "res_scale"}, {"out_res", "out_res"}, {"ndsr_choice2", "ndsr_choice2"}, {"ndsr_sharp", "ndsr_sharp"},
            {"crt_mode", "crt_mode"}, {"fps_cap", "fps_cap"}, {"drs2", "drs2"}, {"gpu_driver", "gpu_driver"}, {"lsfg", "lsfg"},
            {"stretch", "stretch"}, {"aspect", Prefs.ASPECT_ALL}};

    static boolean global(Context c, String id) { return id != null && Prefs.of(c).getBoolean(Prefs.gameKey(KEY, id), false); }

    static void set(Context c, String id, boolean global) {
        if (global) {
            Prefs.of(c).edit().putBoolean(Prefs.gameKey(KEY, id), true).commit();
            sync(c, id);
        } else Prefs.of(c).edit().remove(Prefs.gameKey(KEY, id)).commit();
    }

    /** A Global game's own graphics choices moved to Settings (copied, then cleared from the game); nothing for a game of its own */
    static void sync(Context c, String id) {
        if (!global(c, id)) return;
        SharedPreferences p = Prefs.of(c);
        SharedPreferences.Editor e = p.edit();
        boolean any = false;
        for (String[] k : KEYS) {
            String own = Prefs.gameKey(k[0], id);
            if (!p.contains(own)) continue;
            Object v = p.getAll().get(own);
            if (k[0].equals("aspect")) {   // Display: Fill, or the game as shipped, is every game's; a game's own Aspect ratio stays its own
                if (ScreenShape.CHOICE.equals(v)) e.putString(Prefs.ASPECT_ALL, ScreenShape.CHOICE);
                else if (Prefs.SHIPPED.equals(v)) e.remove(Prefs.ASPECT_ALL);
                else continue;
                e.remove(own);
                any = true;
                continue;
            }
            if (v instanceof Integer) e.putInt(k[1], (Integer) v);
            else if (v instanceof Boolean) e.putBoolean(k[1], (Boolean) v);
            else if (v instanceof Float) e.putFloat(k[1], (Float) v);
            else if (v instanceof Long) e.putLong(k[1], (Long) v);
            else if (v instanceof String) e.putString(k[1], (String) v);
            e.remove(own);
            any = true;
        }
        if (any) e.commit();
    }

    /** The game's own key a preference key is ("res_scale@<title ID>"): its title ID when it is a graphics setting, else null */
    static String gameOf(String prefKey) {
        if (prefKey == null) return null;
        int at = prefKey.lastIndexOf('@');
        if (at <= 0 || prefKey.length() - at != 17) return null;
        String k = prefKey.substring(0, at);
        for (String[] g : KEYS) if (g[0].equals(k)) return prefKey.substring(at + 1);
        return null;
    }

    /** The game's row at the top of Graphics */
    static Ui.Setting row(MainActivity a, Game g, Runnable done) {
        String id = g.titleId;
        boolean on = global(a, id);
        Ui.Setting s = new Ui.Setting(a, "🗂️", "Settings profile", v -> new dev.peanuts.ui.Sheet(a).setTitle("Settings profile \u00b7 " + g.name)
                .setSingleChoiceItems(NAMES, global(a, id) ? 1 : 0, (x, w) -> {
                    x.dismiss();
                    if ((w == 1) == global(a, id)) return;
                    if (w == 0) { set(a, id, false); done.run(); return; }
                    new dev.peanuts.ui.Sheet(a).setTitle("Use Global for " + g.name + "?")
                            .setMessage("This game's own graphics settings are copied to Settings › Graphics and become every game's. From then on, a graphics change made on this page goes to Settings too.")
                            .setPositiveButton("Copy to Settings", (y, z) -> { set(a, id, true); done.run(); })
                            .setNegativeButton("Cancel", null).show();
                }).setNegativeButton("Cancel", null).show()).value(SHORT[on ? 1 : 0]).chevron(a);
        return s.note(NOTE);
    }
}
