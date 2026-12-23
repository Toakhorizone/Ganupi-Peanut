// GANUPI: the frame round the game chosen on Home's strip (HomeShelf): a neon tube in the theme's accent, its light spilling out round the cover
// (owner 2026-12-23: "efek animasi saat memilih games dibuat neon saja"). It lights up as the strip arrives on a game, a light runs round it once, then it stays lit
// and still: nothing is drawn again while Home rests.
package dev.peanuts.ui;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.SweepGradient;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.LayerDrawable;
import android.view.View;

import dev.nxnative.android.R;

public final class NeonFrame {
    private static final int GLOW_DP = 30, SHRINK = 4;   // how far the light reaches; the light is drawn once at a quarter of the size (it is blurred anyway)
    private static final float REST = 0.62f, REST_LIGHT = 0.95f;   // how strong the light is at power 1: a flare goes up to full. On a light theme's page it needs all of it to be seen

    private final Paint tube = new Paint(Paint.ANTI_ALIAS_FLAG), core = new Paint(Paint.ANTI_ALIAS_FLAG), light = new Paint(Paint.FILTER_BITMAP_FLAG),
            run = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF at = new RectF();
    private final Matrix turn = new Matrix();
    private final SweepGradient lap;
    private final int gap, reach, colour;
    private final float rest;
    private Bitmap glow;
    private int glowSize;

    NeonFrame(Context c) {
        boolean bright = Themes.light(c, Themes.current(c));
        colour = neon(PUi.col(c, R.color.bn_accent), bright);
        rest = bright ? REST_LIGHT : REST;
        gap = PUi.dp(c, 5);
        reach = PUi.dp(c, GLOW_DP);
        tube.setStyle(Paint.Style.STROKE);
        tube.setStrokeWidth(PUi.dp(c, bright ? 5 : 4));   // on a light page the tube itself carries the colour: a little thicker, and its core tinted, as white on near white read as a grey line
        tube.setColor(colour);
        core.setStyle(Paint.Style.STROKE);
        core.setStrokeWidth(Math.max(2f, PUi.dp(c, 16) / 10f));
        core.setColor(blend(colour, Color.WHITE, bright ? 0.7f : 0.82f));
        run.setStyle(Paint.Style.STROKE);
        run.setStrokeWidth(PUi.dp(c, 4));
        run.setStrokeCap(Paint.Cap.ROUND);
        lap = new SweepGradient(0, 0, new int[] {0x00FFFFFF, 0x00FFFFFF, 0xFFFFFFFF, 0x00FFFFFF}, new float[] {0f, 0.72f, 0.97f, 1f});
        run.setShader(lap);
    }

    /** Whether v shows the focus with a neon frame of its own: PadFocus puts none on it */
    public static boolean own(View v) { return v instanceof HomeShelf || v.getForeground() instanceof Cover; }

    /** The foreground of a cover in a grid (Library.coverCell), whose last layer has the frame while the cover has the focus */
    static final class Cover extends LayerDrawable {
        Cover(Drawable[] layers) {
            super(layers);
            setPaddingMode(PADDING_MODE_STACK);   // each layer as large as the cover's view: nested, the frame lay inside the ripple's 4 dp and its light and a line fell on the picture
        }
    }

    /** The frame as a drawable: round a cover that is inset by in px in its view, lit and still; it draws outside its bounds, so the parents must not cut it (Library.unclip) */
    static final class Ring extends Drawable {
        private final NeonFrame neon;
        private final RectF r = new RectF();
        private final Path cover = new Path();
        private final float in, radius;
        private int alpha = 255;

        Ring(Context c, float in, float radius) { neon = new NeonFrame(c); this.in = in; this.radius = radius; }

        @Override protected void onBoundsChange(android.graphics.Rect b) {
            r.set(b);
            r.inset(in, in);
            cover.rewind();
            cover.addRoundRect(r, radius, radius, Path.Direction.CW);
        }

