package dev.peanuts.ui;

import android.app.Activity;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewTreeObserver;
import android.view.animation.DecelerateInterpolator;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import dev.nxnative.android.R;

/**
 * GANUPI: the loading screen at the app's first start (owner 2026-12-21: "loading when the app opens, then the games load"): the logo, the app's name and
 * "Loading games…" over Home while it builds its shelf and the covers come in. It goes, fading, once Home has drawn and at least MIN_MS have passed (so it is
 * seen, not a flash), or after MAX_MS whatever Home is doing. Only the process's first Home shows it: Home made again (a fold, the theme) or reached from a
 * game does not. In the theme's own background and text colours, as the system's splash before it (res/values-v31/ganupi_splash.xml)
 */
public final class LoadingCover {
    private LoadingCover() {}

    /** Home's page builds (MainActivity) take every view over the background away but this one, while it shows */
    public static final String TAG = "ganupi-loading";
    static final long MIN_MS = 1400, MAX_MS = 6000, FADE_MS = 320;
    private static boolean shown;

    /** Puts the cover over frame (Home's root) when this is the process's first Home; games: how many games Home lists, for the line under the bar (-1: unknown) */
    public static void show(Activity a, FrameLayout frame, boolean firstCreate, int games) {
        if (shown || !firstCreate) return;
        shown = true;
        int bg = PUi.col(a, R.color.bn_bg), ink = PUi.col(a, R.color.bn_text);

        FrameLayout cover = new FrameLayout(a);
        cover.setBackgroundColor(bg);
        cover.setTag(TAG);
        cover.setClickable(true);   // Home under it takes no touch until it goes
        cover.setFocusable(true);
        LinearLayout col = new LinearLayout(a);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER_HORIZONTAL);

        ImageView logo = new ImageView(a);
        logo.setImageResource(R.drawable.ic_ganupi_logo);
        GradientDrawable round = new GradientDrawable();
        round.setCornerRadius(PUi.dp(a, 28));
        logo.setBackground(round);
        logo.setClipToOutline(true);
        int side = PUi.dp(a, 112);
        col.addView(logo, new LinearLayout.LayoutParams(side, side));

        TextView name = new TextView(a);
        name.setText("Ganupi Native");
        name.setTextColor(ink);
        name.setTextSize(24);
        name.setTypeface(android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL));
        LinearLayout.LayoutParams nl = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        nl.topMargin = PUi.dp(a, 20);
        col.addView(name, nl);

        ProgressBar bar = new ProgressBar(a, null, android.R.attr.progressBarStyleHorizontal);
        bar.setIndeterminate(true);
        bar.setIndeterminateTintList(android.content.res.ColorStateList.valueOf(PUi.col(a, R.color.bn_accent)));
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(PUi.dp(a, 220), PUi.dp(a, 6));
        bl.topMargin = PUi.dp(a, 28);
        col.addView(bar, bl);

        TextView line = new TextView(a);
        line.setText(games > 0 ? "Loading " + games + (games == 1 ? " game…" : " games…") : "Loading games…");
        line.setTextColor(ink);
        line.setAlpha(0.7f);
        line.setTextSize(14);
        LinearLayout.LayoutParams ll = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        ll.topMargin = PUi.dp(a, 12);
        col.addView(line, ll);

        cover.addView(col, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        frame.addView(cover, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        cover.setElevation(PUi.dp(a, 24));   // over Home's own raised parts (the dock, the clock)
        cover.requestFocus();

        // the logo breathes while it waits
        logo.setScaleX(0.92f); logo.setScaleY(0.92f); logo.setAlpha(0f);
        logo.animate().scaleX(1f).scaleY(1f).alpha(1f).setDuration(420).setInterpolator(new DecelerateInterpolator()).start();

        long start = android.os.SystemClock.uptimeMillis();
        Runnable go = new Runnable() {
            boolean done;
            @Override public void run() {
                if (done || cover.getParent() != frame) return;
                done = true;
                cover.animate().alpha(0f).setDuration(FADE_MS).withEndAction(() -> {
                    // after the frame, not in a layout or detach pass: Home's children are left as they are meanwhile
                    cover.post(() -> { if (cover.getParent() == frame) frame.removeView(cover); });
                }).start();
            }
        };
        cover.postDelayed(go, MAX_MS);
        // Home has drawn: go once MIN_MS have passed since the start
        frame.getViewTreeObserver().addOnDrawListener(new ViewTreeObserver.OnDrawListener() {
            boolean seen;
            @Override public void onDraw() {
                if (seen) return;
                seen = true;
                frame.post(() -> {
                    frame.getViewTreeObserver().removeOnDrawListener(this);
                    long left = MIN_MS - (android.os.SystemClock.uptimeMillis() - start);
                    cover.postDelayed(go, Math.max(0, left));
                });
            }
        });
        cover.setOnKeyListener((v, code, ev) -> code != android.view.KeyEvent.KEYCODE_BACK);   // keys wait for Home; Back still leaves
        cover.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        cover.setContentDescription("Loading games");
    }
}
