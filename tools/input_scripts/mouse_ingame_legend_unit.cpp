// S114 TOUCHBACK / BACKBAND: unit for src/mouse_ingame_legend_core.h (a click / tap on the bottom legend inside a match's menus:
// what it presses, read from the legend the game shows and from where the game laid its items out). Pure: planted guest words in
// a map, no game, no SDK.
//   mouse_ingame_legend_unit                 run every case (exit 0 = all pass)
//   mouse_ingame_legend_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//                                            old       the code before TOUCHBACK: in a match the legend presses nothing
//                                            blind     fixed bands press A / B whatever the legend shows (no legend read)
//                                            no_popup  the open help popup is not read (the hidden bottom legend still taps)
//                                            fitted    the TOUCHBACK review's fitted bands (A x 138-230, B x 230-345) instead of
//                                                      the items' places the legend object holds (S114 BACKBAND)
// The planted front end is src/mouse_back.h's layout (tools/input_scripts/mouse_back_unit.cpp): the bottom legend embedded at
// HMCl +300 (its asked id at HMCl +364), the help popup pointed to by HMCl +1292 (open while its +80 is set). The legend's item
// layout (S114 BACKBAND): item count +68, item k's left edge +752 + 4k, gap +768, run width +772, squeeze +984 (layout units;
// the screen is x 2 on HD). Legend 4 is the one the pause menu shows (A SELECT, B CANCEL; the S111 coverage capture of the
// pause: B icon from x 238); the front end draws its B further right (from x 254, 001_main_menu).
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include "../../src/mouse_ingame_legend_core.h"

using namespace wwe2k14;
using namespace wwe2k14::mouse_ingame_legend;
namespace mb = wwe2k14::mouse_back;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
      std::fflush(stdout);                     \
    }                                          \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
static void putf(uint32_t a, float f) {
  uint32_t w;
  std::memcpy(&w, &f, sizeof w);
  g_mem[a] = w;
}

static std::string g_plant;

// The TOUCHBACK review's fitted bands (the plants only).
static int FittedItem(float ux, float uy) {
  if (uy < kY0 || uy >= kY1) return -1;
  if (ux >= 138 && ux < 230) return 0;
  if (ux >= 230 && ux < 345) return 1;
  return -1;
}

static Act ActOf(uint16_t button) {
  if (!button) return Act::kNone;
  if (button == mb::RightClickButton(rd)) return Act::kBack;
  return button == mb::kXA ? Act::kAccept : Act::kNone;
}

static Act ActUnderTest(float ux, float uy) {
  if (g_plant == "old") return Act::kNone;
  if (g_plant == "blind") {
    const int item = FittedItem(ux, uy);
    return item == 0 ? Act::kAccept : item == 1 ? Act::kBack : Act::kNone;
  }
  if (g_plant == "no_popup" || g_plant == "fitted") {
    if (g_plant == "fitted" && mb::OpenPopupId(rd)) return Act::kNone;
    mb::Pair pairs[mb::kPairs];
    if (!mb::LegendPairs(rd, mb::AskedLegendId(rd), pairs)) return Act::kNone;
    const int item = g_plant == "fitted" ? FittedItem(ux, uy) : ItemAt(ux, uy, pairs, rd);
    if (item < 0) return Act::kNone;
    return ActOf(mb::PadBitOfIcon(pairs[item].icon));
  }
  return TapAt(ux, uy, rd).act;
}

// The shipped text ids, written as numbers so a wrong constant in a header cannot also move the plant.
constexpr uint16_t tA = 45000, tB = 45001, tY = 45002, tX = 45003;

constexpr uint32_t kUi = 0x40100000u, kOther = 0x40110000u, kHmclNode = 0x40120000u, kHmcl = 0x40130000u,
                   kPopup = 0x40140000u, kTable = 0x40150000u, kEntries = 0x40160000u, kPopTable = 0x40170000u,
                   kPopEntries = 0x40180000u;
constexpr uint32_t kLegend = kHmcl + 300;

static void PlantFrontEnd(uint32_t asked_id) {
  put(0x839294B8u, kUi);  // [0x839294B8] = the front end (sub_8290A590)
  put(kUi + 32 + 20, kOther), put(kOther + 4, 0x58585858u);
  put(kOther + 20, kHmclNode), put(kHmclNode + 4, 0x484D436Cu);  // 'HMCl'
  put(kHmclNode + 24, kHmcl);
  put(kLegend, 0x820486E8u);  // the embedded legend's vtable word
  put(kLegend + 64, asked_id);
  put(kLegend + 60, asked_id);  // the id its items were laid out for (the build copies +64 there, sub_8293E150 +24)
}

