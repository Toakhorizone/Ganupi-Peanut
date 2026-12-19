package dev.nxnative.android;

/**
 * Where the game's picture sits in the game view, normalized: the launcher's twin of the present's vka_fit_rect (dm/gfx/vk_android/vka_present_fit.h), so the
 * touch mapping (TouchControls, Native.touchLayout) and the drawn picture agree. Fit keeps the game's 16:9 at the largest size that fits; Stretch fills the view
 * (DM_VK_STRETCH); Picture size (DM_VK_PICTURE_SIZE, SIZE_MIN..100 %) shrinks either about its own aspect; the result sits at (px, py) of the free space
 * (0 left / top, 0.5 centred, 1 right / bottom; nxhost_picture_place). Pure Java: checked on the JVM (PictureFitJvmTest).
 */
final class PictureFit {
    private PictureFit() {}

    static final int SIZE_MIN = 50, SIZE_MAX = 100, SIZE_STEP = 5;

    /** A stored or typed size as the host reads it: 0 or above 100 = 100 (unset), below SIZE_MIN = SIZE_MIN (vka_fit_size) */
    static int size(int pct) { return pct <= 0 || pct > SIZE_MAX ? SIZE_MAX : Math.max(SIZE_MIN, pct); }

    /** The panel's slider (0..steps()) and the size it stands for, in SIZE_STEP % steps from SIZE_MIN */
    static int steps() { return (SIZE_MAX - SIZE_MIN) / SIZE_STEP; }
    static int sizeOfStep(int step) { return size(SIZE_MIN + Math.max(0, Math.min(steps(), step)) * SIZE_STEP); }
    static int stepOfSize(int pct) { return Math.round((size(pct) - SIZE_MIN) / (float) SIZE_STEP); }

    /** {x, y, w, h} of the picture in a w x h view, normalized to it */
    static float[] rect(int w, int h, float px, float py, boolean stretch, int sizePct) { return rect(w, h, px, py, stretch, sizePct, 16f / 9f); }

    /** The same for a picture shown at aspect (width / height): 16:9 as the game draws it, or DM_VK_PICTURE_ASPECT's (Game settings › Aspect ratio 4:3) */
    static float[] rect(int w, int h, float px, float py, boolean stretch, int sizePct, float aspect) { return rect(w, h, px, py, stretch, sizePct, aspect, false); }

    /** GANUPI: zoom (DM_VK_ZOOM, Zoom to fill): the picture covers the view, its overflow beyond the edges (pw or ph above 1, x or y below 0), as the present's
     *  vka_zoom_crop draws it: the part on screen has the view's shape, sized and placed as vka_fit_rect does, the rest beyond it */
    static float[] rect(int w, int h, float px, float py, boolean stretch, int sizePct, float aspect, boolean zoom) {
        float pw = 1, ph = 1;
        if (!(aspect > 0)) aspect = 16f / 9f;
        if (!stretch && zoom && w > 0 && h > 0) {
            if (w > h * aspect) ph = w / aspect / h; else pw = h * aspect / w;   // the picture's size covering the view
            float s = size(sizePct) / 100f;
            px = Math.max(0, Math.min(1, px)); py = Math.max(0, Math.min(1, py));
            float vx = (1 - s) * px, vy = (1 - s) * py;   // the part on screen: the view's shape at Picture size, placed as vka_fit_rect places it
            pw *= s; ph *= s;
            return new float[] {vx - (pw - s) / 2, vy - (ph - s) / 2, pw, ph};
        }
        if (!stretch && w > 0 && h > 0) { if (w > h * aspect) pw = h * aspect / w; else ph = w / aspect / h; }
        float s = size(sizePct) / 100f;
        pw *= s; ph *= s;
        px = Math.max(0, Math.min(1, px)); py = Math.max(0, Math.min(1, py));
        return new float[] {(1 - pw) * px, (1 - ph) * py, pw, ph};
    }
}
