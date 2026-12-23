package dev.peanuts.ui;

import android.animation.TimeAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.ViewGroup;
import android.view.accessibility.AccessibilityNodeInfo;

import java.util.ArrayList;
import java.util.List;

/**
 * Row's and Carousel's strip of covers (HomeViews): every game's cover, the chosen one large, the others small beside it. Row keeps the chosen one at the
 * left edge, the next ones after it; Carousel keeps it in the middle, its neighbours looking in at the edges. One focusable view for a controller: left and
 * right choose the game before or after it (the covers glide and keep their speed from step to step; a fade under reduced motion), A is the cover's tap, up and
 * down leave the strip. A finger swipes it (a drag follows the finger, a flick carries on, it settles on a game, never past the ends); a tap on another
 * cover chooses it, a tap on the chosen one is its tap (Play, the sheet), a long press its second action. Covers move by their translation and scale only:
 * a move lays nothing out. TalkBack reads the chosen game and scrolls with its gestures.
 */
final class HomeShelf extends ViewGroup implements FocusGlide.Part {
    /** What the strip tells its owner (Library) */
    interface Listener {
        /** Another game is the chosen one; byUser: a key, a swipe or a tap (not a rebuild) */
        void chosen(int index, boolean byUser);
        void tap(int index);
        void hold(int index);
        /** What TalkBack says for the game at index */
        CharSequence describe(int index);
    }

    private final boolean carousel;
    private final Listener listener;
    private final List<View> covers = new ArrayList<>();
    private int big, small, gap;
    private int sel;
    private float pos;   // the strip's place in games: sel when it rests, fractional while it moves
    // GANUPI: everything that moves runs on one clock and is placed once a frame. The strip glides as on a spring without a bounce: a new target takes the speed it has with it, so a
    // held direction or a second flick goes on where each step used to brake to a stand and start again (owner 2026-12-23: "masih ada yang kurang mulus")
    private final TimeAnimator clock = new TimeAnimator();
    private boolean gliding, ticks;   // on its way to sel; ticks: a finger's flick, which clicks past each game
    private float speed, pull = STEP_PULL;   // games a second; the spring's pull
    private static final float STEP_PULL = 24f, FLICK_PULL = 15f;   // a step arrives in about 0.2 s, a flick rolls out in about 0.35 s
    private float arrive = 1f;   // the chosen game's arrival, 0..1: its cover swells a little and settles back (owner 2026-12-21: "animasi game yang dipilih"), its frame lights up
    private static final float ARRIVE_S = 0.75f, LEAVE_S = 0.14f;
    private float popBy;         // how much larger the chosen cover is now, 0 at rest
    private float power = 1f;    // the neon frame's light, 1 at rest
    private int left = -1;       // the cover chosen before: its swell and its frame go in LEAVE_S, they do not stop short
    private float leftPop, leftPower, leaving;
    private NeonFrame neon;
    private final RectF on = new RectF();
    private Drawable frame;   // the app's focus frame (PadFocus puts it on the focused view as its foreground): kept, not drawn (GANUPI: NeonFrame is round the chosen cover)
    private final int slop, minFling;
    private VelocityTracker tracker;
    private float downX, downY, downPos;
    private boolean dragging, pressed;
    private final Runnable longPress;
    private final int[] at = new int[2];

