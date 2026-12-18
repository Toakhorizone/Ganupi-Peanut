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
import android.widget.TextView;

import dev.nxnative.android.R;

import java.util.ArrayList;
import java.util.List;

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
    private static Activity owner;
    private static int tab = ALL;
    private static String shown;

    /** The "Your games" row and its list, into Settings › Library's card */
    static void add(Activity a, LinearLayout card) {
        owner = a;
        shown = null;
        head = new PUi.Setting(a, "🎮", "Your games", null).value(summary(Library.games(a)));
        card.addView(head.view);
        list = new LinearLayout(a);
        list.setOrientation(LinearLayout.VERTICAL);
        card.addView(list, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        fill();
    }

    /** The games changed (a scan, a build): the list again, when it shows what changed */
    static void refresh() {
        if (list == null || owner == null || owner.isFinishing()) return;
        fill();
    }

    private static String summary(List<Library.GameItem> games) {
        if (games.isEmpty()) return "No games found yet. Add a game or a folder, then Rescan";
        int ready = count(games, Library.GameItem.READY), build = count(games, Library.GameItem.BUILD) + count(games, Library.GameItem.BUILDING);
        return games.size() + (games.size() == 1 ? " game" : " games") + " · " + ready + " ready · " + build + " to build";
    }

    private static int count(List<Library.GameItem> games, int kind) {
        int n = 0;
        for (Library.GameItem g : games) if (g.kind == kind) n++;
        return n;
    }

    private static void fill() {
        Activity a = owner;
        List<Library.GameItem> games = Library.games(a);
        StringBuilder sig = new StringBuilder().append(tab).append('|');
        for (Library.GameItem g : games) sig.append(g.id).append(g.state).append(g.icon != null).append(';');
        if (sig.toString().equals(shown)) return;   // nothing it shows changed: its focus and taps stay
        shown = sig.toString();
        if (head != null) head.value(summary(games));
        list.removeAllViews();
        if (games.isEmpty()) return;
        if (tab != ALL && count(games, tab) == 0 && !(tab == Library.GameItem.BUILD && count(games, Library.GameItem.BUILDING) > 0)) tab = ALL;

        LinearLayout tabs = PUi.row(a);
        tabs.setPadding(PUi.dp(a, 16), PUi.dp(a, 4), PUi.dp(a, 16), PUi.dp(a, 4));
        tabButton(tabs, "All " + games.size(), ALL);
        int build = count(games, Library.GameItem.BUILD) + count(games, Library.GameItem.BUILDING);
        if (build > 0) tabButton(tabs, "Build needed " + build, Library.GameItem.BUILD);
        int ready = count(games, Library.GameItem.READY);
        if (ready > 0) tabButton(tabs, "Ready " + ready, Library.GameItem.READY);
        int none = count(games, Library.GameItem.NO_PROFILE);
        if (none > 0) tabButton(tabs, a.getString(R.string.not_supported_yet) + " " + none, Library.GameItem.NO_PROFILE);
        HorizontalScrollView sc = new HorizontalScrollView(a);
        sc.setHorizontalScrollBarEnabled(false);
        sc.addView(tabs);
        list.addView(sc);

        List<Library.GameItem> rows = new ArrayList<>();
        for (Library.GameItem g : games)
            if (tab == ALL || g.kind == tab || tab == Library.GameItem.BUILD && g.kind == Library.GameItem.BUILDING) rows.add(g);
        for (Library.GameItem g : rows) list.addView(gameRow(a, g));
    }

    private static void tabButton(LinearLayout row, String words, int which) {
        Activity a = (Activity) row.getContext();
        Button b = PUi.button(a, words, which == tab ? PUi.Kind.TONAL : PUi.Kind.QUIET, v -> {
            if (tab == which) return;
            Haptics.play(v, Haptics.Word.CLICK);
            tab = which;
            fill();
        });
        LinearLayout.LayoutParams lp = PUi.wrap();
        if (row.getChildCount() > 0) lp.leftMargin = PUi.dp(a, 6);
        row.addView(b, lp);
    }

    /** One game: its cover (or its first letter), its name and state, its button and ⋯ */
    private static View gameRow(Activity a, Library.GameItem g) {
        LinearLayout r = PUi.row(a);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setMinimumHeight(PUi.dp(a, 72));
        r.setPadding(PUi.dp(a, 16), PUi.dp(a, 8), PUi.dp(a, 12), PUi.dp(a, 8));

        int size = PUi.dp(a, 52);
        FrameLayout cover = new FrameLayout(a);
        cover.setBackground(PUi.round(PUi.col(a, R.color.bn_banana), PUi.dp(a, 12), 0, 0));
        cover.setClipToOutline(true);
        if (g.icon != null) {
            ImageView i = new ImageView(a);
            i.setImageBitmap(g.icon);
            i.setScaleType(ImageView.ScaleType.CENTER_CROP);
            cover.addView(i, new FrameLayout.LayoutParams(size, size));
        } else {
            TextView l = PUi.text(a, g.name.isEmpty() ? "?" : g.name.substring(0, 1).toUpperCase(java.util.Locale.ROOT), 22, R.color.bn_on_banana, 900);
            l.setGravity(Gravity.CENTER);
            cover.addView(l, new FrameLayout.LayoutParams(size, size));
        }
        cover.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        r.addView(cover, new LinearLayout.LayoutParams(size, size));

        LinearLayout words = new LinearLayout(a);
        words.setOrientation(LinearLayout.VERTICAL);
        TextView name = PUi.text(a, g.name, 16, R.color.bn_text, 700);
        name.setSingleLine(true);
        name.setEllipsize(TextUtils.TruncateAt.END);
        words.addView(name);
        int stateColor = g.kind == Library.GameItem.READY ? R.color.bn_leaf : g.kind == Library.GameItem.NO_PROFILE ? R.color.bn_danger : R.color.bn_accent;
        words.addView(PUi.text(a, g.state, 13, stateColor, 600));
        LinearLayout.LayoutParams wl = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        wl.leftMargin = PUi.dp(a, 14);
        r.addView(words, wl);

        if (g.kind == Library.GameItem.READY || g.kind == Library.GameItem.BUILD || g.kind == Library.GameItem.BUILDING) {
            String w = g.kind == Library.GameItem.READY ? "Play" : g.kind == Library.GameItem.BUILDING ? "Progress" : "Build native";
            Button main = PUi.button(a, w, g.kind == Library.GameItem.BUILD ? PUi.Kind.PRIMARY : PUi.Kind.TONAL,
                    v -> { Haptics.play(v, Haptics.Word.CLICK); Library.primary(a, g.id); });
            main.setContentDescription(w + ", " + g.name);
            r.addView(main, PUi.wrap());
        }
        Button more = PUi.button(a, "⋯", PUi.Kind.QUIET, v -> { Haptics.play(v, Haptics.Word.TICK); Library.more(a, g.id); });
        more.setContentDescription("More for " + g.name + ": manage or remove");
        LinearLayout.LayoutParams ml = PUi.wrap();
        ml.leftMargin = PUi.dp(a, 4);
        r.addView(more, ml);

        View line = new View(a);
        line.setBackgroundColor(PUi.col(a, R.color.bn_card_stroke));
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.addView(line, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, PUi.dp(a, 1))));
        box.addView(r);
        return box;
    }
}
