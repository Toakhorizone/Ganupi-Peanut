package dev.peanuts.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.view.View;
import android.view.animation.LinearInterpolator;

/**
 * GANUPI: About's gamepad (and the second display's About page): the theme's controller (Rumble) at rest, rumbling briefly every four seconds. Still under
 * reduced motion and while the system's animations are off. (Was the cracked peanut; the name stays for its callers.)
 */
public final class CrackedPeanut extends View {
    private static final long CYCLE_MS = 4000;
    private static final float BURST = 0.12f;   // the part of the cycle it rumbles
    private final Rumble pad;
    private ValueAnimator anim;
    private float amp;

    public CrackedPeanut(Context c) {
        super(c);
        pad = new Rumble(c);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        if (!Motion.on() || !ValueAnimator.areAnimatorsEnabled()) return;
        anim = ValueAnimator.ofFloat(0f, 1f);
        anim.setDuration(CYCLE_MS);
        anim.setRepeatCount(ValueAnimator.INFINITE);
        anim.setInterpolator(new LinearInterpolator());
        anim.addUpdateListener(v -> {
            float t = (float) v.getAnimatedValue();
            float a = t < BURST ? (float) Math.sin(Math.PI * t / BURST) : 0f;
            if (a == 0 && amp == 0) return;   // at rest: nothing to draw again
            amp = a;
            invalidate();
        });
        anim.start();
    }

    @Override protected void onDetachedFromWindow() {
        if (anim != null) { anim.cancel(); anim = null; }
        amp = 0;
        super.onDetachedFromWindow();
    }

    @Override protected void onDraw(Canvas c) {
        pad.draw(c, this, Math.min(getWidth(), getHeight()) * 0.8f, amp);
    }
}
