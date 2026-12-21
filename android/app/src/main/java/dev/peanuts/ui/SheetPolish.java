package dev.peanuts.ui;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

import dev.nxnative.android.R;

/**
 * GANUPI: rows the in-game panel and a dialog of the launcher share (the overlay's: Overlay.rows, HudSettings.rows), drawn in the dialog as its own blocks (Sheet): a
 * check box is a line with a switch at its end, a row of radio buttons one track as Sheet.tabs, a label a heading over its control. What PanelPolish is for the panel:
 * it changes looks only, never behaviour, and takes no view away. The plain ones stood against each other (owner 2026-12-21)
 */
public final class SheetPolish {
    private SheetPolish() {}

    public static void apply(LinearLayout box) {
        Context c = box.getContext();
        for (int i = 0; i < box.getChildCount(); i++) {
            View v = box.getChildAt(i);
            boolean first = i == 0;
            if (v instanceof RadioGroup) track(c, (RadioGroup) v);
            else if (v instanceof CheckBox) line(c, (CheckBox) v, first);
            else if (v instanceof TextView && !v.isClickable()) heading(c, (TextView) v, first);
        }
    }

    private static LinearLayout.LayoutParams wide(View v, int topDp) {
        LinearLayout.LayoutParams lp = v.getLayoutParams() instanceof LinearLayout.LayoutParams ? (LinearLayout.LayoutParams) v.getLayoutParams() : PUi.fill();
        lp.width = ViewGroup.LayoutParams.MATCH_PARENT;
        lp.topMargin = PUi.dp(v.getContext(), topDp);
        v.setLayoutParams(lp);
        return lp;
    }

    private static void heading(Context c, TextView t, boolean first) {
        t.setTextSize(15);
        t.setTypeface(PUi.face(600));
        t.setTextColor(PUi.col(c, R.color.bn_text));
        wide(t, first ? 0 : 18);
    }

    private static void track(Context c, RadioGroup g) {
        g.setOrientation(LinearLayout.HORIZONTAL);
        int p = PUi.dp(c, 3);
        g.setPadding(p, p, p, p);
        g.setBackground(ThemeParts.surface(c, ThemeParts.Part.PILL, PUi.col(c, R.color.bn_tint), PUi.dp(c, 14), PUi.col(c, R.color.bn_card_stroke), PUi.dp(c, 1)));
        for (int i = 0; i < g.getChildCount(); i++) {
            if (!(g.getChildAt(i) instanceof RadioButton)) continue;
            RadioButton b = (RadioButton) g.getChildAt(i);
            b.setButtonDrawable(null);
            b.setGravity(Gravity.CENTER);
            b.setMaxLines(1);
            b.setTextSize(14);
            b.setTypeface(PUi.face(700));
            b.setMinHeight(PUi.dp(c, 40));
            b.setMinimumHeight(PUi.dp(c, 40));
            b.setPadding(PUi.dp(c, 10), 0, PUi.dp(c, 10), 0);
            b.setTextColor(new ColorStateList(new int[][] {{android.R.attr.state_checked}, {}}, new int[] {PUi.col(c, R.color.bn_on_banana), PUi.col(c, R.color.bn_text_2)}));
            StateListDrawable bg = new StateListDrawable();
            bg.addState(new int[] {android.R.attr.state_checked}, ThemeParts.surface(c, ThemeParts.Part.PRIMARY, PUi.col(c, R.color.bn_banana), PUi.dp(c, 11), 0, 0));
            bg.addState(new int[] {}, PUi.round(Color.TRANSPARENT, PUi.dp(c, 11), 0, 0));
            b.setBackground(bg);
            b.setLayoutParams(new RadioGroup.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        }
        wide(g, 6);
    }

    private static void line(Context c, CheckBox b, boolean first) {
        b.setButtonDrawable(null);
        b.setBackground(null);
        b.setTextSize(15);
        StateListDrawable sw = new StateListDrawable();
        sw.addState(new int[] {android.R.attr.state_checked}, toggle(c, true));
        sw.addState(new int[] {}, toggle(c, false));
        b.setCompoundDrawablesRelativeWithIntrinsicBounds(null, null, sw, null);
        b.setCompoundDrawablePadding(PUi.dp(c, 12));
        b.setPaddingRelative(0, 0, 0, 0);
        b.setMinHeight(PUi.dp(c, 44));
        b.setMinimumHeight(PUi.dp(c, 44));
        wide(b, 0);
    }

    /** A switch as the app's settings rows have it: a capsule, the theme's green when on, and a white pill */
    private static Drawable toggle(Context c, boolean on) {
        int w = PUi.dp(c, 52), h = PUi.dp(c, 26), in = PUi.dp(c, 3);
        GradientDrawable track = PUi.round(PUi.col(c, on ? R.color.bn_leaf : R.color.bn_card_stroke), h / 2f, 0, 0), pill = PUi.round(on ? 0xFFFFFFFF : 0xFFD5D8DD, h / 2f, 0, 0);
        track.setSize(w, h);
        LayerDrawable l = new LayerDrawable(new Drawable[] {track, pill});
        int slide = PUi.dp(c, 16);
        l.setLayerInset(1, on ? slide : in, in, on ? in : slide, in);
        return l;
    }
}
