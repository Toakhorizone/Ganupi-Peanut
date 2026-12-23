package dev.peanuts.ui;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.os.Handler;
import android.os.Looper;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

import dev.nxnative.android.R;
import dev.peanuts.mods.CheatsPage;
import dev.peanuts.mods.ModRuntime;
import dev.peanuts.mods.ModStore;
import dev.peanuts.settings.ModsSection;

/**
 * GANUPI: Settings › Mod Manager (owner 2026-12-22: a game's page lists only the mods added to it, and one menu has them all). The mods without a game first
 * (ModRuntime.strays: added before mod.json said whose a mod is, in a folder of several games), each with Choose game, and those of a game of the folder that has
 * no build yet; then a card for every game that has something: its mods with their switches and a ⋯ (another game of the folder, delete), and its cheats; then
 * the games with nothing yet. A game opens its own Mods &amp; Cheats page here (CheatsPage.manage), with Add, the order of the mods, Get mods and the cheats,
 * and Back comes to the list again.
 * The rows, the switches and the questions are the game page's own (ModsSection). What the games have is read off the main thread, and the list is drawn again
 * only when that changed, so a scroll, a focus and a switch stay where they are.
 */
final class ModManager {
    private ModManager() {}

    private static final Handler UI = new Handler(Looper.getMainLooper());

    /** A game the app knows, with what it has */
    private static final class Entry {
        final String id, name, gameDir, packDir;
        File home;
        boolean built;
        List<ModStore.Mod> mods = new ArrayList<>();
        int cheats, on;
        Entry(String[] g) { id = g[0]; name = g[1]; gameDir = g[2]; packDir = g[3]; }
        boolean empty() { return mods.isEmpty() && cheats == 0; }
    }

    /** A mod that is no game's here, or one of a game that is not built yet, and the games of its folder, the built ones first */
    private static final class Stray {
        final ModStore.Mod mod; final List<Entry> games;
        final boolean waits;   // its game is in the folder and has no build yet
        Stray(ModStore.Mod mod, List<Entry> games, boolean waits) { this.mod = mod; this.games = games; this.waits = waits; }
        /** The game it is for, as far as the app knows its name; null: not */
        Entry game() { for (Entry e : games) if (e.id.equalsIgnoreCase(mod.titleId)) return e; return null; }
    }

    private static final class Found {
        final List<Entry> games = new ArrayList<>();
        final List<Stray> strays = new ArrayList<>(), waiting = new ArrayList<>();
        /** The games of a folder: another one can take a mod of it */
        List<Entry> beside(Entry e) { List<Entry> out = new ArrayList<>(); for (Entry x : games) if (x.home.equals(e.home)) out.add(x); return out; }
    }

    private static Activity owner;
    private static LinearLayout col;
    private static View top, intro;
    private static TextView working;         // how far an install or a delete is
    private static Found found;              // what the list was drawn from; kept, so the next opening shows it at once
    private static String drawn;             // its signature; null: the column shows something else
    private static boolean loading, stale;   // a read runs, and something changed meanwhile
    private static int listY;                // where the list was when a game was opened
    private static String opened;            // that game: a controller's focus goes back to it

    /** SettingsPage.column: the section's page, laid out with the others; its content comes when it shows */
    static void fill(Activity a, LinearLayout into, View header, View line) {
        owner = a; col = into; top = header; intro = line;
        drawn = null;
        draw();
    }

    /** SettingsPage.show: the section shows now */
    static void shown() {
        ModsSection.watch = ModManager::news;
        if (drawn == null) draw();
        load();
    }

    /** Another section, the sections or Home shows: a game's page that was open here is closed, the list is next */
    static void hidden() {
        if (ModsSection.watch != null) ModsSection.watch = null;
        if (owner != null && CheatsPage.managedIn(owner)) { CheatsPage.left(); drawn = null; }
    }

    /** The activity shows again: a mod or a cheat may have been switched in a game */
    static void refresh() { if (showing() && !CheatsPage.managedIn(owner)) load(); }

    static void forget() {
        ModsSection.watch = null;
        owner = null; col = null; top = null; intro = null; working = null; drawn = null;
    }

    private static boolean showing() { return owner != null && col != null && col.isAttachedToWindow() && "mods".equals(SettingsPage.current()); }

