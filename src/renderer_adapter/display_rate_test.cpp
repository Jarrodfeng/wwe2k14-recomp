// lane 168: the rate decision on planted readings. clang++ -std=c++17 -DWWE2K14_RATE_PURE -I src/renderer_adapter src/renderer_adapter/display_rate_test.cpp
#include <cstdio>
#include <limits>
#include "display_rate.h"

static int fails = 0;
static void Case(const char* name, double panel, int requested, uint32_t want_hz, bool want_tween, bool want_known) {
  const auto d = rdr_adapter::rate::Decide(panel, requested);
  const bool ok = d.pump_hz == want_hz && d.tween == want_tween && d.panel_known == want_known;
  std::printf("%s %-36s panel %8.2f requested %3d -> %u Hz tween %d known %d (%s)\n", ok ? "PASS" : "FAIL", name, panel, requested, d.pump_hz,
              d.tween, d.panel_known, d.why);
  if (!ok) ++fails;
}

static void Multiple(const char* name, double hz, double want, bool expect) {
  const bool got = rdr_adapter::rate::IsMultiple(hz, want);
  std::printf("%s %-46s %8.2f Hz / %3.0f -> multiple %d\n", got == expect ? "PASS" : "FAIL", name, hz, want, got);
  if (got != expect) ++fails;
}

int main() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  Case("60 Hz panel, 120 asked", 60.0, 120, 60, false, true);
  Case("59.94 Hz panel, 120 asked", 59.94, 120, 60, false, true);
  Case("120 Hz panel, 120 asked", 120.0, 120, 120, true, true);
  Case("119.88 Hz panel, 120 asked", 119.88, 120, 120, true, true);
  Case("144 Hz panel, 120 asked", 144.0, 120, 120, true, true);
  Case("144 Hz panel, UNCAPPED (144 asked)", 144.0, 144, 120, true, true);
  Case("90 Hz panel, 120 asked", 90.0, 120, 60, false, true);
  Case("60 setting on 120 Hz panel", 120.0, 60, 60, false, false);
  Case("unknown refresh (0): request kept", 0.0, 120, 120, true, false);
  Case("wrong read 5 Hz: unknown", 5.0, 120, 120, true, false);
  Case("wrong read 9999 Hz: unknown", 9999.0, 120, 120, true, false);
  Case("wrong read NaN: unknown", nan, 120, 120, true, false);
  Case("wrong read negative: unknown", -60.0, 120, 120, true, false);
  // S115 DISPMODE: IsMultiple, the panel reading against the declared rate (FrameRate asks for a display mode when it is false).
  Multiple("59.94 Hz panel, 60 declared", 59.94, 60, true);
  Multiple("ITEL 16.678 ms (59.96 Hz), 60 declared", 1000.0 / 16.678, 60, true);
  Multiple("ITEL 11.107 ms (90.03 Hz), 60 declared", 1000.0 / 11.107, 60, false);
  Multiple("r124 8.263 ms (121.02 Hz), 60 declared", 1000.0 / 8.263, 60, true);
  Multiple("8.2 ms (121.95 Hz, a 120 panel), 60 declared", 1000.0 / 8.2, 60, true);
  Multiple("8.2 ms (121.95 Hz, a 120 panel), 120 declared", 1000.0 / 8.2, 120, true);
  Multiple("120 Hz panel, 60 declared", 120.0, 60, true);
  Multiple("60 Hz panel, 120 declared", 60.0, 120, false);
  Multiple("144 Hz panel, 120 declared", 144.0, 120, false);
  Multiple("165 Hz panel, 60 declared", 165.0, 60, false);
  Multiple("72 Hz panel, 60 declared", 72.0, 60, false);
  Multiple("30 Hz reading, 60 declared", 30.0, 60, false);
  Multiple("0 reading, 60 declared", 0.0, 60, false);
  std::printf("%s\n", fails ? "FAILED" : "all passed");
  return fails;
}
