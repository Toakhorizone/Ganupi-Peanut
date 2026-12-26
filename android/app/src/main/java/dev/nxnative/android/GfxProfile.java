package dev.nxnative.android;
// GANUPI: new file. Settings profile: a game's Graphics settings are its own (This game), or they are Settings › Graphics, for every game (Global). Switching to
// Global copies the game's own graphics choices into Settings and clears them from the game, so the game and every other game follow Settings; while a game is
// Global, a graphics choice made on its page (or in its in-game panel) makes it This game with that choice (owned: the launcher's preference listener, and the
// game's start), and Settings stays as it is. This game keeps the game on Settings' values until one of its rows is changed.

import android.content.Context;
import android.content.SharedPreferences;

final class GfxProfile {
    private GfxProfile() {}

    /** boolean, per game ("gfx_global@<title ID>"): true = Global */
    static final String KEY = "gfx_global";
    static final String[] NAMES = {"Custom: this game's own graphics settings", "Global: Settings › Graphics, for every game"};
    /** GANUPI: the row says which settings the game is using now, and what the other choice would do (owner 2026-12-20: "This game" alone was unclear) */
    static final String[] SHORT = {"Custom", "Global"};   // GANUPI: Custom, not "This game" (owner 2026-12-21)
    static final String[] NOTES = {
            "A change below is for this game alone; a row marked (default) follows Settings › Graphics until it is changed here. Choose Global and the choices made here move to Settings, for every game.",
            "The rows below are Settings › Graphics, the same for every game. A change here makes this game Custom, with its own settings; Settings stays as it is."};

    /** A game's graphics setting and the Settings key that holds its value for every game (the same name, but Display's Fill) */
    static final String[][] KEYS = {
            {"console_mode", "console_mode"}, {"res_scale", "res_scale"}, {"out_res", "out_res"}, {"ndsr_choice2", "ndsr_choice2"}, {"ndsr_sharp", "ndsr_sharp"},
            {"crt_mode", "crt_mode"}, {"smaa", "smaa"}, {"fps_cap", "fps_cap"}, {"drs2", "drs2"}, {"gpu_driver", "gpu_driver"}, {"lsfg", "lsfg"},
            {"stretch", "stretch"}, {"aspect", Prefs.ASPECT_ALL}};

    /** GANUPI: Global is the default (owner 2026-12-20); a game that had graphics settings of its own before then keeps them (This game: keepOwn) */
    static boolean global(Context c, String id) {
        if (id == null) return false;
        keepOwn(c);
        return Prefs.of(c).getBoolean(Prefs.gameKey(KEY, id), true);
    }

    static void set(Context c, String id, boolean global) {
        Prefs.of(c).edit().putBoolean(Prefs.gameKey(KEY, id), global).commit();   // saved either way: a game's choice stays its own whatever the default
        if (global) sync(c, id);
    }

    private static final String KEPT = "gfx_global_kept";