    // ---- What the games have ----

    private static final Runnable LOAD = ModManager::load;

    /** ModsSection's news: how far an install or a delete is; and the list again once it is quiet (a build tells every percent) */
    private static void news() {
        if (!showing() || CheatsPage.managedIn(owner)) return;
        working();
        UI.removeCallbacks(LOAD);
        UI.postDelayed(LOAD, 200);
    }

    private static void load() {
        if (owner == null) return;
        if (loading) { stale = true; return; }
        loading = true;
        Context app = owner.getApplicationContext();
        new Thread(() -> {
            Found f = null;
            try { f = read(app); } catch (RuntimeException e) { android.util.Log.w("peanuts", "mod manager: " + e); }
            Found now = f;
            UI.post(() -> {
                loading = false;
                if (now != null) found = now;
                if (stale) { stale = false; load(); return; }
                if (owner != null && col != null && !CheatsPage.managedIn(owner)) draw();
            });
        }, "peanuts-mod-manager").start();
    }

    private static Found read(Context c) {
        Found f = new Found();
        Map<File, List<Entry>> homes = new LinkedHashMap<>();
        List<Entry> unbuilt = new ArrayList<>();
        for (String[] g : dev.nxnative.android.GamePagePort.games(c)) {
            Entry e = new Entry(g);
            File pack = e.packDir == null || e.packDir.isEmpty() ? null : new File(e.packDir);
            e.built = pack != null && new File(pack, "pack.tsv").isFile();
            e.home = ModRuntime.home(c, e.id, e.gameDir == null || e.gameDir.isEmpty() ? null : new File(e.gameDir), e.built ? pack.getParentFile() : null);
            if (e.home == null) continue;
            if (!e.built) { unbuilt.add(e); continue; }   // no page to add mods or cheats on; mods from a build it had are still its own
            ModsSection.claim(c, e.id, e.home);
            e.mods = ModRuntime.mods(e.home, e.id);
            int[] n = CheatsPage.counts(c, e.id, e.name, e.gameDir, e.packDir);
            e.cheats = n[0]; e.on = n[1];
            f.games.add(e);
            homes.computeIfAbsent(e.home, k -> new ArrayList<>()).add(e);
        }
        f.games.sort((x, y) -> x.name.compareToIgnoreCase(y.name));
        for (Map.Entry<File, List<Entry>> h : homes.entrySet()) {
            List<String> ids = new ArrayList<>();
            for (Entry e : h.getValue()) ids.add(e.id);
            h.getValue().sort((x, y) -> x.name.compareToIgnoreCase(y.name));
            List<ModStore.Mod> strays = ModRuntime.strays(h.getKey(), ids);
            if (strays.isEmpty()) continue;
            // the folder's games without a build too, by the app's list and by their files: a mod of theirs is no stray
            List<Entry> games = new ArrayList<>(h.getValue());
            for (Entry e : unbuilt) if (e.home.equals(h.getKey())) { games.add(e); ids.add(e.id); }
            for (String id : ModRuntime.games(h.getKey())) {
                String[] t = ids.stream().anyMatch(id::equalsIgnoreCase) ? null : Library.scannedGame(id);
                if (t != null) { Entry e = new Entry(new String[] {id, t[0], t[1], ""}); e.home = h.getKey(); games.add(e); }
                ids.add(id);
            }
            java.util.Set<File> none = new java.util.HashSet<>();
            for (ModStore.Mod m : ModRuntime.strays(h.getKey(), ids)) none.add(m.dir);
            for (ModStore.Mod m : strays) (none.contains(m.dir) ? f.strays : f.waiting).add(new Stray(m, games, !none.contains(m.dir)));
        }
        return f;
    }

    /** Everything the list shows, in one string: the same again needs no new list */
    private static String signature(Found f) {
        if (f == null) return "loading";
        StringBuilder b = new StringBuilder().append(ModsSection.working() == null);
        for (Stray s : f.strays) b.append('|').append(s.mod.dir).append(s.mod.titleId).append(s.games.size());
        for (Stray s : f.waiting) b.append('|').append(s.mod.dir).append(of(s));
        for (Entry e : f.games) {
            b.append('\n').append(e.id).append(e.name).append(e.cheats).append('/').append(e.on);
            for (ModStore.Mod m : e.mods) b.append('|').append(m.dir).append(m.name).append(m.enabled).append(ModsSection.what(m));
            if (ModStore.needsBuild(e.mods)) b.append(ModsSection.ready(owner, e.id, e.name, e.gameDir, e.packDir, e.mods));
        }
        return b.toString();
    }

