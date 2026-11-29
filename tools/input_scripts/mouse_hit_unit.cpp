// S111 MAINMENUBOX: unit for src/mouse_hit_core.h (the SmartMenu row widget's element node, a row's Text_1 element, its
// screen box, the row under a point) over planted guest words. Pure: no game, no SDK.
//   mouse_hit_unit                 run every case (exit 0 = all pass)
//   mouse_hit_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//     layout_is_node  the row indices read into the widget's +64 word itself (the MOUSEBOX rule: the main menu's
//                     dump found 1 box of 54 and no text row) instead of that layout's +12 node
// The planted guest memory follows the game's own layout: the widget (sub_8283DBF0) holds +0 the rows (20 bytes, Text_1
// index at +4, select_set index at +0), +4 the row count 20, +64 the bound layout; the layout's +4 is a record whose +12
// is 54 (as the run's dump read it) and its +12 is the element node; the node's +4 record holds the element count 191
// (MnUIHD.pac p8/0, the SmartMenu layout's one node) and its +12 the element words. Text_1 of row k is element 11 + 5 k
// and select_set k is element 7 + 5 k (the p8/0 order); a Text_1 element is kind 2, size 295.8 x 24, scale 1, unit axes.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../../src/mouse_hit_core.h"

namespace hc = wwe2k14::mouse_hit_core;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

static std::string g_plant;
static std::map<uint32_t, uint32_t> g_mem;
static std::map<uint32_t, bool> g_usable;

static uint32_t Rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static float RdF(uint32_t a) {
  const uint32_t w = Rd(a);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}
static void Put(uint32_t a, uint32_t v) { g_mem[a] = v; }
static void PutF(uint32_t a, float f) {
  uint32_t w;
  std::memcpy(&w, &f, 4);
  g_mem[a] = w;
}
static bool Usable(uint32_t e) {
  auto it = g_usable.find(e);
  return it != g_usable.end() && it->second;
}

constexpr uint32_t kWidget = 0x40000000, kRows = 0x40001000, kLayout = 0x40002000, kLayoutRec = 0x40003000,
                   kNode = 0x40004000, kNodeRec = 0x40005000, kArray = 0x40006000;
constexpr int kRowCount = 20, kFilled = 5;
constexpr float kCx = 300, kCy0 = 300, kPitch = 40, kW = 295.8f, kH = 24;

static uint32_t TextOf(int k) { return 0x41000000 + uint32_t(k) * 0x2000; }
static uint32_t SetOf(int k) { return 0x42000000 + uint32_t(k) * 0x2000; }

static void PlantElement(uint32_t e, uint32_t kind, float w, float h, float cx, float cy) {
  Put(e + hc::kElemKind, kind);
  PutF(e + hc::kElemScaleX, 1), PutF(e + hc::kElemScaleY, 1);
  PutF(e + hc::kElemSizeX, w), PutF(e + hc::kElemSizeY, h);
  PutF(e + hc::kElemAxisX, 1), PutF(e + hc::kElemAxisX + 4, 0);
  PutF(e + hc::kElemAxisY, 0), PutF(e + hc::kElemAxisY + 4, 1);
  PutF(e + hc::kElemCentreX, cx), PutF(e + hc::kElemCentreY, cy);
}

static void PlantMenu() {
  g_mem.clear(), g_usable.clear();
  Put(kWidget + hc::kWidgetRows, kRows);
  Put(kWidget + hc::kWidgetRowCount, kRowCount);
  Put(kWidget + hc::kWidgetLayout, kLayout);
  Put(kLayout + hc::kHolderRecord, kLayoutRec);
  Put(kLayoutRec + hc::kRecordElementCount, 54);
  Put(kLayout + hc::kLayoutNode, kNode);
  Put(kNode + hc::kHolderRecord, kNodeRec);
  Put(kNodeRec + hc::kRecordElementCount, 191);
  Put(kNode + hc::kHolderElements, kArray);
  for (int k = 0; k < kRowCount; ++k) {
    const uint32_t row = kRows + uint32_t(k) * hc::kRowStride;
    Put(row + 0, uint32_t(7 + 5 * k));
    Put(row + hc::kRowText, uint32_t(11 + 5 * k));
    Put(kArray + 4 * uint32_t(7 + 5 * k), SetOf(k));
    Put(kArray + 4 * uint32_t(11 + 5 * k), TextOf(k));
    const float cy = kCy0 + kPitch * float(k);
    PlantElement(TextOf(k), hc::kKindText, kW, kH, kCx, cy);
    PlantElement(SetOf(k), 0, 416, 64, kCx, cy);  // the row's select_set: a wider box, never the row's hit
    g_usable[TextOf(k)] = k < kFilled - 1;          // rows 0..3 shown with text; row 4 and later hidden
    g_usable[SetOf(k)] = true;
  }
}