// The legend object's item layout as sub_8293DD78 leaves it (layout units): item edges at +752 + 4 * pair index, the run width.
struct Layout {
  std::vector<std::pair<int, float>> edges;  // {pair index, left edge}
  float run = 0, gap = 16, squeeze = 1;
};
static void PlantLayout(const Layout& l) {
  put(kLegend + 68, uint32_t(l.edges.size()));
  for (const auto& e : l.edges) putf(kLegend + 752 + 4 * uint32_t(e.first), e.second);
  putf(kLegend + 768, l.gap), putf(kLegend + 772, l.run), putf(kLegend + 984, l.squeeze);
}
// The pause's legend 4 (coverage 011_cov_pause: A icon from x 140, B icon from 238, CANCEL to 320): edges 70 / 119, run 90.
static const Layout kPause2{{{0, 70}, {1, 119}}, 90};
// The front end's two items (001_main_menu: B icon from x 254, BACK to 320): edges 70 / 127, run 90.
static const Layout kFront2{{{0, 70}, {1, 127}}, 90};
// One item (A SELECT): run 41.
static const Layout kOne{{{0, 70}}, 41};
// A wide first label (B from x 340, to 420): edges 70 / 170, run 140.
static const Layout kWide2{{{0, 70}, {1, 170}}, 140};
// Three items (A, B, X from x 400 to 470): edges 70 / 119 / 200, run 165.
static const Layout kThree{{{0, 70}, {1, 119}, {2, 200}}, 165};

static uint32_t g_count = 0, g_pop_count = 0;
static void PlantEntry(uint16_t id, std::initializer_list<mb::Pair> pairs) {
  const uint32_t e = kEntries + 24 * g_count++;
  int k = 0;
  for (const mb::Pair& p : pairs) put(e + 4 * uint32_t(k++), (uint32_t(p.icon) << 16) | p.label);
  for (; k < 4; ++k) put(e + 4 * uint32_t(k), 0xFFFFFFFFu);
  put(e + 16, (uint32_t(id) << 16) | 0x2810u);
  put(0x839294E4u, kTable), put(kTable + 48, kEntries), put(kTable + 52, g_count);
}
static void PlantPopupEntry(uint16_t id, std::initializer_list<mb::Pair> pairs) {
  const uint32_t e = kPopEntries + 36 * g_pop_count++;
  int k = 0;
  for (const mb::Pair& p : pairs) put(e + 4 * uint32_t(k++), (uint32_t(p.icon) << 16) | p.label);
  for (; k < 8; ++k) put(e + 4 * uint32_t(k), 0xFFFFFFFFu);
  put(e + 32, (uint32_t(id) << 16) | 0xFF00u);
  put(0x839294E8u, kPopTable), put(kPopTable + 48, kPopEntries), put(kPopTable + 52, g_pop_count);
}

static void PlantPopup(uint32_t popup_id, bool open) {
  put(kHmcl + 1292, kPopup), put(kPopup, 0x82048738u);
  put(kPopup + 64, popup_id), put(kPopup + 80, open ? 1u : 0u);
}

static void PlantTable() {
  g_count = 0, g_pop_count = 0;
  PlantEntry(2, {{tA, 45038}});                       // SELECT only
  PlantEntry(4, {{tA, 45038}, {tB, 45041}});          // SELECT, B CANCEL (the pause menu's)
  PlantEntry(9, {{tA, 45038}, {tB, 45040}});          // SELECT, B BACK
  PlantEntry(52, {{tA, 45320}, {45023, 45038}});      // A EXIT, no B: A is the way out
  PlantEntry(60, {{tB, 45040}, {tA, 45038}});         // B first, A second
  PlantEntry(717, {{tY, 45040}, {tX, 45088}});        // Y BACK, X: the way out is Y
  PlantEntry(30, {{tA, 45038}, {tB, 45040}, {tX, 45088}});  // three items
  PlantPopupEntry(401, {{tA, 45038}, {tB, 45041}});
}

