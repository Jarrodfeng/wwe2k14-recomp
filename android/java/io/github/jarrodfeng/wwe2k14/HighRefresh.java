// S112 SCROLLFEEL: a window asks Android for the screen's fastest display mode at its current size (preferredDisplayModeId, Android's own
// request). Without it, OPPO's refresh-rate service fills our app's empty request with its own 60 Hz (Session 100, runs s100ph5 / ph6:
// "Win preferred rateId=2, appReqFirst=false"; with GameActivity's request the panel ran 120: SurfaceFlinger activeMode 120 Hz, frames
// 8.4 ms apart). The launcher asks it for its own window (Jarrod, 2026-12-03: "The launcher should easily run at 120fps / the phones
// refresh rate"); it draws only on input or while something moves (mobile_main.cpp main loop), so a still page costs no frames. The
// Arena Viewer and the importer (ViewerActivity) ask the same (Jarrod, 2026-12-03 22:2x: "Arena Viewer window should also ask for the
// screens refresh rate, same for the importer"); GameActivity's 120 mode picks its mode with fastest() too (one rule, S112 review).
package io.github.jarrodfeng.wwe2k14;

import android.app.Activity;
import android.util.Log;
import android.view.Display;
import android.view.WindowManager;

final class HighRefresh {
    private HighRefresh() {}

    /** The screen's fastest mode at its current size (the current mode when none is faster). */
    static Display.Mode fastest(Activity activity) {
        Display display = activity.getWindowManager().getDefaultDisplay();
        Display.Mode now = display.getMode(), best = now;
        for (Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() == now.getPhysicalWidth() && m.getPhysicalHeight() == now.getPhysicalHeight()
                    && m.getRefreshRate() > best.getRefreshRate() + 0.5f) best = m;
        }
        return best;
    }

    /**
     * S115 DISPMODE (src/android_frame_rate.h): the slowest mode at the screen's current size whose refresh is a whole multiple of hz
     * (1 % slack: 59.94 counts as 60), or null when the screen has none.
     */
    static Display.Mode multipleOf(Activity activity, float hz) {
        Display display = activity.getWindowManager().getDefaultDisplay();
        Display.Mode now = display.getMode(), best = null;
        if (hz <= 0f) return null;
        for (Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() != now.getPhysicalWidth() || m.getPhysicalHeight() != now.getPhysicalHeight()) continue;
            float r = m.getRefreshRate() / hz;
            if (r < 0.99f || Math.abs(r - Math.round(r)) > 0.02f) continue;
            if (best == null || m.getRefreshRate() < best.getRefreshRate()) best = m;
        }
        return best;
    }

    /** Asks for the fastest mode on the activity's window; returns its refresh rate, 0 when the request failed. */
    static float ask(Activity activity, String who) {
        try {
            Display.Mode now = activity.getWindowManager().getDefaultDisplay().getMode(), best = fastest(activity);
            WindowManager.LayoutParams lp = activity.getWindow().getAttributes();
            lp.preferredDisplayModeId = best.getModeId();
            activity.getWindow().setAttributes(lp);
            Log.i("wwe2k14", who + ": asked for display mode " + best.getModeId() + " (" + best.getRefreshRate() + " Hz; now "
                    + now.getModeId() + ", " + now.getRefreshRate() + " Hz)");
            return best.getRefreshRate();
        } catch (Exception e) {
            Log.w("wwe2k14", who + ": display mode request failed", e);
            return 0f;
        }
    }
}
