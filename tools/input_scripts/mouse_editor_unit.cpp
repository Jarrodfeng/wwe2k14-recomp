// S111 MOUSEEDITOR: unit for src/mouse_editor.h's pure rules (the Threads / colour-page rows, the palette grid, the sliders).
// Pure: planted guest words in a map, no game, no SDK (the header's WWE_MOUSE_EDITOR_PURE half).
//   mouse_editor_unit                 run every case (exit 0 = all pass)
//   mouse_editor_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//                                     col_major   palette index = column x 10 + row (the wrong order)
//                                     no_clamp    the slider value is not clamped to [min, max]
//                                     wide_hit    a cell / bar hit test one pixel wider on every side (outside counts)
//                                     row_wait    the row step presses while a sub-mode is open (the game holds the row then)
//                                     hover_wins  a pointer move re-arms a hover over a click still being stepped (its A is lost)
//                                     bar_width   the bar hit needs a bar element with a width (a slider at its minimum has none)
//                                     pad_loses   a step presses when the player's own press is in the filled mixin's word
#define WWE_MOUSE_EDITOR_PURE
#include <cstdio>
#include <map>
#include <string>

#include "../../src/mouse_editor.h"

using namespace wwe2k14::mouse_editor;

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
static std::string g_plant;

// ---- the code under test, with the planted twins swapped in.
static Box Widen(Box b) {
  if (g_plant == "wide_hit" && b.set) b.x0 -= 1, b.y0 -= 1, b.x1 += 1, b.y1 += 1;
  return b;
}
static int CellUnder(const Box* cells, int n, float x, float y) {
  Box w[64];
  for (int i = 0; i < n; ++i) w[i] = Widen(cells[i]);
  return CellAt(w, n, x, y);
}
static int Index(int row, int col) { return g_plant == "col_major" ? col * kPaletteRows + row : PaletteIndex(row, col); }
static int Value(const Box& bar, float x, int lo, int hi) {
  if (g_plant == "no_clamp") {
    const float units = (x - bar.x0) / kLayoutToScreen, step = kBarUnits / float(hi - lo);
    return lo + int(std::floor(units / step + 0.5f));
  }
  return SliderValue(bar, x, lo, hi);
}
// The planted twin pad_loses: the step runs with the filled mixin's press word read as 0 (the player's press unseen).
template <class F>
static uint32_t PadTwin(uint32_t mixin, F f) {
  if (g_plant != "pad_loses") return f();
  const uint32_t save = rd(mixin + kPressWord);
  put(mixin + kPressWord, 0);
  const uint32_t bits = f();
  put(mixin + kPressWord, save);
  return bits;
}
static uint32_t Row(uint32_t mixin, int want, bool click, bool& done) {
  if (g_plant == "pad_loses") return PadTwin(mixin, [&] { return RowBits(rd, mixin, want, click, done); });
  if (g_plant == "row_wait") {  // the same step with the sub-mode test removed
    const uint32_t page = mixin - kPageMixin;
    const uint32_t save = rd(page + kModePalette);
    put(page + kModePalette, 0);
    const uint32_t bits = RowBits(rd, mixin, want, click, done);
    put(page + kModePalette, save);
    return bits;
  }
  return RowBits(rd, mixin, want, click, done);
}

static bool Waits(bool click_aimed, bool page_live, bool child_live) {
  return g_plant == "hover_wins" ? false : HoverWaits(click_aimed, page_live, child_live);
}
static Box Bar(float cx, float cy, float h) {
  const Box b = CentreLine(cx, cy, h);
  return g_plant == "bar_width" && b.x1 <= b.x0 ? Box{} : BarRect(b);  // the old read: LeafBox's w > 0
}

