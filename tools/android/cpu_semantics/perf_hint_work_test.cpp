// S115 HEATCLOCK: src\perf_hint_work.h's reported work on made-up frames (run_dynres_test.ps1 builds it with the same rex shims).
// Checks: a 60 fps frame that waits for the vblank tick reports its work, not the 16.7 ms period; a render-host-bound frame reports the
// host's CPU; a frame with no fence wait reports its length; the result is never 0 or negative; 30 fps frames the same; the switch off
// reports the length (the pre-S115 behaviour).
#include <cmath>
#include <cstdio>

#include "../../../src/perf_hint_work.h"

static int failures = 0;
static void Check(bool ok, const char* what, double got) {
  std::printf("%s %s (got %.3f)\n", ok ? "ok:  " : "FAIL:", what, got);
  if (!ok) ++failures;
}
static bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }

int main() {
  using wwe2k14::perf_hint_work::WorkMs;
  double v = WorkMs(16.667, 12.0, -1.0, -1.0);
  Check(Near(v, 4.667), "60 fps frame waiting 12 ms for the tick reports 4.667 ms of work", v);
  v = WorkMs(16.667, 12.0, 15.0, -1.0);
  Check(Near(v, 15.0), "render host at 15 ms CPU: the host's CPU is reported", v);
  v = WorkMs(16.667, 12.0, 2.0, 9.0);
  Check(Near(v, 9.0), "record stage at 9 ms CPU: the longest stage is reported", v);
  v = WorkMs(16.667, 0.0, -1.0, -1.0);
  Check(Near(v, 16.667), "no fence wait measured: the frame's length", v);
  v = WorkMs(16.667, -3.0, -1.0, -1.0);
  Check(Near(v, 16.667), "a negative wait counts as none", v);
  v = WorkMs(16.667, 20.0, -1.0, -1.0);
  Check(Near(v, 0.1), "a wait longer than the frame: the 0.1 ms floor (a report must be positive)", v);
  v = WorkMs(33.333, 25.0, 6.0, -1.0);
  Check(Near(v, 8.333), "30 fps frame waiting 25 ms: 8.333 ms", v);
  v = WorkMs(40.0, 1.0, -1.0, -1.0);
  Check(Near(v, 39.0), "a late frame with little wait stays long (the system raises the clocks for it)", v);

  wwe2k14::perf_hint_work::Work work;
  v = work.Take(16.667, 12.0, -1.0);
  Check(Near(v, 4.667), "Work::Take with the switch on (default), host unknown here", v);
  cvar_wwe2k14_android_perf_hint_work = false;
  v = work.Take(16.667, 12.0, -1.0);
  Check(Near(v, 16.667), "Work::Take with --wwe2k14_android_perf_hint_work=false: the frame's length", v);

  std::printf(failures ? "perf_hint_work_test: %d FAILED\n" : "perf_hint_work_test: all passed\n", failures);
  return failures ? 1 : 0;
}
