// GANUPI: the chosen game's cover behind every page (Home, All games, Settings, a game's page): over the whole window, blurred and under the theme's
// screen colour so the words stay clear. One view for the activity, just above the theme's own background, which the pages leave in place when they
// are built again (MainActivity.build keeps it): a page change does not touch it, only another game fades it over.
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

    private static String shownId;

    /** The game the backdrop shows now (its title ID), or null */
    public static String shown() { return shownId; }

    /** a's backdrop shows titleId's cover bm (null: none, it fades away); the same game again changes nothing. On the main thread */
    public static void set(Activity a, String titleId, Bitmap bm) {
        ImageView img = view(a);
        if (img == null) return;
        String id = bm == null ? null : titleId;
        boolean same = id == null ? shownId == null : id.equalsIgnoreCase(shownId);
        if (same && (id == null || img.getDrawable() != null)) return;
        shownId = id;
        img.animate().cancel();
        if (bm == null) { img.animate().alpha(0f).setDuration(180).withEndAction(() -> img.setImageDrawable(null)).start(); return; }
        if (img.getDrawable() == null || img.getAlpha() < 0.5f) { img.setAlpha(0f); img.setImageBitmap(bm); img.animate().alpha(1f).setDuration(260).start(); return; }
        img.animate().alpha(0.35f).setDuration(120).withEndAction(() -> { img.setImageBitmap(bm); img.animate().alpha(1f).setDuration(220).start(); }).start();
    }

    /** The game page: v is on it */
    public static void under(View v, String titleId, Bitmap bm) {
        if (v != null && v.getContext() instanceof Activity) set((Activity) v.getContext(), titleId, bm);
    }

    /** The activity's backdrop view, made once: in the content's frame, just above its first child (the theme's background) */
    private static ImageView view(Activity a) {
        View found = a.getWindow().getDecorView().findViewWithTag(TAG);
        if (found instanceof ImageView) return (ImageView) found;
        ViewGroup content = a.findViewById(android.R.id.content);
        if (content == null || content.getChildCount() == 0 || !(content.getChildAt(0) instanceof FrameLayout)) return null;
        FrameLayout f = (FrameLayout) content.getChildAt(0);
        ImageView img = new ImageView(a);
        img.setTag(TAG);
        img.setScaleType(ImageView.ScaleType.CENTER_CROP);
        img.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            float r = PUi.dp(a, 18);
            img.setRenderEffect(android.graphics.RenderEffect.createBlurEffect(r, r, android.graphics.Shader.TileMode.CLAMP));
        }
        int bg = PUi.col(a, R.color.bn_bg);
        img.setForeground(new ColorDrawable((0xB8 << 24) | (bg & 0xFFFFFF)));   // the theme's screen colour over it
        img.setAlpha(0f);
        shownId = null;
        f.addView(img, Math.min(1, f.getChildCount()), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        return img;
    }
}
