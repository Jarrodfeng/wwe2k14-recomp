// S114 MS_UISLIDER: unit of src\mouse_ui_gauge.h (the OPTIONS gauges under the mouse: the bar's fraction, the goal word, the
// seek against a modelled gauge). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_ui_gauge_unit.ps1
#include "../../src/mouse_ui_gauge.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace g = wwe2k14::mouse_ui_gauge;

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

// A modelled gauge as sub_82B3BBD0 draws it: value 0 hides the fill (fraction 0), else the fill's width is full x value / max
// of the track's (full < 1 = a track wider than the full fill). A press lands `lag` fills later; LEFT / RIGHT clamp at the ends
// (the pages clamp their sliders); `deaf` = the page ignores the presses.
struct Gauge {
  int max = 10, value = 5;
  float full = 1.0f;
  int lag = 2;
  bool deaf = false;
  std::vector<std::pair<int, int>> pending;  // (fill due, +1 / -1)
  float Fill() const { return value == 0 ? 0.0f : full * float(value) / float(max); }
};

struct Result {
  int value = 0, presses = 0, fills = 0;
  bool done = false;
};

// Runs the seek on the gauge, one call a fill, a press allowed every 3rd fill (the step's gap); `retarget` at fill `at`.
static Result Run(Gauge& gg, g::Seek& s, float target, int limit = 600, int at = -1, float retarget = -1) {
  Result r;
  for (int f = 0; f < limit; ++f) {
    for (auto it = gg.pending.begin(); it != gg.pending.end();) {
      if (it->first <= f) {
        if (!gg.deaf) gg.value = std::max(0, std::min(gg.max, gg.value + it->second));
        it = gg.pending.erase(it);
      } else {
        ++it;
      }
    }
    if (f == at) target = retarget;
    const g::Act a = g::Next(s, target, gg.Fill(), f % 3 == 0);
    if (a == g::Act::Done) {
      r.done = true;
      r.fills = f;
      break;
    }
    if (a == g::Act::Left || a == g::Act::Right) {
      ++r.presses;
      gg.pending.push_back({f + gg.lag, a == g::Act::Right ? 1 : -1});
    }
  }
  r.value = gg.value;
  return r;
}

