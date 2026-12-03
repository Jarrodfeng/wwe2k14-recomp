// wwe2k14 Android port (S114 PADVIS, docs/research/s114/TOUCH_BRIEF.md item 6): the corner icon that shows / hides the touch controls
// on the menus and in the pause. Jarrod (2026-12-02 22:0x): "a low opacity bottom right corner controller icon in a circle, which you
// can tap to turn the virtual input touch controls on and off while on the menus". Our own drawing (a circle, a controller outline), over
// the game and above the touch controls; a tap on it never reaches the game or the controls, every other touch goes through.
// Where it would sit on one of the controls (the pause, or the menus with the controls shown) it moves to the nearest free spot along
// the bottom edge or up the right edge.
//
// What to show comes from the game library (src/touch_padvis.h, the rules in src/touch_padvis_core.h): poll() every overlay pass and on
// a tap; padOnScreen() tells it whether the controls are drawn (the menu touch acts only while they are not).
package io.github.jarrodfeng.wwe2k14;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

import java.util.List;

public final class PadToggle extends View {
    /** poll() bits (src/touch_padvis_core.h Vis). */
    public static final int PAD = 1, ICON = 2;

    // libmain.so (src/touch_padvis.h).
    static native int nativePadVis(boolean tap);
    static native void nativePadOnScreen(boolean on);

    /** What to show; without the game library (the standalone editor): the controls, no icon (as before). */
    static int poll(boolean tap) {
        try {
            return nativePadVis(tap);
        } catch (UnsatisfiedLinkError e) {
            return PAD;
        }
    }

    static void padOnScreen(boolean on) {
        try {
            nativePadOnScreen(on);
        } catch (UnsatisfiedLinkError ignored) {
        }
    }

    // Sizes in units of the screen's height (TouchPad's unit on a phone): the circle's radius, its gap from the edges, the clearance kept
    // from a control, the search step.
    static final float R = 0.042f, MARGIN = 0.02f, CLEAR = 0.012f, STEP = 0.01f;

    private final Runnable onTap;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rect = new RectF();
    private List<Object[]> boxes;  // the controls' boxes while they are drawn (TouchPad.boxes), else null
    private float cx = -1, cy = -1, r;
    private boolean shown, down;

    public PadToggle(Context context, Runnable onTap) {
        super(context);
        this.onTap = onTap;
        setFocusable(false);
        setVisibility(GONE);
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeJoin(Paint.Join.ROUND);
    }

    /** The overlay's pass: show the icon or not; controls = the drawn controls' boxes (null when they are not on the screen). */
    public void update(boolean icon, List<Object[]> controls) {
        boxes = controls;
        if (icon != shown) {
            shown = icon;
            down = false;
            setVisibility(shown ? VISIBLE : GONE);
        }
        if (shown && place()) invalidate();
    }

    // The bottom-right spot, or the nearest one along the bottom edge / up the right edge clear of every control. True when it moved.
    private boolean place() {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0 || h > w) return false;
        float unit = Math.min(h, w / TouchPad.kMinAspect);
        r = R * unit;
        float x0 = w - (MARGIN * unit + r), y0 = h - (MARGIN * unit + r), step = STEP * unit, nx = x0, ny = y0;
        for (int k = 0; k * step < w / 2f; k++) {
            if (free(x0 - k * step, y0, unit)) { nx = x0 - k * step; break; }
            if (y0 - k * step > r && free(x0, y0 - k * step, unit)) { ny = y0 - k * step; break; }
        }
        boolean moved = nx != cx || ny != cy;
        cx = nx;
        cy = ny;
        return moved;
    }

    private boolean free(float x, float y, float unit) {
        if (boxes == null) return true;
        float e = r + CLEAR * unit;
        for (Object[] b : boxes) {
            float[] p = (float[]) b[1];
            if (x - e < p[2] && p[0] < x + e && y - e < p[3] && p[1] < y + e) return false;
        }
        return true;
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        place();
    }

    private boolean inside(float x, float y) {
        float dx = x - cx, dy = y - cy, reach = r * 1.25f;
        return cx >= 0 && dx * dx + dy * dy <= reach * reach;
    }

    // A finger that goes down on the icon is the icon's until it lifts (a tap when it lifts on it); any other touch goes through.
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (!shown) return false;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                down = inside(e.getX(), e.getY());
                if (down) invalidate();
                return down;
            case MotionEvent.ACTION_UP:
                if (down) {
                    down = false;
                    invalidate();
                    if (inside(e.getX(), e.getY())) onTap.run();
                    return true;
                }
                return false;
            case MotionEvent.ACTION_CANCEL:
                if (down) invalidate();
                down = false;
                return true;
            default:
                return down;
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (!shown || cx < 0 || getHeight() > getWidth()) return;
        // The circle: dark, low opacity, a light rim (brighter while pressed).
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(down ? 0x70000000 : 0x48000000);
        canvas.drawCircle(cx, cy, r, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(r * 0.07f);
        paint.setColor(down ? 0xC0FFFFFF : 0x80FFFFFF);
        canvas.drawCircle(cx, cy, r, paint);
        // The controller: a rounded body with two grips, a d-pad cross on the left, two buttons on the right.
        int ink = down ? 0xE0FFFFFF : 0xA0FFFFFF;
        float bw = r * 0.62f, bh = r * 0.30f, by = cy - r * 0.06f;
        paint.setColor(ink);
        paint.setStrokeWidth(r * 0.08f);
        rect.set(cx - bw, by - bh, cx + bw, by + bh);
        canvas.drawRoundRect(rect, bh, bh, paint);
        float gx = bw * 0.62f, gr = r * 0.17f, gy = by + bh * 0.85f;
        canvas.drawCircle(cx - gx, gy, gr, paint);
        canvas.drawCircle(cx + gx, gy, gr, paint);
        float dx = cx - bw * 0.48f, d = r * 0.11f;
        canvas.drawLine(dx - d, by, dx + d, by, paint);
        canvas.drawLine(dx, by - d, dx, by + d, paint);
        paint.setStyle(Paint.Style.FILL);
        float ax = cx + bw * 0.42f, dot = r * 0.055f;
        canvas.drawCircle(ax - r * 0.08f, by + r * 0.05f, dot, paint);
        canvas.drawCircle(ax + r * 0.08f, by - r * 0.05f, dot, paint);
    }
}