        @Override public void draw(Canvas c) {
            if (r.width() <= 0 || r.width() > 1.5f * r.height() || r.height() > 1.5f * r.width()) return;
            int s = c.save();
            c.clipOutPath(cover);   // the light falls round the cover, not on it
            neon.behind(c, r, radius, alpha / 255f, Math.round(r.width()));
            c.restoreToCount(s);
            neon.over(c, r, radius, alpha / 255f, 0);
        }

        @Override public void setAlpha(int a) { if (a != alpha) { alpha = a; invalidateSelf(); } }
        @Override public int getAlpha() { return alpha; }
        @Override public void setColorFilter(android.graphics.ColorFilter f) {}
        @Override public int getOpacity() { return android.graphics.PixelFormat.TRANSLUCENT; }
    }

    /** The accent as a gas tube has it: its hue, saturated and at full brightness; on a light page fully saturated, and a blue a step towards cyan (it read as a plain border) */
    static int neon(int accent, boolean light) {
        float[] h = new float[3];
        Color.colorToHSV(accent, h);
        h[1] = light ? 1f : Math.max(0.78f, h[1]);
        if (light && h[0] > 205f && h[0] < 230f) h[0] = 206f;
        h[2] = 1f;
        return Color.HSVToColor(h);
    }

    private static int blend(int a, int b, float t) {
        return Color.rgb(Math.round(Color.red(a) + (Color.red(b) - Color.red(a)) * t), Math.round(Color.green(a) + (Color.green(b) - Color.green(a)) * t),
                Math.round(Color.blue(a) + (Color.blue(b) - Color.blue(a)) * t));
    }

    /** The light behind the cover (r: the cover as it shows, radius its corners): before the covers are drawn. full: the size the light is made for, once */
    void behind(Canvas c, RectF r, float radius, float power, int full) {
        if (power <= 0.01f || full <= 0 || r.width() <= 0) return;
        if (glow == null || glowSize != full) make(full, radius * full / r.width());
        float k = r.width() / full, m = (gap + reach) * k;
        at.set(r.left - m, r.top - m, r.right + m, r.bottom + m);
        light.setAlpha(Math.min(255, Math.round(255 * rest * power)));
        c.drawBitmap(glow, null, at, light);
    }

    /** The tube over the cover's edge, 5 dp outside it, and the light running round it (lap 0..1; outside of that none) */
    void over(Canvas c, RectF r, float radius, float power, float round) {
        if (power <= 0.01f) return;
        at.set(r);
        at.inset(-gap, -gap);
        float rr = radius + gap;
        int a = Math.min(255, Math.round(255 * Math.min(1f, power)));
        tube.setAlpha(a);
        c.drawRoundRect(at, rr, rr, tube);
        core.setAlpha(a);
        c.drawRoundRect(at, rr, rr, core);
        if (round > 0f && round < 1f) {
            turn.setRotate(round * 360f - 90f);
            turn.postTranslate(at.centerX(), at.centerY());
            lap.setLocalMatrix(turn);
            run.setAlpha(Math.round(255 * (float) Math.sin(Math.PI * round)));
            c.drawRoundRect(at, rr, rr, run);
        }
    }

    /** The light once: a wide soft one and a narrow bright one round the tube, blurred, small */
    private void make(int full, float radius) {
        int side = Math.max(8, (full + 2 * (gap + reach)) / SHRINK);
        Bitmap b = Bitmap.createBitmap(side, side, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(b);
        float in = reach / (float) SHRINK, rr = (radius + gap) / SHRINK;
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setStyle(Paint.Style.STROKE);
        p.setColor(colour);
        p.setStrokeWidth(reach * 0.55f / SHRINK);
        p.setMaskFilter(new BlurMaskFilter(Math.max(1f, reach * 0.5f / SHRINK), BlurMaskFilter.Blur.NORMAL));
        c.drawRoundRect(in, in, side - in, side - in, rr, rr, p);
        p.setStrokeWidth(reach * 0.25f / SHRINK);
        p.setMaskFilter(new BlurMaskFilter(Math.max(1f, reach * 0.18f / SHRINK), BlurMaskFilter.Blur.NORMAL));
        c.drawRoundRect(in, in, side - in, side - in, rr, rr, p);
        b.prepareToDraw();
        glow = b;
        glowSize = full;
    }
}
