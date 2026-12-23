// GANUPI: a page's scroll view. With a controller Android scrolls only until the focused view itself touches the window's edge: in All games the lowest row's cover
// ended at the bottom edge with its name and half its neon frame outside, and the way back up left the first row under the clock. Here the view that takes the
// focus gets room round it, about a cover's name below and the page's header above.
package dev.peanuts.ui;

import android.content.Context;
import android.graphics.Rect;
import android.view.ViewGroup;
import android.widget.ScrollView;

public final class PageScroll extends ScrollView {
    private static final int ABOVE = 88, BELOW = 72;   // dp

    public PageScroll(Context c) { super(c); }

    /**
     * The page ends foot px above the window's bottom, where a key bar stands, and fades out over the last dp. A long list ran on behind the bar, and its Play
     * lay over the switch of the row there. For a page whose room below its last row is its content's own padding (none of this view: the fade is drawn there)
     */
    void endAbove(int foot) {
        ViewGroup.MarginLayoutParams p = (ViewGroup.MarginLayoutParams) getLayoutParams();
        if (p.bottomMargin == foot) return;
        p.bottomMargin = foot;
        setLayoutParams(p);
        setVerticalFadingEdgeEnabled(true);
        setFadingEdgeLength(Math.round(20 * getResources().getDisplayMetrics().density));
    }

    @Override protected float getTopFadingEdgeStrength() { return 0; }

    @Override protected int computeScrollDeltaToGetChildRectOnScreen(Rect r) {
        if (getChildCount() == 0 || isInTouchMode()) return super.computeScrollDeltaToGetChildRectOnScreen(r);
        float d = getResources().getDisplayMetrics().density;
        int above = Math.round(ABOVE * d), below = Math.round(BELOW * d);
        if (r.height() + above + below > getHeight()) return super.computeScrollDeltaToGetChildRectOnScreen(r);   // a tall view: as Android does it
        Rect room = new Rect(r.left, Math.max(0, r.top - above), r.right, Math.min(getChildAt(0).getBottom() + getPaddingBottom(), r.bottom + below));
        return super.computeScrollDeltaToGetChildRectOnScreen(room);
    }
}
