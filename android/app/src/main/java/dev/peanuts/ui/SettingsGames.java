package dev.peanuts.ui;

import android.app.Activity;
import android.graphics.Color;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import dev.nxnative.android.R;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * GANUPI: Settings › Library's game list. Home is only for picking a game to play (the games ready to play); every game of the library is listed here,
 * one under the other, each with its button: Build native (the game's page, where the build starts), Play when it is ready, and ⋯ for its Manage
 * (Remove from list) or its page. Tabs over the list keep one state (All, Build needed, Ready, Not supported yet).
 * The list sits under the "Your games" row (Settings carries views that follow a row with it: SettingsPage.collect), so it lands in the Games group
 * (SettingsSections). Library.games gives the games; Library's render calls {@link #refresh} so the list follows the scan and the builds.
 */
final class SettingsGames {
    private SettingsGames() {}

    private static final int ALL = -1;
    private static LinearLayout list;
    private static PUi.Setting head;
    private static Button rescan;   // GANUPI: Rescan beside "Your games" (Settings › Library's Rescan, without going there)
    private static Activity owner;
    private static int tab = ALL;
    private static boolean queue;   // GANUPI: the card shows the build queue (BuildsPage's Now and History) instead of the games
    private static String shown;
    /** GANUPI: the rows of games being built, by title ID (upper case): their bar and words, updated in place by {@link #progress} without drawing the list again */
    private static final Map<String, Live> live = new HashMap<>();

    private static final class Live {
        final TextView state, pct; final ProgressBar bar;
        Live(TextView state, TextView pct, ProgressBar bar) { this.state = state; this.pct = pct; this.bar = bar; }
    }

    /** The "Your games" row and its list, into Settings › Library's card */
    static void add(Activity a, LinearLayout card) {
        owner = a;
        shown = null;
        head = new PUi.Setting(a, "🎮", "Your games", null).value(summary(Library.games(a)));
        // GANUPI: Rescan here too (owner 2026-12-21: no trip to Settings › Library for it): the folders read again, the list follows when the scan ends
        rescan = PUi.button(a, "Rescan", PUi.Kind.TONAL, Haptics.on(Haptics.Word.CLICK, v -> { Library.rescan(a); rescanShown(); }));
        rescan.setContentDescription("Rescan the game folders");
        LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        rl.gravity = Gravity.CENTER_VERTICAL;
        rl.leftMargin = PUi.dp(a, 12);
        head.view.addView(rescan, rl);
        rescanShown();
        card.addView(head.view);
        list = new LinearLayout(a);
        list.setOrientation(LinearLayout.VERTICAL);
        list.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {   // the rows are made when the section comes on screen, not each time Settings opens (its sections are laid out all at once)
            @Override public void onViewAttachedToWindow(View v) {   // just before the frame that shows it: Settings puts every row in the window first and then takes the sections apart (43 ms for rows nobody saw)
                android.view.ViewTreeObserver o = v.getViewTreeObserver();
                o.addOnPreDrawListener(new android.view.ViewTreeObserver.OnPreDrawListener() {
                    @Override public boolean onPreDraw() {
                        android.view.ViewTreeObserver now = o.isAlive() ? o : v.getViewTreeObserver();
                        now.removeOnPreDrawListener(this);
                        if (v != list || !v.isAttachedToWindow()) return true;
                        int had = list.getChildCount();
                        fill();
                        return had > 0;   // rows made now: this frame is drawn after they are laid out
                    }
                });
            }
            @Override public void onViewDetachedFromWindow(View v) {}
        });
        card.addView(list, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
    }

    /** The games changed (a scan, a build): the list again, when it shows what changed */
    static void refresh() {
        if (list == null || owner == null || owner.isFinishing()) return;
        rescanShown();
        fill();
    }

    /** GANUPI: Rescan says "Scanning…" and waits while the folders are read */
    private static void rescanShown() {
        if (rescan == null) return;
        boolean busy = Library.scanning();
        rescan.setEnabled(!busy);
        rescan.setText(busy ? "Scanning…" : "Rescan");
        rescan.setAlpha(busy ? 0.6f : 1f);
    }

    private static CharSequence summary(List<Library.GameItem> games) {
        if (games.isEmpty()) return "No games found yet. Add a game or a folder, then Rescan";
        int ready = count(games, Library.GameItem.READY), build = count(games, Library.GameItem.BUILD) + count(games, Library.GameItem.BUILDING);
        return PUi.joined(games.size() + (games.size() == 1 ? " game" : " games"), ready + " ready", build + " to build");
    }

    private static int count(List<Library.GameItem> games, int kind) {
        int n = 0;
        for (Library.GameItem g : games) if (g.kind == kind) n++;
        return n;
    }

    /** GANUPI: whether the list has a 32-bit game, which never runs here: its tab then does not say "Yet" */
    private static boolean never(List<Library.GameItem> games) {
        for (Library.GameItem g : games) if (g.state.equals(dev.nxnative.android.Bits32.STATE)) return true;
        return false;
    }

    private static void fill() {
        Activity a = owner;
        List<Library.GameItem> games = Library.games(a);
        if (!list.isAttachedToWindow()) {   // another section or Home shows: made when it comes on screen
            if (head != null) head.value(summary(games));
            return;
        }
        StringBuilder sig = new StringBuilder().append(tab).append('|');
        for (Library.GameItem g : games) sig.append(g.id).append(g.state).append(g.step).append(g.icon != null).append(';');   // not the percent: progress() moves the bar
        int building = count(games, Library.GameItem.BUILDING);
        if (queue) { sig.setLength(0); sig.append("Q|").append(building > 0); }   // the queue follows itself (BuildsPage's observer)
        if (sig.toString().equals(shown)) { if (head != null) head.value(summary(games)); return; }   // nothing it shows changed: its focus and taps stay
        shown = sig.toString();
        if (head != null) head.value(summary(games));
        list.removeAllViews();
        live.clear();
        LinearLayout modes = PUi.row(a);   // GANUPI: Games or Queue, over the list
        modes.setPadding(PUi.dp(a, 16), PUi.dp(a, 2), PUi.dp(a, 16), PUi.dp(a, 10));
        modeButton(modes, "Games", false);
        modeButton(modes, building > 0 ? "Queue " + building : "Queue", true);
        list.addView(modes);
        if (queue) {
            LinearLayout q = new LinearLayout(a);
            q.setOrientation(LinearLayout.VERTICAL);
            q.setPadding(PUi.dp(a, 4), 0, PUi.dp(a, 4), PUi.dp(a, 4));
            list.addView(q, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
            BuildsPage.embed(a, q);
            return;
        }
        BuildsPage.unembed();
        if (games.isEmpty()) return;
        if (tab != ALL && count(games, tab) == 0 && !(tab == Library.GameItem.BUILD && count(games, Library.GameItem.BUILDING) > 0)) tab = ALL;

        int build = count(games, Library.GameItem.BUILD) + count(games, Library.GameItem.BUILDING);
        int ready = count(games, Library.GameItem.READY);
        int none = count(games, Library.GameItem.NO_PROFILE);
        int kinds = (build > 0 ? 1 : 0) + (ready > 0 ? 1 : 0) + (none > 0 ? 1 : 0);
        if (kinds > 1) {   // one state for every game: no tabs, the list says it
            LinearLayout tabs = PUi.row(a);
            tabs.setPadding(PUi.dp(a, 16), PUi.dp(a, 2), PUi.dp(a, 16), PUi.dp(a, 8));
            tabButton(tabs, "All " + games.size(), ALL);
            if (build > 0) tabButton(tabs, "Build needed " + build, Library.GameItem.BUILD);
            if (ready > 0) tabButton(tabs, "Ready " + ready, Library.GameItem.READY);
            if (none > 0) tabButton(tabs, (never(games) ? "Not Supported" : a.getString(R.string.not_supported_yet)) + " " + none, Library.GameItem.NO_PROFILE);
            HorizontalScrollView sc = new HorizontalScrollView(a);
            sc.setHorizontalScrollBarEnabled(false);
            sc.addView(tabs);
            list.addView(sc);
        } else tab = ALL;

        List<Library.GameItem> rows = new ArrayList<>();
        for (Library.GameItem g : games)
            if (tab == ALL || g.kind == tab || tab == Library.GameItem.BUILD && g.kind == Library.GameItem.BUILDING) rows.add(g);
        java.util.function.BiFunction<String, Boolean, String> where = dev.nxnative.android.BuildSize.places(a);   // upstream's list read once, not twice a row
        for (Library.GameItem g : rows) list.addView(gameRow(a, g, where));
    }

    /**
     * GANUPI: the build of titleId moved on (Library's build listener, on the main thread): its row's step, bar and percent change in place, so the list can be
     * watched while it builds. A row not shown yet (the build just started, or the list was made before it) gets the list drawn again
     */
    static void progress(String titleId, CharSequence step, int percent, String detail, boolean failed) {
        if (list == null || owner == null || owner.isFinishing() || titleId == null) return;
        Live l = live.get(titleId.toUpperCase(Locale.ROOT));
        if (!list.isAttachedToWindow()) return;   // fill() reads where the build is once the list shows
        if (l == null || !l.bar.isAttachedToWindow()) { shown = null; fill(); return; }
        String d = detail == null ? "" : detail.trim();
        l.state.setText(failed ? "Build stopped" : d.isEmpty() ? step : PUi.joined(step, d));
        l.state.setTextColor(PUi.col(owner, failed ? R.color.bn_danger : R.color.bn_accent));
        if (l.pct != null) l.pct.setText(failed ? "" : percent + " %");
        l.bar.setVisibility(failed ? View.GONE : View.VISIBLE);
        l.bar.setProgress(Math.max(0, Math.min(100, percent)));
    }

    /** GANUPI: Games or Queue, a segmented pair over the card's list */
    private static void modeButton(LinearLayout row, String words, boolean q) {
        Activity a = (Activity) row.getContext();
        boolean on = q == queue;
        TextView t = PUi.text(a, words, 14, on ? R.color.bn_text : R.color.bn_text_2, on ? 700 : 600);
        t.setGravity(Gravity.CENTER);
        t.setPadding(PUi.dp(a, 18), 0, PUi.dp(a, 18), 0);
        t.setMinHeight(PUi.dp(a, 36));
        t.setBackground(PUi.ripple(a, PUi.round(on ? PUi.col(a, R.color.bn_tint) : Color.TRANSPARENT, PUi.dp(a, 10), on ? PUi.col(a, R.color.bn_card_stroke) : 0, on ? PUi.dp(a, 1) : 0)));
        t.setClickable(true);
        t.setFocusable(true);
        t.setSelected(on);
        t.setContentDescription(words + (on ? ", selected" : ""));
        t.setOnClickListener(v -> {
            if (queue == q) return;
            Haptics.play(v, Haptics.Word.CLICK);
            queue = q;
            shown = null;
            boolean had = v.isFocused();
            fill();
            if (had) focus("mode:" + q);
        });
        t.setTag("mode:" + q);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, PUi.dp(a, 36));
        if (row.getChildCount() > 0) lp.leftMargin = PUi.dp(a, 6);
        row.addView(t, lp);
    }

    /** GANUPI: the list is made again at every choice over it: the controller's focus stays on the button just pressed, it went to the page's first row */
    private static void focus(String tag) {
        View v = list == null ? null : list.findViewWithTag(tag);
        if (v != null) v.requestFocus();
    }

    private static void tabButton(LinearLayout row, String words, int which) {
        Activity a = (Activity) row.getContext();
        boolean on = which == tab;
        TextView t = PUi.text(a, words, 13, on ? R.color.bn_on_banana : R.color.bn_text_2, on ? 700 : 600);
        t.setGravity(Gravity.CENTER);
        t.setPadding(PUi.dp(a, 14), 0, PUi.dp(a, 14), 0);
        t.setMinHeight(PUi.dp(a, 32));
        t.setBackground(PUi.round(PUi.col(a, on ? R.color.bn_banana : R.color.bn_tint), PUi.dp(a, 999), 0, 0));
        t.setClickable(true);
        t.setFocusable(true);
        t.setOnClickListener(v -> {
            if (tab == which) return;
            Haptics.play(v, Haptics.Word.CLICK);
            tab = which;
            boolean had = v.isFocused();
            fill();
            if (had) focus("tab:" + which);
        });
        t.setTag("tab:" + which);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, PUi.dp(a, 32));
        if (row.getChildCount() > 0) lp.leftMargin = PUi.dp(a, 8);
        row.addView(t, lp);
    }

    /** One game, light: a small soft tile (its cover or first letter), its name, a dot and its state, a compact button and a borderless ⋯ */
    private static View gameRow(Activity a, Library.GameItem g, java.util.function.BiFunction<String, Boolean, String> where) {
        LinearLayout r = PUi.row(a);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setMinimumHeight(PUi.dp(a, 64));
        r.setPadding(PUi.dp(a, 16), PUi.dp(a, 6), PUi.dp(a, 8), PUi.dp(a, 6));

        int size = PUi.dp(a, 44);
        FrameLayout cover = new FrameLayout(a);
        cover.setBackground(PUi.round(PUi.col(a, R.color.bn_tint), PUi.dp(a, 12), 0, 0));
        cover.setClipToOutline(true);
        if (g.icon != null) {
            ImageView i = new ImageView(a);
            i.setImageBitmap(g.icon);
            i.setScaleType(ImageView.ScaleType.CENTER_CROP);
            cover.addView(i, new FrameLayout.LayoutParams(size, size));
        } else {
            TextView l = PUi.text(a, g.name.isEmpty() ? "?" : g.name.substring(0, 1).toUpperCase(java.util.Locale.ROOT), 18, R.color.bn_accent, 800);
            l.setGravity(Gravity.CENTER);
            cover.addView(l, new FrameLayout.LayoutParams(size, size));
        }
        cover.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        r.addView(cover, new LinearLayout.LayoutParams(size, size));

        LinearLayout words = new LinearLayout(a);
        words.setOrientation(LinearLayout.VERTICAL);
        TextView name = PUi.text(a, g.name, 15, R.color.bn_text, 700);
        name.setSingleLine(true);
        name.setEllipsize(TextUtils.TruncateAt.END);
        words.addView(name);
        LinearLayout state = PUi.row(a);
        state.setGravity(Gravity.CENTER_VERTICAL);
        int dotColor = g.kind == Library.GameItem.READY ? R.color.bn_leaf : g.kind == Library.GameItem.NO_PROFILE ? R.color.bn_danger : R.color.bn_banana;
        View dot = new View(a);
        dot.setBackground(PUi.round(PUi.col(a, dotColor), PUi.dp(a, 999), 0, 0));
        int ds = PUi.dp(a, 7);
        LinearLayout.LayoutParams dl = new LinearLayout.LayoutParams(ds, ds);
        dl.rightMargin = PUi.dp(a, 6);
        state.addView(dot, dl);
        boolean now = g.kind == Library.GameItem.BUILDING && g.percent >= 0;   // GANUPI: the build running now shows its step, a bar and its percent
        TextView stateWords = PUi.text(a, now && !g.step.isEmpty() ? g.step : g.state, 12, now ? (g.failed ? R.color.bn_danger : R.color.bn_accent) : R.color.bn_text_2, 600);
        stateWords.setSingleLine(true);
        stateWords.setEllipsize(TextUtils.TruncateAt.END);
        state.addView(stateWords, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));
        if (g.kind != Library.GameItem.BUILDING) {   // GANUPI: the sizes after its state (Ready, Build 199 MB, Game 6.8 GB): Build is what Delete frees
            String[] sizes = new String[2];
            Runnable show = () -> {
                stateWords.setText(PUi.joined(g.state, sizes[0] == null ? null : "Build " + sizes[0], sizes[1] == null ? null : "Game " + sizes[1]));
            };
            if (g.kind == Library.GameItem.READY) dev.nxnative.android.BuildSize.of(g.id, where.apply(g.id, true), b -> { sizes[0] = dev.nxnative.android.BuildSize.words(b); show.run(); });
            dev.nxnative.android.BuildSize.game(where.apply(g.id, false), b -> { sizes[1] = dev.nxnative.android.BuildSize.words(b); show.run(); });
        }
        TextView pct = null;
        if (now) {
            pct = PUi.text(a, g.failed ? "" : g.percent + " %", 12, R.color.bn_text_2, 700);
            LinearLayout.LayoutParams pl = PUi.wrap();
            pl.leftMargin = PUi.dp(a, 8);
            state.addView(pct, pl);
        }
        LinearLayout.LayoutParams sl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        sl.topMargin = PUi.dp(a, 2);
        words.addView(state, sl);
        if (now) {
            ProgressBar bar = Strip.card(a);
            bar.setMax(100);
            bar.setProgress(Math.max(0, Math.min(100, g.percent)));
            bar.setVisibility(g.failed ? View.GONE : View.VISIBLE);
            LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, PUi.dp(a, 6));
            bl.topMargin = PUi.dp(a, 6);
            words.addView(bar, bl);
            live.put(g.id.toUpperCase(Locale.ROOT), new Live(stateWords, pct, bar));
        }
        LinearLayout.LayoutParams wl = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        wl.leftMargin = PUi.dp(a, 14);
        wl.rightMargin = PUi.dp(a, 8);
        r.addView(words, wl);

        if (g.kind == Library.GameItem.READY || g.kind == Library.GameItem.BUILD || g.kind == Library.GameItem.BUILDING) {
            String w = g.kind == Library.GameItem.READY ? "Play" : g.kind == Library.GameItem.BUILDING ? "Progress" : "Build native";
            Button main = PUi.button(a, w, g.kind == Library.GameItem.BUILD ? PUi.Kind.PRIMARY : PUi.Kind.TONAL,
                    v -> { Haptics.play(v, Haptics.Word.CLICK); if (g.kind == Library.GameItem.BUILDING) { queue = true; shown = null; fill(); } else Library.primary(a, g.id); });   // GANUPI: Progress: the card's Queue
            main.setTextSize(14);
            main.setMinHeight(PUi.dp(a, 36));
            main.setMinimumHeight(PUi.dp(a, 36));
            main.setPadding(PUi.dp(a, 16), 0, PUi.dp(a, 16), 0);
            main.setContentDescription(w + ", " + g.name);
            r.addView(main, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, PUi.dp(a, 36)));
        }
        if (g.kind == Library.GameItem.READY) {   // GANUPI: Delete: the game off Home with its build, its game file and saves kept (asks first)
            ImageView bin = PUi.iconButton(a, R.drawable.pi_trash, "Delete " + g.name, PUi.Kind.QUIET, v -> { Haptics.play(v, Haptics.Word.TICK); dev.nxnative.android.GamePagePort.delete(a, g.id); });
            LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(PUi.dp(a, 40), PUi.dp(a, 40));
            bl.leftMargin = PUi.dp(a, 4);
            android.graphics.drawable.Drawable trash = Icons.get(a, "trash", Icons.Ink.QUIET);   // the Peanuts bin in its theme's colours (the drawable's ink is a theme attribute)
            if (trash != null) bin.setImageDrawable(trash);
            r.addView(bin, bl);
        }
        // GANUPI: no ⋯: a game's page opens from Home (owner 2026-12-21)

        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        View line = new View(a);   // a hairline under the text, not under the tile: the list reads as one card
        line.setBackgroundColor(PUi.col(a, R.color.bn_card_stroke));
        LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, PUi.dp(a, 0.75f)));
        ll.leftMargin = PUi.dp(a, 74);
        ll.rightMargin = PUi.dp(a, 16);
        box.addView(line, ll);
        box.addView(r);
        return box;
    }
}
