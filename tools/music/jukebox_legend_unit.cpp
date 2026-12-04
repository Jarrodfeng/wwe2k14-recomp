// S112 JUKELEGEND: unit for src/jukebox_legend_core.h (the squeeze of the run of six, where PREVIOUS TAB / NEXT TAB sit after the
// game's four items, which of them a click is on, the click's queued turn). No game, no SDK.
//   pwsh -NoProfile -File tools\music\build_jukebox_legend_unit.ps1
// Plants (each must FAIL the unit): --plant no_squeeze (the run is never squeezed), --plant no_gap (item 4 butts against item 3),
// --plant sd_as_hd (the SD transform ignored), --plant no_popup (a click with the help popup open still turns the tab).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "src/jukebox_legend_core.h"

namespace jl = wwe2k14::jukebox_legend;
namespace il = wwe2k14::mouse_ingame_legend;

static int g_fail = 0;
static std::string g_plant;
#define CHECK(c, what)                                   \
  do {                                                   \
    if (!(c)) {                                          \
      ++g_fail;                                          \
      std::printf("FAIL %s (line %d)\n", what, __LINE__); \
    }                                                    \
  } while (0)

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

static float SqueezeUnderTest(float total, float width) { return g_plant == "no_squeeze" ? 1.0f : jl::Squeeze(total, width); }
static jl::Placed PlaceUnderTest(uint32_t id, float x0, float run4, float sq, float gap, float step, float run) {
  return jl::Place(id, x0, run4, sq, g_plant == "no_gap" ? 0.0f : gap, step, run);
}
static int TabAtUnderTest(const jl::Placed& p, float ux, float uy, bool sd) { return jl::TabAt(p, ux, uy, g_plant == "sd_as_hd" ? false : sd); }
static int ClickTabUnderTest(float ux, float uy, bool sd, bool popup) { return jl::ClickTab(ux, uy, sd, g_plant == "no_popup" ? false : popup); }

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  // The jukebox's legends.
  CHECK(jl::IsJukeboxLegend(74) && jl::IsJukeboxLegend(75), "74 / 75 are the jukebox's");
  CHECK(!jl::IsJukeboxLegend(77) && !jl::IsJukeboxLegend(9) && !jl::IsJukeboxLegend(0), "77 / 9 / 0 are not");
  CHECK(jl::kExtra[0].icon == 45005 && jl::kExtra[1].icon == 45009, "LT then RT glyphs");
  CHECK(jl::kExtra[0].label == jl::kTextPrevTab && jl::kExtra[1].label == jl::kTextNextTab, "PREVIOUS TAB then NEXT TAB");
  CHECK(jl::kTextPrevTab != jl::kTextNextTab && (jl::kTextPrevTab >> 16) == 0x7C03u, "our text ids, our own range");

  // The squeeze (sub_8293C810 +380..+388): width / total only when the run is wider.
  CHECK(Near(SqueezeUnderTest(300, 440), 1.0f), "a run inside the element: 1");
  CHECK(Near(SqueezeUnderTest(440, 440), 1.0f), "a run exactly the element: 1");
  CHECK(Near(SqueezeUnderTest(550, 440), 0.8f), "a run of 550 in 440: 0.8");
  CHECK(Near(jl::Squeeze(NAN, 440), 1.0f) && Near(jl::Squeeze(500, 0), 1.0f), "no squeeze from a bad number");

  // Placement (sub_8293D200, anchor 0): HD footer x 70, the game's four run 300 at squeeze 0.8, gap 16; the extra two: item 5 starts
  // 60 after item 4, their run 110.
  const jl::Placed p = PlaceUnderTest(74, 70, 300, 0.8f, 16, 60, 110);
  CHECK(p.valid && p.id == 74, "placed");
  CHECK(Near(p.x4, 70 + 300 + 0.8f * 16), "item 4 = item 3's end + the squeezed gap");
  CHECK(Near(p.x5, p.x4 + 60), "item 5 = item 4 + its step");
  CHECK(Near(p.end, p.x4 + 110), "the run ends at item 4 + the two items' run");
  CHECK(Near(p.half_gap, 0.5f * 0.8f * 16), "half the squeezed gap");
  CHECK(!jl::Place(74, 70, 300, 1, 16, 0, 110).valid, "no step: invalid");
  CHECK(!jl::Place(74, NAN, 300, 1, 16, 60, 110).valid, "NaN: invalid");

  // The click: layout x -> screen x = x * 2 (HD), (x - 31.71) * 1.11 (SD); y band 645..668.
  const float y = 656;
  CHECK(TabAtUnderTest(p, 2 * (p.x4 + 1), y, false) == -1, "HD: on PREVIOUS TAB");
  CHECK(TabAtUnderTest(p, 2 * (p.x4 - p.half_gap + 0.1f), y, false) == -1, "HD: the gap's right half belongs to PREVIOUS TAB");
  CHECK(TabAtUnderTest(p, 2 * (p.x4 - p.half_gap - 0.5f), y, false) == 0, "HD: the gap's left half is item 3's, not ours");
  CHECK(TabAtUnderTest(p, 2 * (p.x5 + 1), y, false) == 1, "HD: on NEXT TAB");
  CHECK(TabAtUnderTest(p, 2 * (p.end + 1), y, false) == 0, "HD: past the run's end");
  CHECK(TabAtUnderTest(p, 2 * (p.x5 + 1), 640, false) == 0, "above the legend's band");
  const float sd_next = (p.x5 + 1 + il::kSdOffset) * il::kSdScale;
  CHECK(TabAtUnderTest(p, sd_next, y, true) == 1, "SD: on NEXT TAB through the SD transform");
  const float sd_prev = (p.x4 + 1 + il::kSdOffset) * il::kSdScale;
  CHECK(TabAtUnderTest(p, sd_prev, y, true) == -1, "SD: on PREVIOUS TAB through the SD transform");
  CHECK(TabAtUnderTest(jl::Placed{}, 2 * (p.x4 + 1), y, false) == 0, "nothing laid out: nothing");

  // The click (the jukebox family's OnClick turns the tab by it): on an item its direction; with the help popup open, off the
  // items, or with nothing published, none.
  jl::Publish(p);
  CHECK(ClickTabUnderTest(2 * (p.x5 + 1), y, false, false) == 1, "NEXT TAB: +1");
  CHECK(ClickTabUnderTest(2 * (p.x4 + 1), y, false, false) == -1, "PREVIOUS TAB: -1");
  CHECK(ClickTabUnderTest(2 * (p.x4 + 1), y, false, true) == 0, "help popup open: no turn");
  CHECK(ClickTabUnderTest(2 * (p.end + 5), y, false, false) == 0, "off the items: no turn");
  jl::Publish({});
  CHECK(ClickTabUnderTest(2 * (p.x5 + 1), y, false, false) == 0, "unpublished: no turn");

  if (g_fail) {
    std::printf("jukebox_legend_unit: %d FAILED%s\n", g_fail, g_plant.empty() ? "" : (" (plant " + g_plant + ")").c_str());
    return 1;
  }
  std::printf("jukebox_legend_unit: all passed\n");
  return 0;
}
