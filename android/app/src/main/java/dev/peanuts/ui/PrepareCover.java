package dev.peanuts.ui;

import dev.nxnative.android.BananaBackgroundView;
import dev.nxnative.android.R;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Outline;
import android.view.Gravity;
import android.view.View;
import android.view.ViewOutlineProvider;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;

/**
 * The screen over the game while its shaders are prepared before it starts (GameActivity.prewarmTick: the startup prewarm's pipelines, then the shader
 * parts of the game's programs, vka_pso.c pp_prepare; minutes for a large game, once per GPU driver). The home screen's drifting background, the game's
 * cover with a peanut that cracks open as the count goes up, the game's name, the app's progress strip with the count, and a line saying it happens once.
 */
public final class PrepareCover extends FrameLayout {
    private final ProgressBar bar;
    private final TextView count;
    private final BananaBackgroundView back;

    private boolean skipped, closed;

    /** GANUPI: the room under the name (the bar, the percent and Cancel), the same on the start screen (StartCover), so neither moves the cover */
    static final int LOWER_DP = 150;   // GANUPI: 128 + the line that says it is the first start only

    /** driver: the GPU driver's name as the settings show it, null for the system's; playAnyway: the step stops and the game starts; close: the game is left */
    public PrepareCover(Activity a, String titleId, String name, String driver, Runnable playAnyway, Runnable close) {   // GANUPI: playAnyway is not offered
        super(a);
        setClickable(true);   // nothing under it takes a touch
        setBackgroundColor(PUi.col(a, R.color.bn_bg));
        back = new BananaBackgroundView(a);
        addView(back, new LayoutParams(-1, -1));
        back.setRunning(true);

        LinearLayout col = new LinearLayout(a);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER_HORIZONTAL);
        int pad = PUi.dp(a, 24);
        col.setPadding(pad, pad, pad, pad);

        // The cover, the peanut over its lower right corner (alone and larger when the game has no cover yet)
        Bitmap icon = cover(a, titleId);
        int side = PUi.dp(a, 176);   // GANUPI: the cover alone, or the theme's controller; no peanut
        FrameLayout art = new FrameLayout(a);
        if (icon != null) {
            ImageView img = new ImageView(a);
            img.setImageBitmap(icon);
            img.setScaleType(ImageView.ScaleType.CENTER_CROP);
            final float r = PUi.dp(a, 18);
            img.setOutlineProvider(new ViewOutlineProvider() { @Override public void getOutline(View v, Outline o) { o.setRoundRect(0, 0, v.getWidth(), v.getHeight(), r); } });
            img.setClipToOutline(true);
            img.setElevation(PUi.dp(a, 6));
            art.addView(img, new LayoutParams(side, side));
        } else {
            ImageView logo = new ImageView(a);
            logo.setImageDrawable(Icons.get(a, "controller", Icons.Ink.NORMAL));
            logo.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            art.addView(logo, new LayoutParams(PUi.dp(a, 140), PUi.dp(a, 140)));
        }
        col.addView(art, new LinearLayout.LayoutParams(-2, -2));

        boolean named = name != null && !name.trim().isEmpty();
        if (named) {   // GANUPI: the game's name under its cover, room above and below it
            TextView title = PUi.text(a, name.trim(), 20, R.color.bn_text, 700);
            title.setGravity(Gravity.CENTER);
            title.setMaxLines(2);
            title.setEllipsize(android.text.TextUtils.TruncateAt.END);
            LinearLayout.LayoutParams tp = new LinearLayout.LayoutParams(PUi.dp(a, 520), -2);
            tp.topMargin = PUi.dp(a, 24);
            col.addView(title, tp);
        }
        bar = Strip.of(a, PUi.col(a, R.color.bn_card_stroke), false);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(PUi.dp(a, 340), -2);
        bp.topMargin = PUi.dp(a, named ? 22 : 16);
        LinearLayout lower = new LinearLayout(a);
        lower.setOrientation(LinearLayout.VERTICAL);
        lower.setGravity(Gravity.CENTER_HORIZONTAL);
        col.addView(lower, new LinearLayout.LayoutParams(-2, PUi.dp(a, LOWER_DP)));
        lower.addView(bar, bp);
        count = PUi.text(a, "", 14, R.color.bn_text_2, 600);
        count.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(-2, -2);
        cp.topMargin = PUi.dp(a, 10);
        lower.addView(count, cp);
        // GANUPI: what this screen is, and that it comes once (owner 2026-12-20): the shaders are kept, so a later start goes straight to the game
        TextView once = PUi.text(a, "Only the first time: they are kept for the next start", 13, R.color.bn_text_2, 400);
        once.setGravity(Gravity.CENTER);
        once.setAlpha(0.8f);
        LinearLayout.LayoutParams op = new LinearLayout.LayoutParams(-2, -2);
        op.topMargin = PUi.dp(a, 4);
        lower.addView(once, op);

