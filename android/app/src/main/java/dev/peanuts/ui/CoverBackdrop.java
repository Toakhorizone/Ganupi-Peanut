// GANUPI: a game's cover behind a page (Home, the game page): over the whole page, blurred and under the theme's screen colour so its words stay clear
package dev.peanuts.ui;

import android.graphics.Bitmap;
import android.graphics.drawable.ColorDrawable;
import android.view.View;
import android.view.ViewGroup;
import android.view.ViewParent;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.ScrollView;

import dev.nxnative.android.R;

public final class CoverBackdrop {
    private static final String TAG = "ganupi.backdrop";
    private CoverBackdrop() {}

    /** Puts bm behind the page that holds v: in the nearest frame above v that holds a ScrollView (PUi.page's), just under that ScrollView */
    public static void under(View v, Bitmap bm) {
        if (v == null || bm == null) return;
        for (ViewParent p = v.getParent(); p != null; p = p.getParent()) {
            if (!(p instanceof FrameLayout)) continue;
            FrameLayout f = (FrameLayout) p;
            int at = -1;
            for (int i = 0; i < f.getChildCount(); i++) if (f.getChildAt(i) instanceof ScrollView) { at = i; break; }
            if (at < 0) continue;
            show(f, at, bm);
            return;
        }
    }

    /** f's backdrop (made once, at index at) shows bm, fading from the one it showed */
    static ImageView show(FrameLayout f, int at, Bitmap bm) {
        ImageView img = f.findViewWithTag(TAG);
        if (img == null || img.getParent() != f) {
            img = new ImageView(f.getContext());
            img.setTag(TAG);
            img.setScaleType(ImageView.ScaleType.CENTER_CROP);
            img.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            if (android.os.Build.VERSION.SDK_INT >= 31) {
                float r = PUi.dp(f.getContext(), 18);
                img.setRenderEffect(android.graphics.RenderEffect.createBlurEffect(r, r, android.graphics.Shader.TileMode.CLAMP));
            }
            int bg = PUi.col(f.getContext(), R.color.bn_bg);
            img.setForeground(new ColorDrawable((0xB8 << 24) | (bg & 0xFFFFFF)));   // the theme's screen colour over it
            img.setAlpha(0f);
            f.addView(img, Math.max(0, at), new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        ImageView v = img;
        v.animate().cancel();
        if (v.getDrawable() == null || v.getAlpha() < 0.5f) { v.setImageBitmap(bm); v.animate().alpha(1f).setDuration(260).start(); }
        else v.animate().alpha(0.35f).setDuration(120).withEndAction(() -> { v.setImageBitmap(bm); v.animate().alpha(1f).setDuration(220).start(); }).start();
        return v;
    }
}