int main(int argc, char** argv) {
  // --plant no_band: the arrow hit without its row band (the rule before S114 ARROWROW): the run 006 case below must fail
  const bool plant_no_band = argc > 2 && std::string(argv[1]) == "--plant" && std::string(argv[2]) == "no_band";
  // The bar's fraction and hit.
  CHECK(g::TrackFraction(100, 300, 150) == 0.25f);
  CHECK(g::TrackFraction(100, 300, 50) == 0.0f);
  CHECK(g::TrackFraction(100, 300, 400) == 1.0f);
  CHECK(g::TrackFraction(100, 100, 150) == 0.0f);
  CHECK(g::OnTrack(100, 200, 300, 210, 95, 205));    // within the side pad
  CHECK(g::OnTrack(100, 200, 300, 210, 200, 195));   // within the top pad
  CHECK(!g::OnTrack(100, 200, 300, 210, 80, 205));
  CHECK(!g::OnTrack(100, 200, 300, 210, 200, 230));
  CHECK(g::FillFraction(200, 100) == 0.5f);
  CHECK(g::FillFraction(0, 100) == 0.0f);

  // S114 ARROWS review: the rows' arrows are the game's own glyphs (18 x 18 in the layout records), hit on their drawn box with a
  // small pad; nothing outside it (the S67 zones reached 28 units into the value text's neighbours and 12 into the text itself).
  CHECK(std::string(g::kArrowLName) == "corsor01L_c_1" && std::string(g::kArrowRName) == "corsor01R_c_1");
  CHECK(g::OnArrow(500, 200, 518, 218, 197, 221, 509, 209));
  CHECK(g::OnArrow(500, 200, 518, 218, 197, 221, 500 - g::kArrowPad + 1, 209));  // within the pad
  CHECK(!g::OnArrow(500, 200, 518, 218, 197, 221, 518 + g::kArrowPad + 1, 209));  // the value text beside it
  CHECK(!g::OnArrow(500, 200, 518, 218, 197, 221, 509, 218 + g::kArrowPad + 1));  // the next row
  CHECK(!g::OnArrow(500, 200, 500, 218, 197, 221, 500, 209));                     // a box with no width: not drawn
  // S114 ARROWROW, run 006 (MATCH RULES page 1): rows at y 234 / 258 / 282 / 306, row 0's band [222, 246), row 1's [246, 270);
  // the cursor on row 1, its right arrow drawn about (1046, 240) - (1082, 276) (its top at most 240: the run's click at y 234 hit
  // it through the pad). A click at row 0's height on the arrow's x is row 0's, never row 1's arrow; on row 1's height it is.
  {
    const float x0 = 1046, y0 = 240, x1 = 1082, y1 = 276;
    // row 1 of the page's 4 rows, its band as OnListStep builds it (UiListHit hands OnArrow g::ArrowBand)
    const g::ArrowBandY row1 = g::ArrowBand(1, 4, 246, 270);
    const float by0 = plant_no_band ? -g::kOpenBand : row1.y0, by1 = plant_no_band ? g::kOpenBand : row1.y1;
    CHECK(!g::OnArrow(x0, y0, x1, y1, by0, by1, 1064, 234));  // row 0's line: not row 1's arrow
    CHECK(!g::OnArrow(x0, y0, x1, y1, by0, by1, 1064, 245));  // just above row 1's band
    CHECK(g::OnArrow(x0, y0, x1, y1, by0, by1, 1064, 258));   // row 1's own arrow
    CHECK(g::OnArrow(x0, y0, x1, y1, by0, by1, 1064, 246));   // the band's first line
    CHECK(!g::OnArrow(x0, y0, x1, y1, by0, by1, 1064, 270));  // row 2's band
    // The list's first / last row: the open side keeps the arrow's whole padded box
    CHECK(g::OnArrow(1046, 216, 1082, 252, -g::kOpenBand, 246, 1064, 212));
    CHECK(!g::OnArrow(1046, 216, 1082, 252, -g::kOpenBand, 246, 1064, 248));
    // The band per row (ArrowBand, run 006's rows [222, 246) [246, 270) [270, 294) [294, 318)): an inner row its own band; the
    // first row open above, the last open below, a one-row list open both ways.
    CHECK(row1.y0 == 246 && row1.y1 == 270);
    const g::ArrowBandY row0 = g::ArrowBand(0, 4, 222, 246), row3 = g::ArrowBand(3, 4, 294, 318), only = g::ArrowBand(0, 1, 222, 246);
    CHECK(row0.y0 == -g::kOpenBand && row0.y1 == 246);
    CHECK(row3.y0 == 294 && row3.y1 == g::kOpenBand);
    CHECK(only.y0 == -g::kOpenBand && only.y1 == g::kOpenBand);
  }

  // The goal word round trip; a dead goal is the zero word.
  {
    const g::Goal in{0x4012AB30u, 6, 0.7f, true};
    const g::Goal out = g::Unpack(g::Pack(in));
    CHECK(out.live && out.list == in.list && out.item == 6 && std::fabs(out.fraction - 0.7f) < 1e-4f);
    CHECK(g::Pack(g::Goal{}) == 0);
    CHECK(!g::Unpack(0).live);
    CHECK(g::Pack({0x4012AB30u, 300, 0.5f, true}) == 0);  // a row past the word's 8 bits is no goal
    CHECK(g::Unpack(g::Pack({1, 0, 1.0f, true})).fraction == 1.0f);
  }

  // SOUND 0..10: a click at 0.83 of the bar from 5 lands on 8.
  {
    Gauge gg;
    g::Seek s;
    const Result r = Run(gg, s, 0.83f);
    CHECK(r.done && r.value == 8 && r.presses == 3);
  }
  // BALANCING 0..100 in 5s (20 steps): 0.12 from 10 lands on 2 (0.10, the nearest).
  {
    Gauge gg{20, 10};
    g::Seek s;
    const Result r = Run(gg, s, 0.12f);
    CHECK(r.done && r.value == 2 && r.presses == 8);
  }
  // From 0 (the fill hidden) to 0.31: 3.
  {
    Gauge gg{10, 0};
    g::Seek s;
    const Result r = Run(gg, s, 0.31f);
    CHECK(r.done && r.value == 3);
  }
  // Already there: no press.
  {
    Gauge gg{10, 10};
    g::Seek s;
    const Result r = Run(gg, s, 1.0f);
    CHECK(r.done && r.value == 10 && r.presses == 0);
  }
  // The track wider than the full fill (0.9): the far end still reaches the maximum, and the press past it (nothing moves)
  // ends the seek after the wait.
  {
    Gauge gg{10, 7, 0.9f};
    g::Seek s;
    const Result r = Run(gg, s, 1.0f);
    CHECK(r.done && r.value == 10 && r.presses == 4);
  }
  // A page that takes no press: one press, then the wait gives up.
  {
    Gauge gg;
    gg.deaf = true;
    g::Seek s;
    const Result r = Run(gg, s, 0.0f);
    CHECK(r.done && r.value == 5 && r.presses == 1 && r.fills > g::kWaitFills);
  }
  // A drag: the goal moves from 0.9 to 0.2 mid-seek; the seek follows it.
  {
    Gauge gg;
    g::Seek s;
    const Result r = Run(gg, s, 0.9f, 600, 7, 0.2f);
    CHECK(r.done && r.value == 2);
  }
  // A goal just past the first tolerance but inside half a step: at most one press there and back, ending on the start.
  {
    Gauge gg;
    g::Seek s;
    const Result r = Run(gg, s, 0.53f);
    CHECK(r.done && r.value == 5 && r.presses <= 2);
  }
  // The step learned on one goal serves the next on the same seek (a second click on the row): 0.47 from 5 is no press.
  {
    Gauge gg;
    g::Seek s;
    Run(gg, s, 0.9f);
    CHECK(gg.value == 9);
    const Result r = Run(gg, s, 0.87f);
    CHECK(r.done && r.value == 9 && r.presses == 0);
  }
  // No press outside the gap: may_press false never presses.
  {
    g::Seek s;
    CHECK(g::Next(s, 1.0f, 0.5f, false) == g::Act::None);
    CHECK(s.presses == 0 && s.at_press < 0);
    CHECK(g::Next(s, 1.0f, 0.5f, true) == g::Act::Right);
  }

  // Review (S114 MS_UISLIDER): the game thread keeps one Seek per row (Follow) across goals, as a drag sends them: each move
  // after the last goal was reached is a new goal on the same row. A goal inside half a step of the value presses nothing
  // (a seek reset after every goal knew no step and pressed there and back on every such move).
  {
    Gauge gg;
    g::Seek s;
    g::Follow(s, 0x4012AB30u, 2);
    Run(gg, s, 0.6f);
    CHECK(gg.value == 6);
    int presses = 0;
    for (const float goal : {0.64f, 0.635f, 0.645f, 0.63f, 0.56f}) {
      g::Follow(s, 0x4012AB30u, 2);
      presses += Run(gg, s, goal).presses;
    }
    CHECK(gg.value == 6 && presses == 0);
    g::Follow(s, 0x4012AB30u, 3);  // another row: its own step, learned again
    CHECK(s.step == 0 && s.item == 3);
  }
  // A kept step that is wrong for the gauge (a page at the same address and row, another range) is learned again from the
  // next move: 0.64 from 6 of 10 with a kept step of 0.05 ends on 6 (one press there and back at most), not on 7.
  {
    Gauge gg{10, 6};
    g::Seek s;
    g::Follow(s, 0x4012AB30u, 2);
    s.step = 0.05f;
    const Result r = Run(gg, s, 0.64f);
    CHECK(r.done && r.value == 6 && r.presses <= 2);
  }
  // A seek ended with a press outstanding (the row lost the cursor) drops that press: a later goal on the row after the
  // player moved the value two steps does not take those two steps as the step.
  {
    Gauge gg;
    g::Seek s;
    g::Follow(s, 0x4012AB30u, 2);
    CHECK(g::Next(s, 0.9f, gg.Fill(), true) == g::Act::Right);
    g::End(s);
    CHECK(s.at_press < 0 && s.waits == 0);
    gg.value = 7;  // the player's two presses
    g::Follow(s, 0x4012AB30u, 2);
    const Result r = Run(gg, s, 0.9f);
    CHECK(r.done && r.value == 9 && s.step > 0.09f && s.step < 0.11f);
  }

  if (failures) {
    std::printf("mouse_ui_gauge_unit: %d FAILED\n", failures);
    return 1;
  }
  std::printf("mouse_ui_gauge_unit: all passed\n");
  return 0;
}
