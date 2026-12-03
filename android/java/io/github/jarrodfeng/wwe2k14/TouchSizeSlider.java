// wwe2k14 Android port (S114 lane PADSIZE, Jarrod 2026-12-02: "a little slider that appears above the input (or below if
// too close to the top bounds of the screen) that you can slide to adjust size"): the per-control size slider of the
// touch controls' edit mode. Plain Java with no Android types (TouchPad's rule), so tools/android/touch_preview checks it
// on the PC (TouchSizeTest.java).
//
// A control's own size k multiplies the launcher's overall Size: drawn radius = default * Size * k, and the touch area is
// the drawn shape (TouchPad.Control.hit reads the same radius). k runs from kMin to kMax; the slider is logarithmic so
// 100% sits in the middle and halving / doubling are the same distance; near 100% it snaps to exactly 1 so a player can
// put a control back to its plain size by feel.
package io.github.jarrodfeng.wwe2k14;

public final class TouchSizeSlider {
    private TouchSizeSlider() {}

    public static final float kMin = 0.5f, kMax = 2f;
    /** Within this of 1 (as a factor) the slider snaps to exactly 1. */
    static final float kSnap = 0.04f;

    // The slider's shape in layout units (TouchPad.unit): half width, half height, the gap to the control, the label's
    // part on the left.
    static final float kHalfW = 0.22f, kHalfH = 0.035f, kGap = 0.03f, kLabelW = 0.1f;

    /** A saved or computed size kept in range (not finite = 1). */
    public static float clamp(float k) {
        if (!Float.isFinite(k)) return 1f;
        return Math.max(kMin, Math.min(kMax, k));
    }

    /** Slider position t (0..1) -> size: 2^(2t - 1) (0.5 at the left, 1 in the middle, 2 at the right), snapped near 1. */
    public static float kFromT(float t) {
        t = Math.max(0f, Math.min(1f, t));
        float k = (float) Math.pow(2.0, 2.0 * t - 1.0);
        if (Math.abs(k - 1f) < kSnap) k = 1f;
        return clamp(k);
    }

    /** Size -> slider position t (0..1); the inverse of kFromT away from the snap. */
    public static float tFromK(float k) {
        k = clamp(k);
        float t = (float) ((Math.log(k) / Math.log(2.0) + 1.0) / 2.0);
        return Math.max(0f, Math.min(1f, t));
    }

    /**
     * Where the slider goes for a control whose box is (l, t, r, b) on a w x h screen: {left, top, right, bottom, above}
     * (above = 1 when it sits above the control, 0 below). Above the control unless that would cross the top edge, then
     * below; centred on the control and held inside the screen's sides (and its bottom, for a control taller than the
     * room under it).
     */
    public static float[] place(float l, float t, float r, float b, float w, float h, float unit) {
        return place(l, t, r, b, w, h, unit, false);
    }

    /** As above; below = under the control even with room above (TouchPad: when above would cover its edit buttons). */
    public static float[] place(float l, float t, float r, float b, float w, float h, float unit, boolean below) {
        float hw = kHalfW * unit, hh = kHalfH * unit, gap = kGap * unit;
        float cx = Math.max(hw, Math.min(w - hw, (l + r) / 2));
        float cy = t - gap - hh;
        float above = 1f;
        if (below || cy - hh < 0) {
            cy = Math.min(h - hh, b + gap + hh);
            above = 0f;
        }
        return new float[] {cx - hw, cy - hh, cx + hw, cy + hh, above};
    }

    /** True when (x, y) is on the slider (a finger's reach: a little past its ends, a slider-height above and below). */
    public static boolean hit(float[] s, float x, float y) {
        float hh = (s[3] - s[1]) / 2;
        return x >= s[0] - hh && x <= s[2] + hh && y >= s[1] - hh && y <= s[3] + hh;
    }

    // The track: right of the label, inset by the knob's radius at the right end.
    static float trackL(float[] s) { float hh = (s[3] - s[1]) / 2; return s[0] + (s[2] - s[0]) * (kLabelW / (2 * kHalfW)) + hh; }
    static float trackR(float[] s) { float hh = (s[3] - s[1]) / 2; return s[2] - hh; }

    /** The slider position t (0..1) under a finger at x. */
    public static float tAt(float[] s, float x) {
        float a = trackL(s), z = trackR(s);
        return z > a ? Math.max(0f, Math.min(1f, (x - a) / (z - a))) : 0.5f;
    }

    /** The x of the knob for size k (for the checks and the drawing). */
    public static float knobX(float[] s, float k) {
        float a = trackL(s), z = trackR(s);
        return a + (z - a) * tFromK(k);
    }

    /** Draws the slider: a dark pill, the size in percent on the left, the track with a mark at 100%, the knob. */
    public static void draw(TouchPad.Painter p, float[] s, float k, float stroke) {
        float hh = (s[3] - s[1]) / 2, cy = (s[1] + s[3]) / 2;
        p.roundRect(s[0], s[1], s[2], s[3], hh, 0xE62A2D33, true, 0);
        p.roundRect(s[0], s[1], s[2], s[3], hh, 0xE6FFFFFF, false, stroke);
        float a = trackL(s), z = trackR(s);
        p.text(Math.round(k * 100) + "%", (s[0] + a - hh) / 2 + hh * 0.3f, cy, hh * 0.95f, 0xFFFFFFFF);
        p.line(a, cy, z, cy, 0x99FFFFFF, stroke * 1.4f);
        float mid = (a + z) / 2;
        p.line(mid, cy - hh * 0.45f, mid, cy + hh * 0.45f, 0x99FFFFFF, stroke);
        float kx = knobX(s, k);
        p.line(a, cy, kx, cy, 0xFFFFD54A, stroke * 1.8f);
        p.circle(kx, cy, hh * 0.7f, 0xFFFFD54A, true, 0);
    }
}