// The planted colour page: vtable word, the palette child, and the pick words.
constexpr uint32_t kPage = 0x40100000u, kChild = 0x40110000u;
static void PlantPage(bool palette_open, int child_row, int child_col) {
  g_mem.clear();
  put(kPage, kColourThreads);
  put(kPage + kPageRow, 0), put(kPage + kPageCount, 8);
  put(kPage + kSliderFirstRow, 3), put(kPage + kSliderLastRow, 5);
  if (palette_open) {
    put(kPage + kModePalette, 1), put(kPage + kChildPtr, kChild);
    put(kChild + kChildRow, uint32_t(child_row)), put(kChild + kChildCol, uint32_t(child_col)), put(kChild + kChildCols, 10);
  }
}

// Steps the child until done, applying each press to the planted child as its own move does (no wrap); counts the presses.
struct Counts {
  int up = 0, down = 0, left = 0, right = 0, ticks = 0;
  bool at = false;
};
static Counts WalkChild(int want) {
  Counts n;
  for (; n.ticks < 200; ++n.ticks) {
    bool at = false, done = false;
    const uint32_t bits = ChildBits(rd, kPage, Open::kPalette, want, at, done);
    n.at = n.at || at;
    int r = int(rd(kChild + kChildRow)), c = int(rd(kChild + kChildCol));
    if (bits & kUpBit) ++n.up, --r;
    if (bits & kDownBit) ++n.down, ++r;
    if (bits & kLeftBit) ++n.left, --c;
    if (bits & kRightBit) ++n.right, ++c;
    put(kChild + kChildRow, uint32_t(r)), put(kChild + kChildCol, uint32_t(c));
    if (done) break;
  }
  return n;
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = argv[++i];

  // 1. A palette grid laid out 10 x 3 on the 1280 x 720 screen (cell 40 x 40, from (100, 200)), elements 526 + i.
  Box cells[kPaletteCells];
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 10; ++c) {
      Box& b = cells[r * 10 + c];
      b = Box{100.0f + 40 * c, 200.0f + 40 * r, 140.0f + 40 * c, 240.0f + 40 * r, true};
    }
  {
    // pointer over cell (row 1, column 4): centre x = 100 + 160 + 20, y = 200 + 40 + 20.
    const int cell = CellUnder(cells, 30, 280.0f, 260.0f);
    CHECK(cell == Index(1, 4) && cell == 14, "pointer over (1,4) gives index 14 (got %d)", cell);
    CHECK(CellUnder(cells, 30, 99.5f, 205.0f) == -1, "left of the grid: none");
    CHECK(CellUnder(cells, 30, 500.0f, 205.0f) == -1, "right of the grid (x 500): none");
    CHECK(CellUnder(cells, 30, 120.0f, 320.0f) == -1, "below the 3rd row: none");
    CHECK(CellUnder(cells, 30, 100.0f, 200.0f) == 0, "the top-left corner is cell 0");
    CHECK(CellUnder(cells, 30, 140.0f, 200.0f) == 1, "the shared edge belongs to the next cell");
  }

  // 2. The child steps: from (0, 0) to cell 14 = 1 DOWN + 4 RIGHT, no LEFT / UP; and the way back from (2, 9).
  {
    PlantPage(true, 0, 0);
    const Counts n = WalkChild(14);
    CHECK(n.right == 4 && n.down == 1 && n.left == 0 && n.up == 0 && n.at, "(0,0) -> 14: R%d D%d L%d U%d at %d", n.right, n.down,
          n.left, n.up, n.at);
    CHECK(rd(kChild + kChildRow) == 1 && rd(kChild + kChildCol) == 4, "the child ended on row 1 column 4");
    PlantPage(true, 2, 9);
    const Counts m = WalkChild(14);
    CHECK(m.left == 5 && m.up == 1 && m.right == 0 && m.down == 0 && m.at, "(2,9) -> 14: L%d U%d R%d D%d", m.left, m.up, m.right,
          m.down);
    PlantPage(true, 1, 4);
    const Counts z = WalkChild(14);
    CHECK(z.ticks == 0 && z.at && !(z.up | z.down | z.left | z.right), "already on 14: no press, at");
    PlantPage(true, 0, 0);
    bool at = false, done = false;
    CHECK(ChildBits(rd, kPage, Open::kPalette, 30, at, done) == 0 && done && !at, "cell 30 is off the grid: done, no press");
    PlantPage(false, 0, 0);
    at = done = false;
    CHECK(ChildBits(rd, kPage, Open::kPalette, 5, at, done) == 0 && done && !at, "palette closed: done, no press");
    // a strip: one row, the column only
    PlantPage(false, 0, 0);
    put(kPage + kModePalette, 0), put(kPage + kModePreset, 1), put(kPage + kChildPtr, kChild);
    put(kChild + kChildRow, 0), put(kChild + kChildCol, 7), put(kChild + kChildCols, 10);
    at = done = false;
    CHECK(ChildBits(rd, kPage, Open::kPreset, 2, at, done) == kLeftBit && !done, "strip column 7 -> 2: LEFT");
    // the player's own press in the child's word this tick: the pad wins, the walk ends
    put(kChild + kPressWord, kRightBit);
    at = done = false;
    CHECK(PadTwin(kChild, [&] { return ChildBits(rd, kPage, Open::kPreset, 2, at, done); }) == 0 && done && !at,
          "the player pressed the child this tick: no press, done");
    put(kChild + kPressWord, 0);
  }

  // 3. The click waits until the page has read the child's cell, then A.
  {
    PlantPage(true, 1, 4);
    bool done = false;
    put(kPage + kPickPalette, 3);
    CHECK(AcceptBits(rd, kPage + kPageMixin, Open::kPalette, 14, done) == 0 && !done, "pick word still 3: A waits");
    put(kPage + kPickPalette, 14);
    CHECK(AcceptBits(rd, kPage + kPageMixin, Open::kPalette, 14, done) == kAcceptBit && done, "pick word 14: A, done");
    put(kPage + kPageMixin + kPressWord, 0x20);  // the player's B in this tick
    done = false;
    CHECK(PadTwin(kPage + kPageMixin, [&] { return AcceptBits(rd, kPage + kPageMixin, Open::kPalette, 14, done); }) == 0 && done,
          "the player pressed this tick: no A, done");
    put(kPage + kPageMixin + kPressWord, 0);
  }

  // 4. Rows: UP / DOWN toward the row, A on a click, stand down while a sub-mode is open.
  {
    PlantPage(false, 0, 0);
    const uint32_t m = kPage + kPageMixin;
    put(m + kRowOfMixin, 2), put(m + kCountOfMixin, 8);
    bool done = false;
    CHECK(Row(m, 5, false, done) == kDownBit && !done, "row 2 -> 5: DOWN");
    CHECK(Row(m, 0, false, done) == kUpBit && !done, "row 2 -> 0: UP");
    CHECK(Row(m, 2, false, done) == 0 && done, "hover on the row it is on: nothing, done");
    done = false;
    CHECK(Row(m, 2, true, done) == kAcceptBit && done, "click on the row it is on: A, done");
    done = false;
    CHECK(Row(m, 9, true, done) == 0 && done, "row 9 of 8: done, no press");
    put(m + kPressWord, kUpBit);  // the player's own press in this tick (the game's fill wrote it)
    done = false;
    CHECK(Row(m, 5, false, done) == 0 && done, "the player pressed this tick: the walk ends, no press");
    done = false;
    CHECK(Row(m, 2, true, done) == 0 && done, "the player pressed this tick: no A on the click's row");
    put(m + kPressWord, 0);
    put(m + kWrapOfMixin, 1), put(m + kRowOfMixin, 0);
    done = false;
    CHECK(Row(m, 7, false, done) == kUpBit, "wrap word set: row 0 -> 7 goes UP round");
    put(m + kWrapOfMixin, 0);
    put(kPage + kModePalette, 1);
    done = false;
    CHECK(Row(m, 5, false, done) == 0 && !done, "palette mode open: the row step stands down (not done)");
    put(kPage + kModePalette, 0), put(kPage, 0x821BA660u), put(kPage + kModePalette, 1);  // not a colour page: offsets mean other fields
    done = false;
    CHECK(Row(m, 5, false, done) == kDownBit, "a non-colour page ignores the colour mode words");
  }

  // 5. Sliders: row -> slider k, the value under the pointer, clamped at both ends; outside is none.
  {
    PlantPage(false, 0, 0);
    CHECK(SliderOfRow(rd, kPage, 3) == 0 && SliderOfRow(rd, kPage, 5) == 2, "rows 3..5 are sliders 0..2");
    CHECK(SliderOfRow(rd, kPage, 2) == -1 && SliderOfRow(rd, kPage, 6) == -1, "rows 2 and 6 are no slider");
    const Box element{400.0f, 300.0f, 500.0f, 320.0f, true};  // the (scaled-down) bar element: its centre 450, y 300..320
    const Box bar = BarRect(element);
    CHECK(bar.set && std::fabs((bar.x1 - bar.x0) - 244.0f) < 1e-3f && std::fabs((bar.x0 + bar.x1) / 2 - 450.0f) < 1e-3f,
          "the hit rect is the full 244 px bar about the element's centre");
    const int lo = 0, hi = 100;
    const float at60 = bar.x0 + 0.6f * (bar.x1 - bar.x0);
    CHECK(Value(bar, at60, lo, hi) == 60, "60%% of the bar over 0..100 gives 60 (got %d)", Value(bar, at60, lo, hi));
    CHECK(Value(bar, bar.x0, lo, hi) == 0 && Value(bar, bar.x1, lo, hi) == 100, "the bar's two ends give min and max");
    CHECK(Value(bar, bar.x0 - 50.0f, lo, hi) == 0, "left of the bar clamps to min (got %d)", Value(bar, bar.x0 - 50.0f, lo, hi));
    CHECK(Value(bar, bar.x1 + 50.0f, lo, hi) == 100, "right of the bar clamps to max (got %d)", Value(bar, bar.x1 + 50.0f, lo, hi));
    CHECK(Value(bar, bar.x0 + 0.6f * 244.0f, 10, 70) == 46, "60%% over 10..70 gives 46 (got %d)", Value(bar, bar.x0 + 0.6f * 244.0f, 10, 70));
    CHECK(Value(bar, bar.x0 - 9.0f, -20, 20) == -20 && Value(bar, bar.x1 + 9.0f, -20, 20) == 20, "negative bounds clamp too");
    CHECK(!Widen(bar).Contains(bar.x0 - 0.5f, 310.0f), "outside the bar is none");
    CHECK(!Widen(bar).Contains(450.0f, 320.5f), "below the bar is none");
    CHECK(Widen(bar).Contains(450.0f, 310.0f), "inside the bar is a hit");
    CHECK(!BarRect(Box{}).set && SliderValue(BarRect(Box{}), 5.0f, 0, 9) == 0, "no element: no rect, min");
  }

  // 6. A click wins over the pointer moves after it while its steps are armed; once done, hover is back.
  {
    CHECK(Waits(true, true, false), "a click still stepping on the page mixin: the hover waits");
    CHECK(Waits(true, false, true), "a palette click still stepping on the child: the hover waits");
    CHECK(!Waits(true, false, false), "the click is done (nothing armed): the hover is back");
    CHECK(!Waits(false, true, false), "a hover over a hover: no wait");
  }

  // 7. A slider at its minimum (run scale 0: no width) still has its full bar; the centre line is in screen pixels.
  {
    const Box b = Bar(225.0f, 155.0f, 10.0f);  // layout (225, 155), height 10 -> screen centre 450, y 300..320
    CHECK(b.set && std::fabs((b.x0 + b.x1) / 2 - 450.0f) < 1e-3f && std::fabs(b.x1 - b.x0 - 244.0f) < 1e-3f, "a zero-width bar is hit");
    CHECK(b.set && std::fabs(b.y0 - 300.0f) < 1e-3f && std::fabs(b.y1 - 320.0f) < 1e-3f, "its y range is the element's");
    CHECK(!CentreLine(225.0f, 155.0f, 0.0f).set, "no height: none");
  }

  std::printf("mouse_editor_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ", g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
