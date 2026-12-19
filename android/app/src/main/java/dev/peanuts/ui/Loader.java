package dev.peanuts.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.SystemClock;
import android.view.View;

import dev.nxnative.android.R;

/**
 * GANUPI: a console's loading ring, in place of the peanut on the start and shader screens: a faint track and an arc of the theme's accent that turns
 * while it shows. It draws itself again only while attached and visible, and stands still under reduced motion.
 */
public final class Loader extends View {
    private static final long TURN_MS = 1100;
    private final Paint track = new Paint(Paint.ANTI_ALIAS_FLAG), arc = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF oval = new RectF();

    public Loader(Context c) {
        super(c);
        float w = PUi.dp(c, 3.5f);
        track.setStyle(Paint.Style.STROKE);
        track.setStrokeWidth(w);
        track.setColor(PUi.col(c, R.color.bn_card_stroke));
        arc.setStyle(Paint.Style.STROKE);
        arc.setStrokeWidth(w);
        arc.setStrokeCap(Paint.Cap.ROUND);
        arc.setColor(PUi.col(c, R.color.bn_accent));
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    /** GANUPI: the game's logo (its cover, rounded) for a loading screen, else the theme's controller */
    public static View gameArt(android.app.Activity a, String titleId, int dp) {
        android.widget.ImageView v = new android.widget.ImageView(a);
        java.io.File f = titleId == null ? null : new java.io.File(a.getFilesDir(), "icons/" + titleId + ".png");
        android.graphics.Bitmap b = null;
        if (f != null && f.isFile()) {
            android.graphics.BitmapFactory.Options o = new android.graphics.BitmapFactory.Options();
            o.inSampleSize = 2;
            b = android.graphics.BitmapFactory.decodeFile(f.getPath(), o);
        }
        if (b != null) {
            v.setImageBitmap(b);
            v.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP);
            float r = PUi.dp(a, 18);
            v.setOutlineProvider(new android.view.ViewOutlineProvider() { @Override public void getOutline(View w, android.graphics.Outline o) { o.setRoundRect(0, 0, w.getWidth(), w.getHeight(), r); } });
            v.setClipToOutline(true);
        } else v.setImageDrawable(Icons.get(a, "controller", Icons.Ink.NORMAL));
        v.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
        v.setLayoutParams(new android.widget.LinearLayout.LayoutParams(PUi.dp(a, dp), PUi.dp(a, dp)));
        return v;
    }

    @Override protected void onDraw(Canvas c) {
        float inset = track.getStrokeWidth() / 2 + 1;
        float s = Math.min(getWidth(), getHeight());
        float l = (getWidth() - s) / 2f, t = (getHeight() - s) / 2f;
        oval.set(l + inset, t + inset, l + s - inset, t + s - inset);
        c.drawOval(oval, track);
        boolean moving = Motion.on() && isShown();
        float start = moving ? SystemClock.uptimeMillis() % TURN_MS * 360f / TURN_MS : -90f;
        c.drawArc(oval, start, 100f, false, arc);
        if (moving) postInvalidateOnAnimation();
    }
}