    /** Once: each game with a graphics setting of its own and no profile chosen is set to This game, so Global as the default moves nothing to Settings */
    static void keepOwn(Context c) {
        SharedPreferences p = Prefs.of(c);
        if (p.getBoolean(KEPT, false)) return;
        SharedPreferences.Editor e = p.edit().putBoolean(KEPT, true);
        for (String k : p.getAll().keySet()) {
            String id = gameOf(k);
            if (id != null && !p.contains(Prefs.gameKey(KEY, id))) e.putBoolean(Prefs.gameKey(KEY, id), false);
        }
        e.commit();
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
                else if (Prefs.SHIPPED.equals(v)) e.putString(Prefs.ASPECT_ALL, Prefs.SHIPPED);   // GANUPI: as shipped kept (absent is Fill: Prefs.fillAll)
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

    /**
     * GANUPI (owner 2026-12-21: "jika saya mengganti settingan di gamepage tiap game, profile graphicnya langsung ganti otomatis ke custom"): a graphics
     * choice made for a Global game, on its page or in its in-game panel, makes the game This game, with that choice its own; Settings › Graphics and the
     * other games stay as they are. Rows the player did not change keep following Settings ((default)). Nothing for a game that is This game already
     */
    static void owned(Context c, String id) {
        if (id == null || !global(c, id)) return;
        SharedPreferences p = Prefs.of(c);
        for (String[] k : KEYS) {
            if (!p.contains(Prefs.gameKey(k[0], id))) continue;
            p.edit().putBoolean(Prefs.gameKey(KEY, id), false).commit();
            return;
        }
    }

    /**
     * GANUPI (owner 2026-12-21: the in-game panel's Display tab is to be for every game): v kept as Settings' value of key, and each game's own choice of it
     * cleared, so every game follows. A game keeps its profile (Custom or Global) and can get its own choice again on its page
     */
    static void everyGame(Context c, String key, Object v) {
        SharedPreferences p = Prefs.of(c);
        SharedPreferences.Editor e = p.edit();
        for (java.util.Map.Entry<String, ?> k : p.getAll().entrySet()) {
            if (!k.getKey().startsWith(key + "@") || k.getKey().length() != key.length() + 17) continue;
            if (key.equals("aspect") && !ScreenShape.CHOICE.equals(k.getValue()) && !Prefs.SHIPPED.equals(k.getValue())) continue;   // a game's own Aspect ratio (a 4:3 version) stays
            e.remove(k.getKey());
        }
        String all = key.equals("aspect") ? Prefs.ASPECT_ALL : key;
        if (v instanceof Integer) e.putInt(all, (Integer) v);
        else if (v instanceof Boolean) e.putBoolean(all, (Boolean) v);
        else e.putString(all, (String) v);
        e.commit();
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

    /** Words drawn after a row's title, in the accent colour: the title's text (which finds the row's help and icon) stays as it is; a reader hears them too */
    static void aside(Context c, android.widget.TextView title, String words) {
        android.graphics.Paint pt = new android.graphics.Paint(title.getPaint());
        pt.setColor(c.getColor(R.color.bn_accent));
        android.graphics.Paint.FontMetricsInt fm = pt.getFontMetricsInt();
        int w = (int) Math.ceil(pt.measureText(words)), h = fm.descent - fm.ascent;
        android.graphics.drawable.Drawable d = new android.graphics.drawable.Drawable() {
            @Override public void draw(android.graphics.Canvas cv) { cv.drawText(words, getBounds().left, getBounds().top - fm.ascent, pt); }
            @Override public void setAlpha(int alpha) { pt.setAlpha(alpha); }
            @Override public void setColorFilter(android.graphics.ColorFilter cf) { pt.setColorFilter(cf); }
            @Override public int getOpacity() { return android.graphics.PixelFormat.TRANSLUCENT; }
        };
        d.setBounds(0, 0, w, h);
        title.setLayoutParams(new android.widget.LinearLayout.LayoutParams(android.view.ViewGroup.LayoutParams.WRAP_CONTENT, android.view.ViewGroup.LayoutParams.WRAP_CONTENT));   // the words right after the title
        title.setCompoundDrawablePadding(Ui.dp(c, 6));
        title.setCompoundDrawablesRelative(null, null, d, null);
        title.setContentDescription(title.getText() + " " + words);
    }

    /** The game's row at the top of Graphics */
    static Ui.Setting row(MainActivity a, Game g, Runnable done) {
        String id = g.titleId;
        boolean on = global(a, id);
        Ui.Setting s = new Ui.Setting(a, "🗂️", "Settings profile", v -> new dev.peanuts.ui.Sheet(a).setTitle("Settings profile \u00b7 " + g.name)
                .setSingleChoiceItems(NAMES, global(a, id) ? 1 : 0, (x, w) -> {
                    x.dismiss();
                    if ((w == 1) == global(a, id)) return;
                    set(a, id, w == 1);   // GANUPI: at once, no question first (owner 2026-12-20); the row's note says what Global does
                    done.run();
                }).setNegativeButton("Cancel", null).show()).chevron(a);
        aside(a, s.title, "(" + SHORT[on ? 1 : 0] + ")");   // GANUPI: the profile in use beside the title (owner 2026-12-20), the title's text stays the row's name
        return s.note(NOTES[on ? 1 : 0]);
    }
}
