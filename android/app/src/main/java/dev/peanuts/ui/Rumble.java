package dev.peanuts.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.view.View;

import dev.nxnative.android.R;

/**
 * GANUPI: the app's gamepad that rumbles, in place of the cracking peanut: the logo's glowing gamepad (ganupi_pad) shaking a little, with two vibration lines on
 * each side while it does. How hard it shakes (0 to 1) is the caller's; the shake itself runs on the clock, so a view that redraws every frame while its
 * amplitude is above 0 shows it moving.
 */
final class Rumble {
    private final Drawable pad;
    private final Paint lines = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF oval = new RectF();
    private final float dp;

    Rumble(Context c) {
        pad = c.getDrawable(R.drawable.ganupi_pad).mutate();   // the app's glowing gamepad (the logo without its words): it shows on Light and on Dark
        dp = c.getResources().getDisplayMetrics().density;
        lines.setStyle(Paint.Style.STROKE);
        lines.setStrokeCap(Paint.Cap.ROUND);
        lines.setColor(PUi.col(c, R.color.bn_accent));
    }

    /** The pad side px wide in the middle of v, shaking amp hard */
    void draw(Canvas c, View v, float side, float amp) { draw(c, v.getWidth() / 2f, v.getHeight() / 2f, side, amp, 255); }

    /** The pad side px wide centred at (cx, cy), shaking amp hard, at this alpha (0 to 255) */
    void draw(Canvas c, float cx, float cy, float side, float amp, int alpha) {
        if (alpha <= 0) return;
        double t = SystemClock.uptimeMillis();
        float dx = 0, dy = 0, rot = 0;
        if (amp > 0.01f) {
            dx = amp * 2.4f * dp * (float) Math.sin(t / 13.0);
            dy = amp * 1.2f * dp * (float) Math.sin(t / 9.0 + 1);
            rot = amp * 4f * (float) Math.sin(t / 16.0 + 2);
            lines.setStrokeWidth(Math.max(1.5f * dp, side * 0.035f));
            float pulse = 0.75f + 0.25f * (float) Math.sin(t / 40.0);
            for (int i = 0; i < 2; i++) {
                float r = side * (0.58f + 0.12f * i);
                oval.set(cx - r, cy - r, cx + r, cy + r);
                lines.setAlpha(Math.round(alpha * amp * pulse * (i == 0 ? 0.85f : 0.5f)));
                c.drawArc(oval, 160, 40, false, lines);
                c.drawArc(oval, -20, 40, false, lines);
            }
        }
        if (pad == null) return;
        int h = Math.round(side / 2);
        c.save();
        c.translate(cx + dx, cy + dy);
        c.rotate(rot);
        pad.setBounds(-h, -h, h, h);
        pad.setAlpha(alpha);
        pad.draw(c);
        pad.setAlpha(255);
        c.restore();
    }
}