// The row's Text_1 element and the row under a point, as the build reads them; the plant swaps in the twin.
static uint32_t RowElement(int k) {
  if (g_plant == "layout_is_node") {
    if (k < 0 || k >= int(Rd(kWidget + hc::kWidgetRowCount))) return 0;
    const uint32_t rows = Rd(kWidget + hc::kWidgetRows);
    return hc::ElementAt(Rd(kWidget + hc::kWidgetLayout),
                         int32_t(Rd(rows + uint32_t(k) * hc::kRowStride + hc::kRowText)), Rd);
  }
  return hc::RowTextElement(kWidget, k, Rd);
}
static int RowUnder(float x, float y) {
  if (g_plant == "layout_is_node") {
    for (int k = 0; k < kRowCount; ++k) {
      const uint32_t e = RowElement(k);
      if (!e || !Usable(e)) continue;
      if (hc::ElementBox(e, Rd, RdF).Contains(x, y)) return k;
    }
    return -1;
  }
  return hc::RowAt(kWidget, kRowCount, x, y, Rd, RdF, Usable);
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = argv[++i];

  // 1. the node is the layout's +12 word, not the layout
  PlantMenu();
  CHECK(hc::RowNode(kWidget, Rd) == kNode, "RowNode %08X, want the layout's +12 node %08X", hc::RowNode(kWidget, Rd),
        kNode);
  CHECK(hc::ElementCount(kNode, Rd) == 191, "node element count %d", hc::ElementCount(kNode, Rd));

  // 2. row k's element is its Text_1 (row +4), not its select_set (row +0)
  for (int k = 0; k < kFilled; ++k)
    CHECK(RowElement(k) == TextOf(k), "row %d element %08X, want Text_1 %08X", k, RowElement(k), TextOf(k));
  CHECK(RowElement(-1) == 0 && RowElement(kRowCount) == 0, "out-of-range rows give an element");

  // 3. a text row's box: centre +- half of 295.8 x 24 (kind 2: size x |axis| x scale)
  const hc::Box b = hc::ElementBox(TextOf(1), Rd, RdF);
  CHECK(b.set && b.y1 - b.y0 > 23.9f && b.y1 - b.y0 < 24.1f && b.x1 - b.x0 > 295.7f && b.x1 - b.x0 < 295.9f,
        "Text_1 box set %d %.1f x %.1f", b.set ? 1 : 0, b.x1 - b.x0, b.y1 - b.y0);

  // 4. the row under the pointer: each shown row's centre, the line just below row 3, the hidden row 4
  for (int k = 0; k < kFilled - 1; ++k) {
    const float y = kCy0 + kPitch * float(k);
    CHECK(RowUnder(kCx, y) == k, "point on row %d gives row %d", k, RowUnder(kCx, y));
    CHECK(RowUnder(kCx - kW / 2 + 1, y + kH / 2 - 1) == k, "row %d's lower left corner gives row %d", k,
          RowUnder(kCx - kW / 2 + 1, y + kH / 2 - 1));
  }
  CHECK(RowUnder(kCx, kCy0 + kPitch * 3 + kH / 2 + 1) == -1, "the gap below row 3 gives a row");
  CHECK(RowUnder(kCx, kCy0 + kPitch * 4) == -1, "hidden row 4 gives a row");
  CHECK(RowUnder(kCx + kW / 2 + 1, kCy0) == -1, "right of row 0's text (inside its select_set) gives a row");

  // 5. a text element with no height has no box (the route's guess; p8/0's Text_1 records carry 24)
  PutF(TextOf(2) + hc::kElemSizeY, 0);
  CHECK(!hc::ElementBox(TextOf(2), Rd, RdF).set, "a zero-height text element has a box");

  // 6. an unbound widget (no layout yet): no node, no row, no read past it
  PlantMenu();
  Put(kWidget + hc::kWidgetLayout, 0);
  CHECK(hc::RowNode(kWidget, Rd) == 0, "unbound widget has a node");
  CHECK(hc::RowAt(kWidget, kRowCount, kCx, kCy0, Rd, RdF, Usable) == -1, "unbound widget gives a row");
  CHECK(hc::RowAt(0, kRowCount, kCx, kCy0, Rd, RdF, Usable) == -1, "no widget gives a row");

  std::printf("mouse_hit_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
