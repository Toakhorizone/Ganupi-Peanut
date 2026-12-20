package dev.peanuts.ui;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;

import dev.nxnative.android.R;

/**
 * GANUPI: the app's logo (res/drawable-nodpi/ic_ganupi_logo.png: the cyan G with its D-pad on navy) in place of Peanuts' peanut, 108 units across as before, so every
 * caller (PrepareCover while shaders are prepared, CrackedPeanut, Crack when the background's logo is tapped, SetupPeanut, StartCover) keeps its
 * timing. The "crack" splits the logo into its left and right halves, which swing apart about the foot (54, 90) and fall away. Coordinates are the
 * drawable's 108 units; the caller scales.
 */
public final class PeanutArt {
    static final float[] ZIG = {54, 18, 57, 27, 51, 36, 57, 45, 52, 54, 57, 63, 51, 72, 56, 81, 54, 92};   // kept for callers that trace the seam
    private static volatile Context app;
    private static Bitmap logo;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final RectF box = new RectF(14, 14, 94, 94);

    /** The application, from NxApp: the logo is read from its resources on first draw */
    public static void attach(Context c) { app = c.getApplicationContext(); }

    PeanutArt() {}

    private static synchronized Bitmap logo() {
        if (logo == null && app != null) {
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inScaled = false;
            logo = BitmapFactory.decodeResource(app.getResources(), R.drawable.ic_ganupi_logo, o);
        }
        return logo;
    }

    /** crackT: how far the split has opened (0 to 1); swing: how far the halves have moved apart (0 to 1); deg: each half's angle about the foot; alpha */
    void draw(Canvas c, float crackT, float swing, float deg, int alpha) { draw(c, crackT, swing, deg, alpha, 0, 0, 0); }

    /** The same, with the halves falling away (the first-run setup's end, SetupPeanut): shellDrop how far they have fallen; dropTop and dropBottom unused */
    void draw(Canvas c, float crackT, float swing, float deg, int alpha, float shellDrop, float dropTop, float dropBottom) {
        Bitmap b = logo();
        if (b == null) return;
        int a = Math.max(0, Math.min(255, alpha));
        if (swing <= 0 && deg == 0 && crackT <= 0 && shellDrop <= 0) {
            paint.setAlpha(a);
            c.drawBitmap(b, null, box, paint);
            paint.setAlpha(255);
            return;
        }
        float gap = 4 * Math.max(crackT * 0.4f, swing);
        half(c, b, true, -deg, gap, shellDrop, a);
        half(c, b, false, deg, gap, shellDrop, a);
    }

    private void half(Canvas c, Bitmap b, boolean left, float deg, float gap, float drop, int alpha) {
        if (drop >= 1) return;
        int ink = drop > 0.3f ? (int) (alpha * (1 - (drop - 0.3f) / 0.7f)) : alpha;
        int out = left ? -1 : 1;
        c.save();
        c.translate(out * gap, 0);
        if (drop > 0) c.translate(out * 12 * drop, 44 * drop * drop);
        c.rotate(deg + out * 22 * drop, 54, 90);
        if (left) c.clipRect(0, 0, 54, 108); else c.clipRect(54, 0, 108, 108);
        paint.setAlpha(ink);
        c.drawBitmap(b, null, box, paint);
        paint.setAlpha(255);
        c.restore();
    }
}