    // ---- The page ----

    /** The column: the open game's page, else the list when it is another than the one that shows */
    private static void draw() {
        if (owner == null || col == null) return;
        if (CheatsPage.managedIn(owner)) {
            drawn = null;
            col.removeAllViews();
            CheatsPage.managed(owner, col);
            return;
        }
        String now = signature(found);
        if (now.equals(drawn)) { working(); return; }
        boolean same = drawn != null;   // the list again after a switch: a controller's focus stays on its row
        int at = same && !col.isInTouchMode() ? col.getFocusables(View.FOCUS_FORWARD).indexOf(col.findFocus()) : -1;
        boolean first = "loading".equals(drawn) && showing() && !col.isInTouchMode();   // the page was opened before its games were read
        drawn = now;
        list();
        if (first) col.post(() -> {   // a controller: on the first game, as every other section opens on its first row
            if (!showing() || owner.getCurrentFocus() != null && owner.getCurrentFocus().isClickable()) return;
            for (View f : col.getFocusables(View.FOCUS_FORWARD)) if (!SettingsPage.isIn(f, col.getChildAt(0))) { f.requestFocus(); return; }
        });
        else if (at >= 0) col.post(() -> { List<View> l = col == null ? new ArrayList<>() : col.getFocusables(View.FOCUS_FORWARD); if (!l.isEmpty()) l.get(Math.min(at, l.size() - 1)).requestFocus(); });
    }

    private static void list() {
        Activity a = owner;
        Found f = found;
        col.removeAllViews();
        if (top.getParent() instanceof ViewGroup) ((ViewGroup) top.getParent()).removeView(top);
        col.addView(top);
        if (intro != null) {
            if (intro.getParent() instanceof ViewGroup) ((ViewGroup) intro.getParent()).removeView(intro);
            PUi.add(col, intro, 4);
        }
        working = note(a, "");
        PUi.add(col, working, 10);
        working();
        if (f == null) { PUi.add(col, note(a, "Looking at your games…"), 14); return; }
        if (f.games.isEmpty()) {
            PUi.add(col, note(a, "No built games yet. Build one in Settings › Library, then add mods and cheats to it here."), 14);
            return;
        }
        Map<String, Bitmap> covers = new HashMap<>();
        for (Entry e : f.games) { Bitmap b = Library.iconNow(e.id); if (b != null) covers.put(e.id.toUpperCase(Locale.ROOT), b); }

        if (!f.strays.isEmpty()) {
            PUi.add(col, PUi.section(a, "Without a game"), 14);
            LinearLayout card = PUi.add(col, PUi.listCard(a), 6);
            TextView why = note(a, "These mods do not say which game they are for, so no game uses them. Choose each one's game.");
            why.setPadding(PUi.dp(a, 12), PUi.dp(a, 8), PUi.dp(a, 12), PUi.dp(a, 6));
            card.addView(why);
            for (Stray s : f.strays) card.addView(stray(a, s, covers));
        }
        if (!f.waiting.isEmpty()) {
            PUi.add(col, PUi.section(a, "Not built yet"), f.strays.isEmpty() ? 14 : 18);
            LinearLayout card = PUi.add(col, PUi.listCard(a), 6);
            TextView why = note(a, "These mods are for a game that has no build. Build the game to use and change them.");
            why.setPadding(PUi.dp(a, 12), PUi.dp(a, 8), PUi.dp(a, 12), PUi.dp(a, 6));
            card.addView(why);
            for (Stray s : f.waiting) card.addView(stray(a, s, covers));
        }
        List<Entry> none = new ArrayList<>();
        boolean first = true;
        for (Entry e : f.games) {
            if (e.empty()) { none.add(e); continue; }
            if (first) PUi.add(col, PUi.section(a, "Your games"), f.strays.isEmpty() && f.waiting.isEmpty() ? 14 : 18);
            LinearLayout card = PUi.add(col, PUi.listCard(a), first ? 6 : 12);
            first = false;
            card.addView(game(a, e, covers));
            for (View v : ModsSection.rows(a, e.id, e.name, e.gameDir, e.packDir, e.mods, m -> options(a, f, e, m, covers))) card.addView(v);
            if (e.cheats > 0) {
                PUi.Setting r = new PUi.Setting(a, "", "Cheats", Feel.row(v -> open(e, true))).value(e.on > 0 ? e.on + " of " + e.cheats + " on" : e.cheats + ", none on").chevron(a);
                likeRows(a, r, "list");
                card.addView(r.view);
            }
        }
        if (!none.isEmpty()) {
            PUi.add(col, PUi.section(a, "No mods or cheats yet"), 18);
            LinearLayout card = PUi.add(col, PUi.listCard(a), 6);
            for (Entry e : none) card.addView(game(a, e, covers));
        }
    }

