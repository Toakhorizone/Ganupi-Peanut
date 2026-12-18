package dev.peanuts.ui;

import android.app.Activity;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import dev.nxnative.android.R;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Home's Console view (HomeViews.CONSOLE), the parts around Row's strip that Library.shelf adds: a status line over it (the time, the date and the
 * battery, as a console's home shows them). GANUPI: its dock of round buttons (Add game, Add folder, Rescan, GPU driver, Builds, Themes, Settings) is the Library page's (Library.libraryBar).
 * Every colour is the theme's (R.color.bn_*), so each theme dresses it, Slate and Chalk being made for it. The buttons are focus stops: a controller
 * goes down from the strip into the dock and along it with left and right.
 */
final class ConsoleHome {
    private ConsoleHome() {}

    /** A round button's circle and its icon, in dp */
    static final int BUTTON = 56, ICON = 28;
    /** How often the status line reads the clock and the battery again while it shows, in ms */
    private static final long TICK_MS = 20_000;

    // ---- The status line ----

    /** The time large at the left with the date under it; the battery's percent at the right. It keeps itself current while it is on screen */
    static View statusLine(Activity a) {
        LinearLayout line = PUi.row(a);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(PUi.dp(a, 2), 0, PUi.dp(a, 2), 0);

        LinearLayout when = new LinearLayout(a);
        when.setOrientation(LinearLayout.VERTICAL);
        TextView time = PUi.text(a, "", 26, R.color.bn_text, 800);
        time.setIncludeFontPadding(false);
        TextView date = PUi.text(a, "", 13, R.color.bn_text_2, 500);
        when.addView(time, PUi.wrap());
        when.addView(date, PUi.wrap());
        line.addView(when, PUi.wrap());
        line.addView(PUi.spacer(a));

        LinearLayout power = PUi.row(a);
        power.setGravity(Gravity.CENTER_VERTICAL);
        power.setPadding(PUi.dp(a, 12), PUi.dp(a, 6), PUi.dp(a, 12), PUi.dp(a, 6));
        power.setBackground(ThemeParts.surface(a, ThemeParts.Part.PILL, PUi.col(a, R.color.bn_tint), PUi.dp(a, 999), 0, 0));
        Drawable bi = Icons.get(a, "battery", Icons.Ink.NORMAL);
        if (bi != null) {
            ImageView i = new ImageView(a);
            i.setImageDrawable(bi);
            i.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            LinearLayout.LayoutParams il = new LinearLayout.LayoutParams(PUi.dp(a, 20), PUi.dp(a, 20));
            il.rightMargin = PUi.dp(a, 6);
            power.addView(i, il);
        }
        TextView pct = PUi.text(a, "", 14, R.color.bn_text, 700);
        power.addView(pct, PUi.wrap());
        line.addView(power, PUi.wrap());

        Handler ui = new Handler(Looper.getMainLooper());
        Runnable[] tick = new Runnable[1];
        tick[0] = () -> {
            fill(a, time, date, pct);
            if (line.isAttachedToWindow()) ui.postDelayed(tick[0], TICK_MS);
        };
        line.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View v) { ui.removeCallbacks(tick[0]); tick[0].run(); }
            @Override public void onViewDetachedFromWindow(View v) { ui.removeCallbacks(tick[0]); }
        });
        fill(a, time, date, pct);
        return line;
    }

    private static void fill(Activity a, TextView time, TextView date, TextView pct) {
        Date now = new Date();
        time.setText(android.text.format.DateFormat.getTimeFormat(a).format(now));   // 24 or 12 hours, as the phone is set
        date.setText(new SimpleDateFormat("EEEE, d MMMM", Locale.getDefault()).format(now));
        int[] b = battery(a);
        pct.setText(b[0] < 0 ? "–" : b[0] + "%" + (b[1] == 1 ? " ⚡" : ""));
        ((View) pct.getParent()).setContentDescription(b[0] < 0 ? "Battery" : "Battery " + b[0] + " percent" + (b[1] == 1 ? ", charging" : ""));
    }

    /** {percent or -1, 1 while charging}: the sticky battery broadcast, read without a receiver */
    static int[] battery(Activity a) {
        Intent i;
        try { i = a.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED)); } catch (RuntimeException e) { i = null; }
        if (i == null) return new int[] {-1, 0};
        int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, -1);
        int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
        boolean charging = status == BatteryManager.BATTERY_STATUS_CHARGING || status == BatteryManager.BATTERY_STATUS_FULL;
        return new int[] {percent(level, scale), charging ? 1 : 0};
    }

    /** The battery's percent from its level and scale, -1 when either is not known */
    static int percent(int level, int scale) {
        if (level < 0 || scale <= 0) return -1;
        return Math.max(0, Math.min(100, Math.round(level * 100f / scale)));
    }

    // ---- The dock ----

    /** GANUPI: the Library page's round buttons in a row in the middle (Library.libraryBar): Add game, Add folder, Rescan, GPU driver, Builds, Themes, Settings */
    static LinearLayout dock(Activity a) {
        LinearLayout row = PUi.row(a);
        row.setGravity(Gravity.CENTER);
        row.setClipChildren(false);
        row.setClipToPadding(false);
        row.setPadding(0, PUi.dp(a, 6), 0, PUi.dp(a, 2));
        button(row, "add", "Add game", () -> { if (a instanceof dev.nxnative.android.MainActivity) ((dev.nxnative.android.MainActivity) a).addGame(); });
        button(row, "folder", "Add folder", () -> LibraryFolders.addSheet(a));
        button(row, "search", "Rescan", () -> Library.rescan(a));
        button(row, "driver", "GPU driver", () -> DriverActivity.open(a));
        button(row, "build", "Builds", () -> BuildsPage.open(a, null));
        button(row, "prism", "Themes", () -> ThemePage.open(a));
        button(row, "settings", "Settings", BottomScreen::toSettings);
        return row;
    }

    /** One round button: a circle in the card's colour with the theme's icon in it, its word under it; the circle is the focus stop */
    private static void button(LinearLayout row, String icon, String word, Runnable go) {
        Activity a = (Activity) row.getContext();
        LinearLayout col = new LinearLayout(a);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER_HORIZONTAL);
        col.setClipChildren(false);

        FrameLayout circle = new FrameLayout(a);
        GradientDrawable fill = new GradientDrawable();
        fill.setShape(GradientDrawable.OVAL);
        fill.setColor(PUi.col(a, R.color.bn_card));
        fill.setStroke(Math.max(1, PUi.dp(a, 1)), PUi.col(a, R.color.bn_card_stroke));
        circle.setBackground(fill);
        circle.setElevation(PUi.dp(a, 2));
        circle.setFocusable(true);
        circle.setClickable(true);
        circle.setContentDescription(word);
        circle.setOnClickListener(v -> { Haptics.play(v, Haptics.Word.CLICK); go.run(); });
        Drawable d = Icons.get(a, icon, Icons.Ink.NORMAL);
        if (d != null) {
            ImageView i = new ImageView(a);
            i.setImageDrawable(d);
            i.setScaleType(ImageView.ScaleType.FIT_CENTER);
            i.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            circle.addView(i, new FrameLayout.LayoutParams(PUi.dp(a, ICON), PUi.dp(a, ICON), Gravity.CENTER));
        } else {
            TextView t = PUi.text(a, word.substring(0, 1), 20, R.color.bn_text, 800);
            t.setGravity(Gravity.CENTER);
            circle.addView(t, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        col.addView(circle, new LinearLayout.LayoutParams(PUi.dp(a, BUTTON), PUi.dp(a, BUTTON)));

        TextView label = PUi.text(a, word, 12, R.color.bn_text_2, 600);
        label.setSingleLine(true);
        label.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        LinearLayout.LayoutParams ll = PUi.wrap();
        ll.topMargin = PUi.dp(a, 6);
        col.addView(label, ll);

        LinearLayout.LayoutParams cl = PUi.wrap();
        cl.leftMargin = cl.rightMargin = PUi.dp(a, 14);
        row.addView(col, cl);
    }
}