        // GANUPI: Cancel under the cover, its key's glyph before it (B on a controller), as a console's loading screen; no Play anyway
        LinearLayout cancel = new LinearLayout(a);
        cancel.setOrientation(LinearLayout.HORIZONTAL);
        cancel.setGravity(Gravity.CENTER_VERTICAL);
        cancel.setPadding(PUi.dp(a, 14), PUi.dp(a, 8), PUi.dp(a, 18), PUi.dp(a, 8));
        cancel.setBackground(ThemeParts.pressable(a, ThemeParts.Part.BUTTON, PUi.col(a, R.color.bn_tint), PUi.dp(a, 22), 0, 0));
        ImageView glyph = new ImageView(a);
        glyph.setImageDrawable(BottomScreen.keyGlyph(a, "B", 22));
        cancel.addView(glyph, new LinearLayout.LayoutParams(PUi.dp(a, 22), PUi.dp(a, 22)));
        TextView cw = PUi.text(a, "Cancel", 15, R.color.bn_text, 600);
        LinearLayout.LayoutParams cwl = PUi.wrap();
        cwl.leftMargin = PUi.dp(a, 10);
        cancel.addView(cw, cwl);
        cancel.setContentDescription("Cancel: leave the game. Shaders prepared up to the last half minute are kept");
        cancel.setOnClickListener(v -> cancel());
        cancel.setFocusable(false);   // the B key cancels; a finger taps it
        LinearLayout.LayoutParams xl = new LinearLayout.LayoutParams(-2, -2);
        xl.topMargin = PUi.dp(a, 18);
        lower.addView(cancel, xl);
        this.close = close;

        addView(col, new LayoutParams(-2, -2, Gravity.CENTER));
    }

    private final Runnable close;

    /** GANUPI: leave the game (Cancel, or B on a controller): once */
    public void cancel() { if (closed) return; closed = true; close.run(); }

    /** GANUPI: B on a controller cancels (GameActivity sends the pad's keys here while this shows); true when it took the key */
    public boolean padKey(android.view.KeyEvent e) {
        if (e.getKeyCode() != android.view.KeyEvent.KEYCODE_BUTTON_B) return false;
        if (e.getAction() == android.view.KeyEvent.ACTION_UP && !e.isCanceled()) cancel();
        return true;
    }

    /** done of total, from the host (Native.prewarmProgress) */
    public void set(int done, int total) {
        if (total <= 0 || skipped) return;
        if (done > total) done = total;
        bar.setMax(total);
        bar.setProgress(done);
        count.setText(PUi.joined("Preparing shaders", (int) (100L * done / total) + " %"));   // GANUPI: what it prepares, then the percent
    }

    @Override protected void onDetachedFromWindow() { back.setRunning(false); super.onDetachedFromWindow(); }

    private static Bitmap cover(Context c, String titleId) {
        if (titleId == null || titleId.isEmpty() || "null".equals(titleId)) return null;
        File f = new File(c.getFilesDir(), "icons/" + titleId + ".png");
        if (!f.isFile()) return null;
        // about twice the 176 dp it is shown at: a full-size icon is not decoded whole
        int target = Math.round(352 * c.getResources().getDisplayMetrics().density);
        BitmapFactory.Options b = new BitmapFactory.Options(); b.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(f.getPath(), b);
        BitmapFactory.Options o = new BitmapFactory.Options(); o.inSampleSize = 1;
        while (o.inSampleSize < 16 && b.outWidth / (o.inSampleSize * 2) >= target && b.outHeight / (o.inSampleSize * 2) >= target) o.inSampleSize *= 2;
        return BitmapFactory.decodeFile(f.getPath(), o);
    }
}