    private static TextView note(Context c, CharSequence s) {
        TextView t = PUi.small(c, s);
        t.setPadding(PUi.dp(c, 4), 0, PUi.dp(c, 4), 0);
        return t;
    }

    /** An install or a delete that runs: its line over the list */
    private static void working() {
        if (working == null) return;
        CharSequence[] w = ModsSection.working();
        working.setVisibility(w == null ? View.GONE : View.VISIBLE);
        if (w != null) working.setText(PUi.joined(w[0], w[1]));
    }

    /** A game's row: its cover, its name, what it has, and Add; a tap opens its Mods & Cheats */
    private static View game(Activity a, Entry e, Map<String, Bitmap> covers) {
        LinearLayout r = PUi.row(a);
        r.setTag(e.id);
        r.setMinimumHeight(PUi.dp(a, 64));
        r.setPadding(PUi.dp(a, 10), PUi.dp(a, 8), PUi.dp(a, 10), PUi.dp(a, 8));
        r.setBackground(ThemeParts.pressable(a, ThemeParts.Part.ROW, android.graphics.Color.TRANSPARENT, PUi.dp(a, 12), 0, 0));
        r.addView(cover(a, e, covers, 44));
        LinearLayout words = new LinearLayout(a);
        words.setOrientation(LinearLayout.VERTICAL);
        words.setPadding(PUi.dp(a, 14), 0, PUi.dp(a, 8), 0);
        TextView name = PUi.text(a, e.name, 16, R.color.bn_text, 700);
        name.setSingleLine(true);
        name.setEllipsize(TextUtils.TruncateAt.END);
        words.addView(name);
        CharSequence has = e.empty() ? "Nothing added" : PUi.joined(e.mods.isEmpty() ? null : e.mods.size() + (e.mods.size() == 1 ? " mod" : " mods"),
                e.cheats == 0 ? null : e.cheats + (e.cheats == 1 ? " cheat" : " cheats"));
        words.addView(PUi.small(a, has));
        r.addView(words, PUi.weight());
        Button add = PUi.button(a, "Add", PUi.Kind.TONAL, Feel.button(v -> { open(e, false); dev.peanuts.mods.CheatImportUi.add(a, e.id); }));
        add.setMinHeight(PUi.dp(a, 38));
        add.setMinimumHeight(PUi.dp(a, 38));
        add.setTextSize(14);
        add.setContentDescription("Add mods or cheats to " + e.name);
        r.addView(add, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, PUi.dp(a, 38)));
        android.widget.ImageView ch = new android.widget.ImageView(a);
        ch.setImageDrawable(PUi.icon(a, R.drawable.ic_chevron, R.color.bn_text_2));
        ch.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        LinearLayout.LayoutParams cl = new LinearLayout.LayoutParams(PUi.dp(a, 20), PUi.dp(a, 20));
        cl.leftMargin = PUi.dp(a, 8);
        r.addView(ch, cl);
        r.setClickable(true);
        r.setFocusable(true);
        r.setContentDescription(e.name + ". " + has);
        r.setOnClickListener(Feel.row(v -> open(e, e.mods.isEmpty() && e.cheats > 0)));
        return r;
    }

    private static TextView cover(Context c, Entry e, Map<String, Bitmap> covers, int sizeDp) {
        TextView t = PUi.tile(c, e.name, sizeDp);
        Bitmap b = covers.get(e.id.toUpperCase(Locale.ROOT));
        if (b != null) PUi.tileIcon(t, b);
        return t;
    }

    /** A row of PUi in the measures of the mods' rows (Ui.Setting's), with a Peanuts icon */
    private static void likeRows(Context c, PUi.Setting r, String icon) {
        TextView tile = (TextView) r.view.getChildAt(0);
        tile.setLayoutParams(new LinearLayout.LayoutParams(PUi.dp(c, 36), PUi.dp(c, 36)));
        Icons.tile(tile, icon);
        r.view.setMinimumHeight(PUi.dp(c, 52));
        ((LinearLayout) r.view.getChildAt(1)).setPadding(PUi.dp(c, 12), 0, PUi.dp(c, 8), 0);
        ((TextView) ((LinearLayout) r.view.getChildAt(1)).getChildAt(0)).setTextSize(15);
    }

    /** Whose a mod is whose game has no build yet, its row's words */
    private static String of(Stray s) { Entry e = s.game(); return e == null ? "Its game is not built yet" : "For " + e.name + ", which is not built yet"; }

    /** A mod without a game: what it is, Choose game, and the bin; one whose game has no build yet: whose it is, and the bin */
    private static View stray(Activity a, Stray s, Map<String, Bitmap> covers) {
        ModStore.Mod m = s.mod;
        PUi.Setting r = new PUi.Setting(a, "", m.name, null).value(s.waits ? of(s) : m.titleId == null ? ModsSection.what(m) : "Its game is not in your library");
        likeRows(a, r, m.hasCode() ? "build" : "mods");
        r.view.setClickable(false);
        r.view.setFocusable(false);
        boolean free = ModsSection.working() == null;
        Button choose = PUi.button(a, "Choose game", PUi.Kind.PRIMARY, Feel.button(v -> choose(a, m, s.games, null, covers)));
        choose.setMinHeight(PUi.dp(a, 38));
        choose.setMinimumHeight(PUi.dp(a, 38));
        choose.setTextSize(14);
        choose.setEnabled(free);
        choose.setContentDescription("Choose the game of " + m.name);
        if (!s.waits) r.view.addView(choose, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, PUi.dp(a, 38)));
        android.widget.ImageView bin = PUi.iconButton(a, R.drawable.pi_trash, "Delete " + m.name, PUi.Kind.QUIET, Feel.row(v -> delete(a, s.games.get(0), m)));
        android.graphics.drawable.Drawable trash = Icons.get(a, "trash", Icons.Ink.QUIET);
        if (trash != null) bin.setImageDrawable(trash);
        bin.setEnabled(free);
        bin.setAlpha(free ? 1f : 0.4f);
        r.view.addView(bin);
        return r.view;
    }

    // ---- What can be done with a mod ----

    /** A mod's ⋯: another game of its folder, when there is one, and delete */
    private static void options(Activity a, Found f, Entry e, ModStore.Mod m, Map<String, Bitmap> covers) {
        List<Entry> beside = f.beside(e);
        if (beside.size() < 2) { delete(a, e, m); return; }
        Sheet.Body box = new Sheet.Body(a);
        AlertDialog[] d = new AlertDialog[1];
        box.text("For " + e.name + ".");
        PUi.Setting move = new PUi.Setting(a, "", "Move to another game", Feel.row(v -> { d[0].dismiss(); choose(a, m, beside, e, covers); })).value("When it was added to the wrong one").chevron(a);
        Icons.tile((TextView) move.view.getChildAt(0), "swap-off");
        box.row(move.view);
        PUi.Setting bin = new PUi.Setting(a, "", "Delete", Feel.row(v -> { d[0].dismiss(); delete(a, e, m); })).value("The mod and its files, from this device").chevron(a);
        Icons.tile((TextView) bin.view.getChildAt(0), "trash");
        box.row(bin.view);
        d[0] = PUi.sheet(a, m.name, box).setNegativeButton("Close", null).create();
        Feel.dialog(d[0]);
        d[0].show();
    }

    private static void delete(Activity a, Entry e, ModStore.Mod m) { ModsSection.askDelete(a, e.id, e.name, e.gameDir, e.packDir, m); }

    /** Which game a mod is for: the games whose files share its folder. now: the game it has; null: none */
    private static void choose(Activity a, ModStore.Mod m, List<Entry> games, Entry now, Map<String, Bitmap> covers) {
        Sheet.Body box = new Sheet.Body(a);
        AlertDialog[] d = new AlertDialog[1];
        box.text("Only that game lists " + m.name + " and starts with it. Its files stay where they are.");
        for (Entry e : games) {
            if (e == now) continue;
            PUi.Setting r = new PUi.Setting(a, "", e.name, Feel.row(v -> { d[0].dismiss(); give(a, m, e); }));
            r.view.removeViewAt(0);
            r.view.addView(cover(a, e, covers, 40), 0);
            if (!e.built) r.value("Not built yet");
            box.row(r.view);
        }
        d[0] = PUi.sheet(a, "Which game is it for?", box).setNegativeButton("Cancel", null).create();
        Feel.dialog(d[0]);
        d[0].show();
    }

    private static void give(Activity a, ModStore.Mod m, Entry e) {
        if (ModsSection.working() != null) { Toasts.makeText(a, "Another mod is being installed or deleted. Try again when that has ended.", Toast.LENGTH_LONG).show(); return; }
        String was = m.titleId;
        if (m.hasCode() && ModsSection.building(was)) { Toasts.makeText(a, "Its game is being built with its mods now. Move " + m.name + " when the build has ended.", Toast.LENGTH_LONG).show(); return; }
        Context app = a.getApplicationContext();
        new Thread(() -> {
            String err = null;
            try {
                ModStore.setGame(ModRuntime.modsRoot(e.home), m.dir.getName(), e.id);
                if (m.hasCode() && was != null) ModsSection.sweepVariants(app, was, e.home);   // the builds with it of the game it leaves
            } catch (IOException | RuntimeException x) { err = String.valueOf(x.getMessage()); }
            String no = err;
            UI.post(() -> {
                if (no != null) { Feel.refused(a); Toasts.makeText(a, "Not changed: " + no, Toast.LENGTH_LONG).show(); return; }
                Toasts.makeText(a, m.name + " is for " + e.name + " now" + (!m.enabled ? ". It is off." : e.built ? ", and on from its next start." : ". Build the game to use it."), Toast.LENGTH_LONG).show();
                if (m.hasCode() && m.enabled && e.built && !a.isFinishing()) ModsSection.due(a, e.id, e.name, e.gameDir, e.packDir);   // its build with mods starts, as when it was added there
                load();
            });
        }, "peanuts-mod-game").start();
    }

    // ---- A game's page, and back ----

    private static ScrollView scroller() {
        for (Object p = col == null ? null : col.getParent(); p instanceof View; p = ((View) p).getParent()) if (p instanceof ScrollView) return (ScrollView) p;
        return null;
    }

    private static void open(Entry e, boolean cheats) {
        ScrollView sv = scroller();
        listY = sv == null ? 0 : sv.getScrollY();
        opened = e.id;
        CheatsPage.manage(owner, e.id, e.name, e.gameDir, e.packDir, cheats, ModManager::again);
        if (col != null) Motion.enterPage(col, 1);
    }

    /** CheatsPage's again: its page after a choice, scrolled and focused as it was; the list once it closed */
    private static void again() {
        if (owner == null || col == null) return;
        ScrollView sv = scroller();
        boolean pad = !col.isInTouchMode(), page = CheatsPage.managedIn(owner), fresh = drawn != null;   // fresh: the page opens over the list
        int y = sv == null ? 0 : sv.getScrollY(), at = pad && page && !fresh ? col.getFocusables(View.FOCUS_FORWARD).indexOf(col.findFocus()) : -1;
        draw();
        boolean start = CheatsPage.fromTop();
        int to = !page ? listY : start ? 0 : y;
        if (sv != null) { sv.scrollTo(0, to); sv.post(() -> sv.scrollTo(0, to)); }
        if (!page) { load(); if (sv != null) Motion.enterPage(col, 1); }
        if (pad) col.post(() -> {
            if (col == null) return;
            View f = null;
            if (!page && opened != null) f = col.findViewWithTag(opened);
            else {
                List<View> l = col.getFocusables(View.FOCUS_FORWARD);
                if (at >= 0 && at < l.size()) f = l.get(at);
                else if (!l.isEmpty()) f = l.get(0);
            }
            if (f != null) f.requestFocus();
        });
    }
}
