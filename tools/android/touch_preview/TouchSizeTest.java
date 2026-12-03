// S114 lane PADSIZE: the per-control size of the touch controls on the PC (TouchSizeSlider.java, TouchPad.java): the
// slider's maths, where it goes (above the control, below near the top edge), that a size scales that control alone and
// multiplies the overall Size, that the touch area follows the drawn size, and the saved layout (round trip, old files
// read as 1, new lines an old build skips). Exit code 1 when a check fails. Built and run by tools/android/touch_preview.ps1.
//   java TouchSizeTest [WIDTH HEIGHT SIZE%]
import io.github.jarrodfeng.wwe2k14.TouchPad;
import io.github.jarrodfeng.wwe2k14.TouchSizeSlider;

public class TouchSizeTest {
    static int failures = 0;
    static void check(String what, boolean ok) {
        System.out.println((ok ? "ok    " : "FAIL  ") + what);
        if (!ok) failures++;
    }
    static boolean near(float a, float b, float tol) { return Math.abs(a - b) <= tol; }

    static float[] box(TouchPad t, String name) {
        for (Object[] o : t.boxes()) if (o[0].equals(name)) return (float[]) o[1];
        return null;
    }
    static float halfW(TouchPad t, String name) { float[] b = box(t, name); return (b[2] - b[0]) / 2; }

    /** A Painter that only counts calls (the drawing must run, with the slider, without throwing). */
    static final class Count implements TouchPad.Painter {
        int n;
        public void circle(float cx, float cy, float r, int argb, boolean fill, float stroke) { n++; }
        public void roundRect(float l, float t, float r, float b, float radius, int argb, boolean fill, float stroke) { n++; }
        public void line(float x0, float y0, float x1, float y1, int argb, float stroke) { n++; }
        public void text(String s, float cx, float cy, float size, int argb) { n++; }
    }