static void Plant(uint32_t legend, const Layout& l, bool sd = false) {
  g_mem.clear();
  PlantFrontEnd(legend);
  PlantTable();
  PlantLayout(l);
  if (sd) put(0x8392DC4Cu, 1);
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = argv[++i];

  // 1. What a point on the legend presses, per legend shown and per item layout (no popup open).
  struct Case {
    uint32_t legend;
    const Layout* layout;
    float x, y;
    Act want;
    const char* what;
  };
  const Case cases[] = {
      {4, &kPause2, 300, 656, Act::kBack, "the pause's legend 4, B CANCEL -> the back"},
      {4, &kPause2, 180, 656, Act::kAccept, "legend 4, A SELECT -> the accept"},
      {4, &kPause2, 240, 656, Act::kBack, "pause: the B icon's left part (drawn from x 238) -> the back"},
      {4, &kPause2, 247, 656, Act::kBack, "pause: the B icon's centre -> the back"},
      {4, &kPause2, 218, 656, Act::kAccept, "pause: SELECT's last letter -> the accept"},
      {4, &kPause2, 300, 600, Act::kNone, "above the legend: nothing (a row click goes on)"},
      {4, &kPause2, 300, 668, Act::kNone, "below the legend: nothing"},
      {4, &kPause2, 130, 656, Act::kNone, "left of the items: nothing"},
      {4, &kPause2, 330, 656, Act::kNone, "right of the last item (CANCEL ends at x 320): nothing"},
      {9, &kFront2, 300, 656, Act::kBack, "front-end legend 9, B BACK -> the back"},
      {9, &kFront2, 180, 656, Act::kAccept, "front-end legend 9, A SELECT -> the accept"},
      {9, &kFront2, 234, 656, Act::kAccept, "front end: the gap left of its middle (x 238) -> A, not the fitted band's B"},
      {9, &kFront2, 258, 656, Act::kBack, "front end: the B icon (from x 254) -> the back"},
      {4, &kWide2, 300, 656, Act::kAccept, "a wide first label: x 300 is still item A -> the accept (the fitted band says B)"},
      {4, &kWide2, 360, 656, Act::kBack, "a wide first label: its B (from x 340) -> the back (past the fitted band's 345)"},
      {30, &kThree, 420, 656, Act::kNone, "three items: X (from x 400) has no in-match press -> nothing"},
      {30, &kThree, 300, 656, Act::kBack, "three items: B -> the back"},
      {2, &kOne, 300, 656, Act::kNone, "legend 2 has one item: nothing at x 300"},
      {2, &kOne, 180, 656, Act::kAccept, "legend 2, A SELECT -> the accept"},
      {52, &kPause2, 180, 656, Act::kBack, "legend 52, A EXIT (A is the way out, the right click's rule 3) -> the back"},
      {60, &kPause2, 180, 656, Act::kBack, "legend 60, B first: item 0 is B -> the back"},
      {60, &kPause2, 300, 656, Act::kAccept, "legend 60, A second: item 1 is A -> the accept"},
      {717, &kPause2, 300, 656, Act::kNone, "legend 717 (Y BACK, X): X -> nothing"},
      {717, &kPause2, 180, 656, Act::kBack, "legend 717: Y BACK is the way out -> the back"},
      {0, &kPause2, 300, 656, Act::kNone, "legend 0 (none shown) -> nothing"},
      {1, &kPause2, 180, 656, Act::kNone, "legend 1 (none shown) -> nothing"},
      {555, &kPause2, 300, 656, Act::kNone, "an id the table does not hold -> nothing"},
      {4, &kOne, 300, 656, Act::kNone, "legend 4 while the object holds one item (being rebuilt) -> nothing"},
  };
  for (const Case& c : cases) {
    Plant(c.legend, *c.layout);
    const Act got = ActUnderTest(c.x, c.y);
    CHECK(got == c.want, "legend %u at (%.0f, %.0f): %s (got %d)", c.legend, c.x, c.y, c.what, int(got));
  }

  // 2. The SD transform (sub_827EC000 while [0x8392DC4C] is set: screen = (x - 31.71) x 1.11): the pause layout's A spans x
  //    42.5..88, its B 88..142.4.
  {
    Plant(4, kPause2, true);
    CHECK(ActUnderTest(60, 656) == Act::kAccept, "SD: A SELECT at x 60 -> the accept");
    CHECK(ActUnderTest(100, 656) == Act::kBack, "SD: B CANCEL at x 100 -> the back");
    CHECK(ActUnderTest(150, 656) == Act::kNone, "SD: past the run at x 150 -> nothing");
  }

  // 3. The help popup open: the bottom legend is hidden (sub_8290B0F8), nothing taps; closed, legend 4 taps again.
  {
    Plant(4, kPause2);
    PlantPopup(401, true);
    CHECK(ActUnderTest(300, 656) == Act::kNone, "popup open over legend 4: B -> nothing");
    CHECK(ActUnderTest(180, 656) == Act::kNone, "popup open over legend 4: A -> nothing");
    PlantPopup(401, false);
    CHECK(ActUnderTest(300, 656) == Act::kBack, "popup closed: legend 4's B -> the back");
  }

  // 4. No front end / no legend table / a non-finite layout: nothing.
  {
    g_mem.clear();
    PlantTable();
    CHECK(ActUnderTest(300, 656) == Act::kNone, "no front end -> nothing");
    Plant(4, kPause2);
    put(0x839294E4u, 0);
    CHECK(ActUnderTest(300, 656) == Act::kNone, "no legend table -> nothing");
    Plant(4, kPause2);
    put(kLegend + 772, 0x7FC00000u);  // NaN run width
    CHECK(ActUnderTest(300, 656) == Act::kNone, "a NaN run width -> nothing");
    // S114 BACKBAND review: a new id asked (sub_8293AE90 +D4 stores +64 without building) while the items laid out and drawn are
    // still legend 9's (+60): nothing until the build runs, even with the same item count
    Plant(4, kFront2);
    put(kLegend + 60, 9);
    CHECK(ActUnderTest(300, 656) == Act::kNone && ActUnderTest(180, 656) == Act::kNone,
          "asked legend 4, items still legend 9's -> nothing");
  }

  // 5. The result carries the item, the button and the legend id (the log line).
  if (g_plant.empty()) {
    Plant(4, kPause2);
    const Tap t = TapAt(300, 656, rd);
    CHECK(t.item == 1 && t.button == 0x2000 && t.legend == 4, "item 1, pad B, legend 4 (got %d %04X %u)", t.item, t.button,
          t.legend);
  }

  std::printf("mouse_ingame_legend_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