    HomeShelf(Context c, boolean carousel, Listener l) {
        super(c);
        this.carousel = carousel;
        listener = l;
        setFocusable(true);
        setFocusableInTouchMode(false);
        setClipChildren(false);
        setClipToPadding(false);
        setWillNotDraw(false);
        setDescendantFocusability(FOCUS_BLOCK_DESCENDANTS);
        setDefaultFocusHighlightEnabled(false);   // the frame round the chosen cover is the focus: no grey over the whole strip
        clock.setTimeListener((x, total, dt) -> tick(Math.min(dt, 34) / 1000f));   // a frame that came late is not caught up with in one leap
        ViewConfiguration vc = ViewConfiguration.get(c);
        slop = vc.getScaledTouchSlop();
        minFling = vc.getScaledMinimumFlingVelocity();
        longPress = () -> {
            if (!pressed || dragging) return;
            pressed = false;
            int i = under(downX, downY);
            if (i < 0) return;
            performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);
            if (i != sel) choose(i, true, true);
            listener.hold(i);
        };
    }

    /** The covers (one per game, in the order shown) and the game chosen; sizes in px */
    void set(List<View> views, int chosen, int bigPx, int smallPx, int gapPx) {
        rest();
        removeAllViews();
        covers.clear();
        covers.addAll(views);
        big = bigPx; small = smallPx; gap = gapPx;
        for (View v : views) {
            v.setClickable(false);
            v.setFocusable(false);
            v.setLongClickable(false);
            v.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
            addView(v, new LayoutParams(big, big));
        }
        sel = covers.isEmpty() ? 0 : Math.max(0, Math.min(covers.size() - 1, chosen));
        pos = sel;
        place();
        describe();
    }

    int chosen() { return sel; }
    int smallPx() { return small; }   // GANUPI: Library keeps the fitted sizes

    /** The covers' sizes again (Library fits the large one to the room the page leaves): laid out anew */
    void resize(int bigPx, int smallPx) {
        if (bigPx == big && smallPx == small) return;
        big = bigPx; small = smallPx;
        for (View v : covers) { ViewGroup.LayoutParams lp = v.getLayoutParams(); lp.width = big; lp.height = big; }
        requestLayout();
    }
    int count() { return covers.size(); }
    View cover(int i) { return i >= 0 && i < covers.size() ? covers.get(i) : null; }

    /** Chooses a game: glides there (animate), else jumps; byUser tells the listener a person did it */
    void choose(int i, boolean animate, boolean byUser) {
        if (covers.isEmpty()) return;
        i = Math.max(0, Math.min(covers.size() - 1, i));
        boolean changed = i != sel;
        int was = sel;
        sel = i;
        if (changed && byUser) arrive(was);
        if (animate && Motion.on() && Math.abs(pos - i) > 0.001f) glide(gliding ? speed : 0, STEP_PULL, false);
        else {
            halt();
            pos = i;
            place();
            if (animate && changed) {   // reduced motion: the new cover fades in where it is, nothing glides
                View v = covers.get(i);
                v.setAlpha(0.35f);
                v.animate().alpha(1f).setDuration(Motion.ENTER).setInterpolator(Motion.OUT);
            }
        }
        describe();
        if (changed) listener.chosen(i, byUser);
    }

    // ---- GANUPI: the strip's movement, one step a frame ----

    /** On to sel, at v games a second to begin with (never more than takes it there without going past) */
    private void glide(float v, float pullBy, boolean clicks) {
        float most = pullBy * Math.abs(pos - sel);
        speed = Math.max(-most, Math.min(most, v));
        pull = pullBy;
        ticks = clicks;
        gliding = true;
        run();
    }

    private void halt() { gliding = false; speed = 0; }

    /** Another game is chosen: the one before (its index) lets go of its swell and its light, this one takes them up */
    private void arrive(int before) {
        left = before; leftPop = popBy; leftPower = power; leaving = 1f;
        if (!Motion.on()) { left = -1; arrive = 1f; popBy = 0; power = 1f; invalidate(); return; }
        arrive = 0; popBy = 0; power = NEAR;
        run();
    }

    private static final float NEAR = 0.3f;   // the frame's light while the strip is still on its way

    private void run() { if (!clock.isStarted() && isAttachedToWindow()) clock.start(); else if (!isAttachedToWindow()) rest(); }

    /** Everything at its end at once */
    private void rest() {
        if (clock.isStarted()) clock.cancel();
        if (gliding) pos = sel;
        halt();
        arrive = 1f; popBy = 0; power = 1f; left = -1;
    }

    private void tick(float dt) {
        if (gliding) {   // a critically damped spring, exactly for any dt
            float d = pos - sel, c = speed + pull * d, e = (float) Math.exp(-pull * dt);
            pos = sel + (d + c * dt) * e;
            speed = (c - pull * (d + c * dt)) * e;
            if (Math.abs(pos - sel) < 0.0015f && Math.abs(speed) < 0.05f) { pos = sel; halt(); }
        }
        if (arrive < 1f) {
            arrive = Math.min(1f, arrive + dt / ARRIVE_S);
            float t = Math.max(0f, Math.min(1f, (arrive - 0.1f) / 0.62f));   // the swell: up quickly, a soft landing
            popBy = t >= 1f ? 0 : 0.035f * (float) Math.sin(Math.PI * Math.min(1f, t * 1.15f)) * (1f - 0.35f * t);
            float u = Math.max(0f, Math.min(1f, (arrive - 0.08f) / 0.3f)), w = Math.max(0f, Math.min(1f, (arrive - 0.38f) / 0.62f));
            u = u * u * (3 - 2 * u); w = w * w * (3 - 2 * w);
            power = NEAR + (FLARE - NEAR) * u + (1f - FLARE) * w;   // the light flares up, then settles
        }
        if (left >= 0) { leaving -= dt / LEAVE_S; if (leaving <= 0) left = -1; }
        place();
        if (ticks && !dragging) detent();
        if (!gliding && arrive >= 1f && left < 0) clock.cancel();
    }

    private static final float FLARE = 1.6f;

    // ---- Layout: every cover is laid out large once; where it shows and how large is its translation and scale ----

    @Override protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        for (View v : covers) v.measure(MeasureSpec.makeMeasureSpec(big, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(big, MeasureSpec.EXACTLY));
        setMeasuredDimension(width, big);
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        int left = carousel ? (getWidth() - big) / 2 : 0;
        for (View v : covers) v.layout(left, 0, left + big, big);
        place();
    }

    /** Each cover's place for pos: size, then where (Row: bottoms in a line, Carousel: centres); covers far off the screen are not drawn */
    private void place() {
        int w = getWidth();
        if (w == 0 || big == 0) return;
        getLocationInWindow(at);
        float screenLeft = -at[0], screenRight = screenLeft + getRootView().getWidth();
        for (int i = 0; i < covers.size(); i++) {
            View v = covers.get(i);
            float d = i - pos, s = HomeViews.size(d, big, small), k = s / big;
            float by = i == sel ? popBy : i == left ? leftPop * leaving : 0;   // GANUPI: the chosen game's swell, and what is left of the one's before
            if (by != 0) { k *= 1f + by; s *= 1f + by; }
            float x0;
            if (carousel) {
                v.setPivotX(big / 2f); v.setPivotY(big / 2f);
                v.setTranslationX(HomeViews.carouselX(d, big, small, gap));
                x0 = (w - big) / 2f + v.getTranslationX() + (big - s) / 2f;
            } else {
                v.setPivotX(0); v.setPivotY(big);
                v.setTranslationX(HomeViews.rowX(d, big, small, gap));
                x0 = v.getTranslationX();
            }
            v.setScaleX(k); v.setScaleY(k);
            if (!carousel) v.setAlpha(d < 0 ? Math.max(0f, 1f + d) : 1f);   // Row: the ones before the chosen one fade as they leave at the left
            boolean on = x0 + s > screenLeft - big && x0 < screenRight + big && (carousel || d > -1f);
            v.setVisibility(on ? VISIBLE : INVISIBLE);
        }
        invalidate();
    }

    /** The app's focus frame (PadFocus.watch sets it as the focused view's foreground) is kept, and drawn round the chosen cover instead of the strip */
    @Override public void setForeground(Drawable d) {
        if (frame != null) frame.setCallback(null);
        frame = d;
        if (d != null) d.setCallback(this);
        invalidate();
    }

    @Override public Drawable getForeground() { return frame; }

    @Override protected boolean verifyDrawable(Drawable who) { return who == frame || super.verifyDrawable(who); }

    /** The gliding ring (a theme's parts, FocusGlide) goes round the chosen cover, as the frame below does */
    @Override public boolean focusRect(RectF out) {
        if (covers.isEmpty()) return false;
        rect(sel, out);
        return true;
    }

    /** The cover at i as it shows now */
    private void rect(int i, RectF out) {
        View v = covers.get(i);
        float s = big * v.getScaleX(), x = v.getLeft() + v.getTranslationX() + v.getPivotX() * (1 - v.getScaleX()), y = v.getTop() + v.getTranslationY() + v.getPivotY() * (1 - v.getScaleY());
        out.set(x, y, x + s, y + s);
    }

    @Override public float focusRadius() { return ThemeParts.radius(getContext(), ThemeParts.Part.COVER, PUi.dp(getContext(), 16)); }

    /** GANUPI: the neon frame round the chosen cover (NeonFrame), its light behind the covers and its tube over them: with a finger too; a controller that is elsewhere takes it along */
    @Override protected void dispatchDraw(Canvas c) {
        boolean lit = big > 0 && !covers.isEmpty() && (isFocused() || isInTouchMode());
        if (lit && neon == null) neon = new NeonFrame(getContext());
        boolean before = lit && left >= 0 && left < covers.size() && left != sel;
        if (before) { rect(left, on); neon.behind(c, on, focusRadius() * on.width() / big, leftPower * leaving, big); }
        if (lit) { rect(sel, on); neon.behind(c, on, focusRadius() * on.width() / big, power, big); }
        super.dispatchDraw(c);
        if (before) { rect(left, on); neon.over(c, on, focusRadius() * on.width() / big, leftPower * leaving, 0); }
        if (lit) { rect(sel, on); neon.over(c, on, focusRadius() * on.width() / big, power, (arrive - 0.12f) / 0.88f); }
    }

    @Override protected void onFocusChanged(boolean gained, int direction, android.graphics.Rect previous) {
        super.onFocusChanged(gained, direction, previous);
        if (gained) { arrive(sel); left = -1; }   // GANUPI: a controller came to the strip: the frame lights up
        invalidate();
        if (gained && !covers.isEmpty()) listener.chosen(sel, false);
    }

    // ---- Keys ----

    @Override public boolean onKeyDown(int code, KeyEvent e) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT:
                stepKey(-1, e);
                return true;   // the strip has ends: no wrap, and the focus stays
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                stepKey(1, e);
                return true;
            case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_ENTER: case KeyEvent.KEYCODE_BUTTON_A:
                if (e.getRepeatCount() == 0 && !covers.isEmpty()) { pressCover(); listener.tap(sel); }
                return true;
            default:
                return super.onKeyDown(code, e);
        }
    }

    private boolean edgeArmed = true;   // the end of the strip buzzes once, then not again until the strip moved

    /**
     * GANUPI: Left or Right on the strip: the next game, with a TICK each game (also held: Haptics' gap keeps it from buzzing), the EDGE once at an end.
     * Haptics.focusKey leaves the strip's Left and Right to this: it went by the focus, which has somewhere to go to the right and nowhere to the left,
     * so only Right buzzed (owner 2026-12-21)
     */
    private void stepKey(int d, KeyEvent e) {
        int to = sel + d;
        boolean held = e.getRepeatCount() > 0;
        if (to < 0 || to > covers.size() - 1) {
            if (edgeArmed && !covers.isEmpty()) { edgeArmed = false; Haptics.play(this, Haptics.Word.EDGE); }
            return;
        }
        edgeArmed = true;
        Motion.held(held);
        Haptics.play(this, Haptics.Word.TICK);
        choose(to, true, true);
    }

    @Override public boolean onKeyUp(int code, KeyEvent e) {
        if (code == KeyEvent.KEYCODE_DPAD_LEFT || code == KeyEvent.KEYCODE_DPAD_RIGHT) { Motion.held(false); return true; }
        return super.onKeyUp(code, e);
    }

    private void pressCover() {
        View v = covers.get(sel);
        if (Motion.on()) v.animate().scaleX(v.getScaleX() * 0.97f).scaleY(v.getScaleY() * 0.97f).setDuration(Motion.SNAP).withEndAction(() -> { if (v.isAttachedToWindow()) place(); });
    }

    // ---- Touch: a drag follows the finger, a flick carries on, it settles on a game ----

    /** The covers take no touch of their own (not clickable): every touch on the strip comes here, and a vertical drag goes on to the page's scroll */
    @Override public boolean onTouchEvent(MotionEvent e) { return track(e); }

    private float step() {
        return carousel ? (big + small) / 2f + gap : small + gap;
    }

    private boolean track(MotionEvent e) {
        if (covers.isEmpty()) return false;
        if (tracker == null) tracker = VelocityTracker.obtain();
        tracker.addMovement(e);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = e.getX(); downY = e.getY();
                if (gliding) { halt(); dragging = true; getParent().requestDisallowInterceptTouchEvent(true); }
                else dragging = false;
                downPos = pos;
                detent = Math.round(Math.max(0, Math.min(covers.size() - 1, pos)));
                pressed = under(downX, downY) >= 0;
                removeCallbacks(longPress);
                if (pressed) postDelayed(longPress, ViewConfiguration.getLongPressTimeout());
                return true;
            case MotionEvent.ACTION_MOVE: {
                float dx = e.getX() - downX, dy = e.getY() - downY;
                if (!dragging && Math.abs(dx) > slop && Math.abs(dx) > Math.abs(dy)) {
                    dragging = true;
                    pressed = false;
                    removeCallbacks(longPress);
                    getParent().requestDisallowInterceptTouchEvent(true);
                    downX = e.getX();
                    downPos = pos;
                    dx = 0;
                }
                if (!dragging && Math.abs(dy) > slop) { pressed = false; removeCallbacks(longPress); }
                if (dragging) {
                    float p = downPos - dx / step(), last = covers.size() - 1;
                    if (p < 0) p = p / 3f;   // past an end the strip gives a little, then less
                    else if (p > last) p = last + (p - last) / 3f;
                    pos = p;
                    place();
                    detent();   // a tick each time the finger carries the strip to the next game
                    return true;
                }
                return false;
            }
            case MotionEvent.ACTION_UP: {
                removeCallbacks(longPress);
                if (dragging) {
                    tracker.computeCurrentVelocity(1000);
                    float vx = tracker.getXVelocity();
                    float v = Math.abs(vx) < minFling ? 0 : -vx / step();
                    finishDrag(HomeViews.settle(pos, v, covers.size()), v);
                    return true;
                }
                if (pressed && e.getEventTime() - e.getDownTime() < ViewConfiguration.getLongPressTimeout()) {
                    pressed = false;
                    int i = under(e.getX(), e.getY());
                    if (i == sel) { pressCover(); listener.tap(i); }   // its haptic is the tap's own (Play is the weighty one)
                    else if (i >= 0) { Haptics.play(this, Haptics.Word.CLICK); choose(i, true, true); }
                    return true;
                }
                pressed = false;
                return false;
            }
            case MotionEvent.ACTION_CANCEL:
                removeCallbacks(longPress);
                pressed = false;
                if (dragging) finishDrag(Math.round(Math.max(0, Math.min(covers.size() - 1, pos))), 0);
                return false;
            default:
                return dragging;
        }
    }

    private int detent = -1;   // the game a moving strip is nearest to: each new one is a TICK (a console's carousel clicks into place game by game)

    /** A TICK when the strip, moved by a finger or a flick, comes nearest to another game (Haptics' gap keeps a fast flick from buzzing) */
    private void detent() {
        if (covers.isEmpty()) return;
        int d = Math.round(Math.max(0, Math.min(covers.size() - 1, pos)));
        if (detent >= 0 && d != detent) Haptics.play(this, Haptics.Word.TICK);
        detent = d;
    }

    /** The finger is off: on to target from where the strip is, at the finger's own speed (v, games a second) */
    private void finishDrag(int target, float v) {
        dragging = false;
        if (tracker != null) { tracker.recycle(); tracker = null; }
        boolean changed = target != sel;
        int was = sel;
        sel = target;
        if (changed) arrive(was);
        if (Motion.on() && Math.abs(pos - target) > 0.001f) glide(v, FLICK_PULL, true);   // a flick ticks past each game it passes
        else { halt(); pos = target; place(); detent(); }
        describe();
        if (changed) listener.chosen(target, true);
    }

    /** The game whose cover is under a point of the strip, the nearer the chosen one first (they overlap while they move); -1 for none */
    private int under(float x, float y) {
        int best = -1;
        float bestD = Float.MAX_VALUE;
        for (int i = 0; i < covers.size(); i++) {
            View v = covers.get(i);
            if (v.getVisibility() != VISIBLE) continue;
            float s = big * v.getScaleX(), left = v.getLeft() + v.getTranslationX() + v.getPivotX() * (1 - v.getScaleX()), top = v.getTop() + v.getPivotY() * (1 - v.getScaleY());
            if (x >= left && x <= left + s && y >= top && y <= top + s) {
                float d = Math.abs(i - pos);
                if (d < bestD) { bestD = d; best = i; }
            }
        }
        return best;
    }

    // ---- TalkBack ----

    private void describe() {
        if (covers.isEmpty()) return;
        CharSequence d = listener.describe(sel);
        setContentDescription(d + ", " + (sel + 1) + " of " + covers.size());
    }

    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
        super.onInitializeAccessibilityNodeInfo(info);
        info.setClickable(true);
        info.setLongClickable(true);
        if (sel > 0) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD);
        if (sel < covers.size() - 1) info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD);
    }

    @Override public boolean performAccessibilityAction(int action, Bundle args) {
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD && sel < covers.size() - 1) { choose(sel + 1, true, true); return true; }
        if (action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD && sel > 0) { choose(sel - 1, true, true); return true; }
        if (action == AccessibilityNodeInfo.ACTION_CLICK && !covers.isEmpty()) { listener.tap(sel); return true; }
        if (action == AccessibilityNodeInfo.ACTION_LONG_CLICK && !covers.isEmpty()) { listener.hold(sel); return true; }
        return super.performAccessibilityAction(action, args);
    }

    @Override public CharSequence getAccessibilityClassName() { return android.widget.HorizontalScrollView.class.getName(); }

    @Override protected void onDetachedFromWindow() {
        rest();
        removeCallbacks(longPress);
        super.onDetachedFromWindow();
    }
}
