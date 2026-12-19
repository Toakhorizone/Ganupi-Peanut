package dev.peanuts.ui;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.view.View;
import android.view.animation.LinearInterpolator;

/**
 * GANUPI: the gamepad rumbling once (Rumble), for a short moment such as a build that ended in front of the player (Library's cover) or the setup's last
 * wait: it shakes hard, the shake dies down, then it rests. Under reduced motion, or with the system's animations off, it is drawn still. (Was the peanut
 * cracking open; the name stays for its callers.)
 */
public final class CrackingPeanut extends View {
    private static final long RUMBLE_MS = 1150;
    private final Rumble pad;
    private ValueAnimator anim;
    private float amp;

    public CrackingPeanut(Context c) {
        super(c);
        pad = new Rumble(c);
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    @Override protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        if (!Motion.on() || !ValueAnimator.areAnimatorsEnabled()) { amp = 0; return; }
        anim = ValueAnimator.ofFloat(0f, 1f);
        anim.setDuration(RUMBLE_MS);
        anim.setInterpolator(new LinearInterpolator());
        anim.addUpdateListener(v -> {
            float t = (float) v.getAnimatedValue();
            amp = t < 0.6f ? 1f : (1f - t) / 0.4f;   // hard, then dying down
            invalidate();
        });
        anim.addListener(new android.animation.AnimatorListenerAdapter() {
            @Override public void onAnimationEnd(android.animation.Animator x) { amp = 0; invalidate(); }
        });
        anim.start();
    }

    @Override protected void onDetachedFromWindow() {
        if (anim != null) { anim.cancel(); anim = null; }
        super.onDetachedFromWindow();
    }

    @Override protected void onDraw(Canvas c) {
        pad.draw(c, this, Math.min(getWidth(), getHeight()) * 0.8f, amp);
    }
}