    public static void main(String[] args) {
        int w = args.length > 1 ? Integer.parseInt(args[0]) : 3168, h = args.length > 1 ? Integer.parseInt(args[1]) : 1440;
        int size = args.length > 2 ? Integer.parseInt(args[2]) : 100;

        // 1. The slider's maths.
        check("slider: left end 50%, middle 100%, right end 200%", TouchSizeSlider.kFromT(0) == 0.5f
                && TouchSizeSlider.kFromT(0.5f) == 1f && TouchSizeSlider.kFromT(1) == 2f);
        check("slider: snaps to exactly 100% near the middle", TouchSizeSlider.kFromT(0.51f) == 1f && TouchSizeSlider.kFromT(0.49f) == 1f);
        check("slider: past the ends stays in range", TouchSizeSlider.kFromT(-3) == 0.5f && TouchSizeSlider.kFromT(7) == 2f);
        check("slider: position <-> size round trip", near(TouchSizeSlider.tFromK(TouchSizeSlider.kFromT(0.8f)), 0.8f, 1e-4f)
                && near(TouchSizeSlider.tFromK(TouchSizeSlider.kFromT(0.2f)), 0.2f, 1e-4f));
        check("slider: a broken saved size reads as 100%, out of range is held in", TouchSizeSlider.clamp(Float.NaN) == 1f
                && TouchSizeSlider.clamp(9) == 2f && TouchSizeSlider.clamp(0.1f) == 0.5f);

        // 2. Where it goes: above the control, below when above would cross the top edge, inside the screen's sides.
        float u = 1000f;
        float[] up = TouchSizeSlider.place(400, 500, 600, 700, 2000, 1000, u);
        check("place: room above -> above, clear of the control", up[4] == 1f && up[3] < 500 && up[1] >= 0);
        float[] dn = TouchSizeSlider.place(400, 40, 600, 120, 2000, 1000, u);
        check("place: too close to the top -> below, clear of the control", dn[4] == 0f && dn[1] > 120 && dn[3] <= 1000);
        float[] edge = TouchSizeSlider.place(0, 500, 80, 580, 2000, 1000, u);
        check("place: at the left edge the slider stays on the screen", edge[0] >= 0 && near(edge[0], 0, 0.01f));
        float[] redge = TouchSizeSlider.place(1950, 500, 2000, 580, 2000, 1000, u);
        check("place: at the right edge the slider stays on the screen", near(redge[2], 2000, 0.01f));
        check("slider: the knob of a size is where a finger sets that size", near(TouchSizeSlider.kFromT(
                TouchSizeSlider.tAt(up, TouchSizeSlider.knobX(up, 1.5f))), 1.5f, 1e-3f));

        // 3. In the editor: a tap on a control shows its slider; sliding scales that control alone, live.
        TouchPad e = new TouchPad();
        e.layout(w, h, size, 70);
        float H = e.unit();
        float lsR = halfW(e, "LSTICK");
        float[] dpBox = box(e, "DPAD").clone(), ls0 = e.centre(TouchPad.LSTICK);
        e.startEdit();
        check("editor: nothing selected at the start", e.slider() == null && e.selectedControl() == -1);
        e.editDown(0, ls0[0], ls0[1]);
        e.editUp(0, ls0[0], ls0[1]);
        float[] s = e.slider();
        // (Above it; below on a screen where above would cover the edit buttons, check 9: the 1600 x 1450 fold.)
        check("editor: a tap on the left stick selects it and shows its slider clear of it", e.selectedControl() == TouchPad.LSTICK
                && s != null && (s[4] == 1f ? s[3] < ls0[1] - lsR : s[1] > ls0[1] + lsR));
        float cy = (s[1] + s[3]) / 2;
        check("editor: a finger on the slider is the slider (not a drag of the stick)", e.editDown(0, TouchSizeSlider.knobX(s, 1.3f), cy));
        check("editor: the stick took the size at once", near(e.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f)
                && near(halfW(e, "LSTICK"), lsR * 1.3f, 0.5f));
        float[] ls1 = e.centre(TouchPad.LSTICK);
        check("editor: sizing keeps the stick's centre", near(ls1[0], ls0[0], 0.5f) && near(ls1[1], ls0[1], 0.5f));
        float[] dpNow = box(e, "DPAD");
        check("editor: the other controls keep their size", dpNow[0] == dpBox[0] && dpNow[2] == dpBox[2] && e.controlSize(TouchPad.DPAD) == 1f);
        e.editMove(0, s[0] - 10 * H, cy);  // slid far past the left end
        check("editor: sliding live to the left end: 50%", e.controlSize(TouchPad.LSTICK) == 0.5f && near(halfW(e, "LSTICK"), lsR * 0.5f, 0.5f));
        e.editMove(0, TouchSizeSlider.knobX(s, 1.3f), cy);
        e.editUp(0, 0, 0);
        check("editor: lifting the finger keeps the size", near(e.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f));
        Count cnt = new Count();
        e.draw(cnt);
        check("editor: draws with the slider showing", cnt.n > 0);
        e.editDown(0, w / 2f, h * 0.9f);
        e.editUp(0, w / 2f, h * 0.9f);
        check("editor: a tap on nothing puts the slider away", e.slider() == null);

        // The face buttons are sized as one (they move as one): radii and spacing.
        float[] a0 = e.centre(TouchPad.A), y0 = e.centre(TouchPad.Y);
        float aR = halfW(e, "A"), gap0 = a0[1] - y0[1];
        e.editDown(0, a0[0], a0[1]);
        e.editUp(0, a0[0], a0[1]);
        check("editor: a tap on A selects the face buttons (A)", e.selectedControl() == TouchPad.A);
        e.setControlSize(TouchPad.B, 1.5f);
        float[] a1 = e.centre(TouchPad.A), y1 = e.centre(TouchPad.Y);
        check("editor: the face buttons grow together, spacing too", e.controlSize(TouchPad.A) == 1.5f && e.controlSize(TouchPad.Y) == 1.5f
                && near(halfW(e, "X"), aR * 1.5f, 0.5f) && near(a1[1] - y1[1], gap0 * 1.5f, 0.5f));

        // Near the top edge the slider goes below: START.
        float[] st = e.centre(TouchPad.START);
        e.editDown(0, st[0], st[1]);
        e.editUp(0, st[0], st[1]);
        float[] ss = e.slider();
        float[] stBox = box(e, "START");
        check("editor: START at the top: its slider below it", e.selectedControl() == TouchPad.START && ss != null && ss[4] == 0f
                && ss[1] > stBox[3]);

        // DONE keeps the sizes; the text names them; CANCEL puts them back.
        float[] done = e.editButtonCentre(TouchPad.EDIT_DONE);
        e.editDown(1, done[0], done[1]);
        check("editor: DONE", e.editUp(1, done[0], done[1]) == TouchPad.EDIT_DONE && e.moved());
        e.endEdit(true);
        String text = e.layoutText();
        System.out.print(text);
        check("saved: sizes written as SIZE lines", text.contains("\nSIZE LSTICK 1.3000\n") && text.contains("\nSIZE A 1.5000\n")
                && !text.contains("SIZE DPAD"));

        // 4. A build from before reads only 3-field lines whose first field is a control's name: SIZE is none of them.
        boolean skipped = true;
        for (String line : text.split("\n")) {
            String[] f = line.trim().split("\\s+");
            if (f.length != 3 || !f[0].equals("SIZE")) continue;
            for (Object[] o : e.boxes()) if (o[0].equals(f[0])) skipped = false;
        }
        check("saved: an old build skips the SIZE lines (no control is named SIZE)", skipped);

        // 5. The text in a fresh pad: the same sizes; the touch area follows the drawn size.
        TouchPad g = new TouchPad();
        g.setLayoutText(text);
        g.layout(w, h, size, 70);
        check("saved layout: sizes read back", near(g.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f) && near(g.controlSize(TouchPad.Y), 1.5f, 1e-3f)
                && near(halfW(g, "LSTICK"), lsR * 1.3f, 0.5f));
        TouchPad plain = new TouchPad();
        plain.layout(w, h, size, 70);
        float tx = ls0[0] + 1.6f * lsR, ty = ls0[1];  // past the plain stick's reach (1.5 x), inside the 1.3 x one's
        check("touch: the plain stick does not reach 1.6 radii out", !plain.down(0, tx, ty));
        check("touch: the 1.3 x stick does (its touch area follows its size)", g.down(0, tx, ty) && g.lx() > 0.99f);
        g.cancel();

        // 6. The overall Size multiplies the control's own size.
        TouchPad small = new TouchPad();
        small.setLayoutText(text);
        small.layout(w, h, 60, 70);
        check("overall Size x own size: 60% x 1.3", near(halfW(small, "LSTICK"), 0.135f * small.unit() * small.sizeUsed() / 100f * 1.3f, 0.6f));

        // 7. An old file (no SIZE lines) reads as 100% everywhere.
        TouchPad old = new TouchPad();
        old.setLayoutText("wwe2k14 touch layout 1\nLSTICK 0.1000 0.0000\n");
        old.layout(w, h, size, 70);
        boolean allOne = true;
        for (int id : new int[] {TouchPad.A, TouchPad.LSTICK, TouchPad.DPAD, TouchPad.LT, TouchPad.START}) allOne &= old.controlSize(id) == 1f;
        check("old layout: every size 100%, the place kept", allOne && near(old.centre(TouchPad.LSTICK)[0], ls0[0] + 0.1f * H, 0.5f));
        check("broken SIZE lines are skipped", setSizes("SIZE LSTICK x\nSIZE ZZ 1.5\nSIZE A NaN\n", w, h, size));

        // 8. CANCEL puts the sizes back; RESET clears them.
        g.startEdit();
        g.setControlSize(TouchPad.LSTICK, 2f);
        g.endEdit(false);
        check("editor: CANCEL puts the size back", near(g.controlSize(TouchPad.LSTICK), 1.3f, 1e-3f));
        g.startEdit();
        float[] reset = g.editButtonCentre(TouchPad.EDIT_RESET);
        g.editDown(0, reset[0], reset[1]);
        check("editor: RESET clears the sizes", g.editUp(0, reset[0], reset[1]) == TouchPad.EDIT_RESET && !g.moved()
                && g.controlSize(TouchPad.LSTICK) == 1f && g.controlSize(TouchPad.A) == 1f);
        g.endEdit(true);
        check("editor: after RESET + DONE the text is the bare header", g.layoutText().equals("wwe2k14 touch layout 1\n"));

        // 9. (S114 review) The slider never covers DONE / RESET / CANCEL: it is drawn over them and takes the touch first, and on
        // a phone the sticks and the d-pad sit just under the row of edit buttons (their slider above them reached into it).
        // The edit buttons' half sizes (0.1 x 0.05 units) are TouchPad.editButton's.
        for (int id : new int[] {TouchPad.LSTICK, TouchPad.RSTICK, TouchPad.DPAD, TouchPad.A, TouchPad.LT, TouchPad.RT, TouchPad.L3,
                TouchPad.R3, TouchPad.START, TouchPad.BACK}) {
            TouchPad v = new TouchPad();
            v.layout(w, h, size, 70);
            v.startEdit();
            float[] c = v.centre(id);
            v.editDown(0, c[0], c[1]);
            v.editUp(0, c[0], c[1]);
            float[] sl = v.slider();
            boolean clear = sl != null;
            float U = v.unit();
            for (int k = TouchPad.EDIT_DONE; k <= TouchPad.EDIT_CANCEL && clear; k++) {
                float[] bc = v.editButtonCentre(k);
                for (int i = -10; i <= 10; i++)
                    for (int j = -10; j <= 10; j++)
                        clear &= !TouchSizeSlider.hit(sl, bc[0] + i * 0.0099f * U, bc[1] + j * 0.00495f * U);
            }
            check("editor: the size slider of control " + id + " leaves DONE / RESET / CANCEL free", clear);
        }

        // 10. (S114 review) A slide to 200% and back keeps the control where it was: RT at 200% crosses the right edge and is held
        // on the screen meanwhile, but that hold is not kept as a new place when it shrinks again.
        TouchPad q = new TouchPad();
        q.layout(w, h, size, 70);
        float[] rt0 = q.centre(TouchPad.RT);
        q.startEdit();
        q.editDown(0, rt0[0], rt0[1]);
        q.editUp(0, rt0[0], rt0[1]);
        float[] rs = q.slider();
        float rcy = (rs[1] + rs[3]) / 2;
        q.editDown(0, TouchSizeSlider.knobX(rs, 1f), rcy);
        q.editMove(0, rs[2] + 10 * q.unit(), rcy);  // far past the right end: 200%
        boolean held = q.controlSize(TouchPad.RT) == 2f && q.centre(TouchPad.RT)[0] < rt0[0] - 1;
        q.editMove(0, TouchSizeSlider.knobX(rs, 1f), rcy);
        q.editUp(0, 0, 0);
        float[] rt1 = q.centre(TouchPad.RT);
        check("editor: RT slid to 200% (held on the screen) and back to 100% is where it was, not moved", held
                && q.controlSize(TouchPad.RT) == 1f && near(rt1[0], rt0[0], 0.5f) && near(rt1[1], rt0[1], 0.5f) && !q.moved());

        // 11. (S114 review) The finger on the slider keeps sizing the control it grabbed while another finger selects another one.
        TouchPad m = new TouchPad();
        m.layout(w, h, size, 70);
        float[] lc = m.centre(TouchPad.LSTICK), dc = m.centre(TouchPad.DPAD);
        m.startEdit();
        m.editDown(0, lc[0], lc[1]);
        m.editUp(0, lc[0], lc[1]);
        float[] ms = m.slider();
        float mcy = (ms[1] + ms[3]) / 2;
        m.editDown(0, TouchSizeSlider.knobX(ms, 1f), mcy);
        m.editDown(1, dc[0], dc[1]);  // a second finger on the d-pad (it becomes the selected control)
        m.editMove(0, TouchSizeSlider.knobX(ms, 1.5f), mcy);
        check("editor: the slider's finger sizes the control it grabbed, not one another finger selected since",
                near(m.controlSize(TouchPad.LSTICK), 1.5f, 1e-3f) && m.controlSize(TouchPad.DPAD) == 1f);

        System.out.println(failures == 0 ? "all size checks passed" : failures + " size check(s) failed");
        System.exit(failures == 0 ? 0 : 1);
    }

    static boolean setSizes(String text, int w, int h, int size) {
        TouchPad t = new TouchPad();
        t.setLayoutText(text);
        t.layout(w, h, size, 70);
        return !t.moved() && t.controlSize(TouchPad.LSTICK) == 1f && t.controlSize(TouchPad.A) == 1f;
    }
}
