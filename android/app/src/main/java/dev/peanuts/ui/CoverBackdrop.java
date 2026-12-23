// GANUPI: the chosen game's cover behind every page (Home, All games, Settings, a game's page): over the whole window, blurred and under the theme's
// screen colour so the words stay clear. One view for the activity, just above the theme's own background, which the pages leave in place when they
// are built again (MainActivity.build keeps it): a page change does not touch it, only another game fades it over. Two pictures lie on each other: the new game's fades
// in over the one before, which stays whole under it, so the screen never dips to the bare ground in between (it blinked at every step); a game chosen while a fade runs
// waits for its end, and only the last one of several is shown. Each picture is blurred once and kept as a layer: a frame of the fade only mixes the two.
package dev.peanuts.ui;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.drawable.ColorDrawable;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;

import dev.nxnative.android.R;

public final class CoverBackdrop {
    public static final String TAG = "ganupi.backdrop";
    private CoverBackdrop() {}

    private static final int FADE = 300, OUT = 180;
    private static String shownId;
    private static String lastId;    // what set() showed last, for a page made again by itself (back)
    private static Bitmap last;
    private static Bitmap waiting;   // the picture to fade to when the running fade ends (shownId is its game already)
    private static boolean fading;
    private static int front;   // the picture on top (0 or 1)

    /** The game the backdrop shows now (its title ID), or null */
    public static String shown() { return shownId; }

    /** The game's cover is another one now: the next set() of it is taken as a new game's */
    static void changed(String titleId) { if (titleId.equalsIgnoreCase(shownId)) shownId = titleId + " "; }

    /** a's backdrop shows titleId's cover bm (null: none, it fades away); the same game again changes nothing. On the main thread */
    public static void set(Activity a, String titleId, Bitmap bm) {
        FrameLayout box = view(a);
        if (box == null) return;
        String id = bm == null ? null : titleId;
        boolean same = id == null ? shownId == null : id.equalsIgnoreCase(shownId);
        if (same && (id == null || waiting != null || top(box).getDrawable() != null)) return;
        shownId = id;
        lastId = id;
        last = bm;
        if (bm == null) {
            waiting = null;
            box.animate().cancel();
            box.animate().alpha(0f).setDuration(OUT).withEndAction(() -> { if (shownId == null) clear(box); }).start();
            return;
        }
        if (fading) { waiting = bm; return; }
        fade(box, bm);
    }

    private static ImageView top(FrameLayout box) { return (ImageView) box.getChildAt(front); }

    private static void clear(FrameLayout box) {
        fading = false;
        for (int i = 0; i < 2; i++) { ImageView v = (ImageView) box.getChildAt(i); v.animate().cancel(); v.setImageDrawable(null); }
    }

    /** bm fades in over what shows; then it is the one under the next */
    private static void fade(FrameLayout box, Bitmap bm) {
        ImageView shown = top(box), next = (ImageView) box.getChildAt(1 - front);
        if (shown.getDrawable() == null || box.getAlpha() == 0f) {   // nothing shows yet: the whole backdrop fades in
            next.setVisibility(View.INVISIBLE);
            shown.setAlpha(1f);
            shown.setVisibility(View.VISIBLE);
            shown.setImageBitmap(bm);
            box.animate().cancel();
            box.animate().alpha(1f).setDuration(FADE).withEndAction(null).start();
            return;
        }
        if (box.getAlpha() < 1f) { box.animate().cancel(); box.animate().alpha(1f).setDuration(OUT).withEndAction(null).start(); }   // it was on its way out
        front = 1 - front;
        shown.setZ(0f);   // the order by Z and the hidden one INVISIBLE: neither lays the window out, as moving or emptying a view would
        next.setZ(1f);
        next.setAlpha(0f);
        next.setImageBitmap(bm);
        next.setVisibility(View.VISIBLE);
        fading = true;
        next.animate().alpha(1f).setDuration(FADE).setInterpolator(Motion.LINEAR).withEndAction(() -> {
            if (!fading) return;   // cleared meanwhile
            fading = false;
            shown.setVisibility(View.INVISIBLE);   // whole under the new one: not drawn
            Bitmap more = waiting;
            waiting = null;
            if (more != null) fade(box, more);
        }).start();
    }

    /** The game page: v is on it */
    public static void under(View v, String titleId, Bitmap bm) {
        if (v != null && v.getContext() instanceof Activity) set((Activity) v.getContext(), titleId, bm);
    }

    /** The window was made again on a page that chooses no game (Settings, after another theme): the backdrop it had comes back; Home and a game's page set theirs */
    public static void back(Activity a) {
        if (last != null && a.getWindow().getDecorView().findViewWithTag(TAG) == null) set(a, lastId, last);
    }

    /** The activity's backdrop view, made once: in the content's frame, just above its first child (the theme's background) */
    private static FrameLayout view(Activity a) {
        View found = a.getWindow().getDecorView().findViewWithTag(TAG);
        if (found instanceof FrameLayout) return (FrameLayout) found;
        ViewGroup content = a.findViewById(android.R.id.content);
        if (content == null || content.getChildCount() == 0 || !(content.getChildAt(0) instanceof FrameLayout)) return null;
        FrameLayout f = (FrameLayout) content.getChildAt(0);
        FrameLayout box = new FrameLayout(a);
        box.setTag(TAG);
        box.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        for (int i = 0; i < 2; i++) box.addView(picture(a), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        box.setAlpha(0f);
        shownId = null;
        waiting = null;
        fading = false;
        front = 1;
        f.addView(box, Math.min(1, f.getChildCount()), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        return box;
    }

    private static ImageView picture(Activity a) {
        ImageView img = new ImageView(a);
        img.setScaleType(ImageView.ScaleType.CENTER_CROP);
        img.setOutlineProvider(null);   // no shadow from its place in Z
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            float r = PUi.dp(a, 18);
            img.setRenderEffect(android.graphics.RenderEffect.createBlurEffect(r, r, android.graphics.Shader.TileMode.CLAMP));
        }
        int bg = PUi.col(a, R.color.bn_bg);
        img.setForeground(new ColorDrawable((0xB8 << 24) | (bg & 0xFFFFFF)));   // the theme's screen colour over it
        return img;
    }
}
