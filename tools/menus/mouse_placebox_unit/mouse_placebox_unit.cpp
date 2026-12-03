// S114 PLACEBOX: host unit for the placed box (src\mouse_layout.h PlaceBelow / PlacedBox), the core's two seams for it
// (src\mouse_mixin_page_rules.h Cells::placed_record, Adapter::value_element, StepValue's released fill) and the two CAS pages that
// use them (src\mouse_rules\cas_values.inc rows cas_abilities_grid / cas_slider_overlay, src\mouse_rules\cas_values_rest.h kSlider).
// The production headers are compiled unchanged over tools\menus\mouse_layout_unit\stubs (a plain byte buffer as guest memory).
//
// The scene is the CASI layout's own shape (q layout --global 0x839294B4+24, docs\research\s114\PLACEBOX.md):
//   - ABILITIES grid: record 344 -> group element 2553 (item record 256) -> the dummies 2128 + 5 r + c (30 x 30, anchor 4), all
//     hidden but the cursor cell, which alone has a drawn box (the recorder's).
//   - SLIDER overlay: record 338 -> group element 2549 (item record 141) -> slider_set group elements 2043 + k (items 110, 111,
//     130..135) -> the gauge pieces L / C / R / fill (groups 5, 6, 25..30); the labels, bands and numbers have drawn boxes, the
//     gauges none. The page's value step: 1 per fill with LEFT / RIGHT in the press word while its counter is below 10; from 10 it
//     steps only from the HELD word / the stick, which a press walk never sets, so that fill steps nothing and restarts the counter
//     (sub_833E9140 +C4..+F4, sub_833E7AE0 +C4..+100 / +32C): a press walk steps 10 in 11 fills. Range -100 .. 100 (ctor sub_833E9678
//     +A0 / +A8; kinds 10 / 29 read theirs from a table, +158 / +32C).
// The unit's Env answers a box as the SDK Env does: the drawn box, else (Cells::placed_record) mouse_layout::PlacedBox.
//   mouse_placebox_unit    runs the checks, then each plant; exit 0 = the checks pass AND every plant makes them fail:
//     flat       the place search goes one group down only (mouse_editor's PlaceOf before PLACEBOX): the slider gauges are unplaced
//     no_placed  no placed fallback (the recorder only, as before PLACEBOX): the hidden grid cells and the gauges have no box
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "mouse_layout.h"
#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
#include "mouse_mixin_page_rules.h"

namespace ml = wwe2k14::mouse_layout;
namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cr = wwe2k14::cas_values_rest;
using rex_stub::Mem;

static int g_fail = 0;
static std::string g_plant;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

constexpr uint32_t kBase = 0x82000000, kSize = 0x00800000;
constexpr uint32_t kX = 0x82010000, kRecs = 0x82020000, kElems = 0x82100000, kPicItem = 0x82200000, kSpriteItem = 0x82200100,
                   kTextItem = 0x82200200, kAbil = 0x82300000, kSlider = 0x82310000, kScissorOn = 0x82200300, kScissorOff = 0x82200400;
constexpr int kRecCount = 400, kElemCount = 2700;

static void PutWord(uint32_t a, uint32_t v) {
  uint8_t* p = Mem().bytes.data() + (a - Mem().heap.base);
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}
static void PutFloat(uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  PutWord(a, v);
}
static void PutByte(uint32_t a, uint8_t v) { Mem().bytes[a - Mem().heap.base] = v; }
static uint32_t El(int i) { return kElems + ml::kElemStride * uint32_t(i); }
static uint32_t Rec(int k) { return kRecs + ml::kRecordStride * uint32_t(k); }

static void PutNode(uint32_t node, uint32_t children, uint32_t count, uint32_t kind = 0) {
  PutFloat(node + ml::kNodeX, 0), PutFloat(node + ml::kNodeY, 0), PutFloat(node + ml::kNodeSx, 1), PutFloat(node + ml::kNodeSy, 1);
  PutWord(node + ml::kNodeChildren, children), PutWord(node + ml::kNodeChildCount, count), PutWord(node + ml::kNodeSkip, 0);
  PutWord(node + ml::kItemKind, kind);
}
static void PutEl(int i, float x, float y, float w, float h, uint32_t item, uint8_t anchor, uint32_t hidden = 0) {
  const uint32_t e = El(i);
  PutFloat(e + ml::kElX, x), PutFloat(e + ml::kElY, y), PutFloat(e + ml::kElSx, 1), PutFloat(e + ml::kElSy, 1);
  PutFloat(e + ml::kElW, w), PutFloat(e + ml::kElH, h), PutFloat(e + ml::kElOffX, 0), PutFloat(e + ml::kElOffY, 0);
  PutFloat(e + ml::kElRunSx, 1), PutFloat(e + ml::kElRunSy, 1);
  PutByte(e + ml::kElAnchor, anchor);
  PutWord(e + ml::kElItem, item), PutWord(e + ml::kElHidden, hidden);
}

// The recorder: element index -> the box the game drew it in last frame.
static std::map<int32_t, mr::Box> g_drawn;
static mr::Box B(float x0, float y0, float x1, float y1) { return mr::Box{x0, y0, x1, y1, true}; }

constexpr int kSliderGroupRec[8] = {110, 111, 130, 131, 132, 133, 134, 135};
constexpr int kSliderPieces[8] = {133, 137, 213, 217, 221, 225, 229, 233};  // L of each group; C = +1, R = +2, fill = +3

static void BuildScene() {
  rex_stub::Memory& m = Mem();
  m.heap.base = kBase, m.heap.size = kSize;
  m.bytes.assign(kSize, 0);
  g_drawn.clear();
  PutWord(kX + ml::kLayRecords, kRecs), PutWord(kX + ml::kLayRecordCount, kRecCount);
  PutWord(kX + ml::kLayElems, kElems), PutWord(kX + ml::kLayElemCount, kElemCount);
  PutWord(kPicItem + ml::kItemKind, ml::kKindPicture), PutWord(kSpriteItem + ml::kItemKind, 2), PutWord(kTextItem + ml::kItemKind, 1);
  PutWord(mr::kPadTable + 0, mr::kUp), PutWord(mr::kPadTable + 4, mr::kRight), PutWord(mr::kPadTable + 8, mr::kDown),
      PutWord(mr::kPadTable + 12, mr::kLeft);
  // ABILITIES: record 344 -> 2553 (at 60, 0) -> record 256's children 2096..2140; dummy (c, r) at (64 + 32 c, 93 + 32 r).
  PutNode(Rec(344), El(2553), 1);
  PutEl(2553, 60, 0, 0, 0, Rec(256), 0);
  PutNode(Rec(256), El(2096), 45, 9);
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 5; ++c) PutEl(2128 + 5 * r + c, 64.f + 32.f * float(c), 93.f + 32.f * float(r), 30, 30, kPicItem, 4, 1);
  // SLIDER: record 338 -> 2549 (at 60, 0) -> record 141's children 2008..2060; slider_set k at (16, 68 + 24 k), anchor 1.
  PutNode(Rec(338), El(2549), 1);
  PutEl(2549, 60, 0, 0, 0, Rec(141), 0);
  PutNode(Rec(141), El(2008), 53, 9);
  for (int k = 0; k < 8; ++k) {
    PutEl(2043 + k, 16, 68.f + 24.f * float(k), 0, 0, Rec(kSliderGroupRec[k]), 1);
    PutNode(Rec(kSliderGroupRec[k]), El(kSliderPieces[k]), 4, 9);
    const int p = kSliderPieces[k];
    PutEl(p, 0, 0, 4, 16, kPicItem, 0), PutEl(p + 1, 4, 0, 140, 16, kPicItem, 0), PutEl(p + 2, 144, 0, 4, 16, kPicItem, 0);
    PutEl(p + 3, 3, 7, 142, 2, kSpriteItem, 0);
    PutFloat(El(p + 3) + ml::kElRunSx, 0.25f);  // the fill's run-time scale = the value's share (sub_833E8E78 +280)
    PutEl(2027 + k, 12, 59.f + 24.f * float(k), 130, 0, kTextItem, 0);  // a label: a text element (height 0)
    const float y = 118.f + 48.f * float(k);
    g_drawn[2027 + k] = B(144, y, 300, y + 22);   // label
    g_drawn[2018 + k] = B(120, y, 480, y + 48);   // band
    g_drawn[2035 + k] = B(444, y, 468, y + 22);   // number
  }
  // S114 ARROWS: the cursor row's arrows 724 / 725 (corsor_set1's children), drawn at row 2 (where the bar click puts the cursor).
  g_drawn[724] = B(124, 214, 140, 236), g_drawn[725] = B(452, 214, 468, 236);
  // S114 WM30LIST review: the 30 Years era strip's shape (q layout +16 --group 28 / 30): record 183 -> ScissorSet 503 (kind 12,
  // anchor 0 at 70, -22, 500 x 404: screen 140,-44..1140,764), the strip group 504 (item record 137 at 135, 11) holding the hidden
  // shadows 540 + c (70 + 118 c, 139, 140 x 238, anchor 4), ScissorEnd 505 (item id 12001), then a picture 506 at 600, 100 (40 x 40).
  PutWord(kScissorOn + ml::kItemKind, 12), PutWord(kScissorOn, 185);
  PutWord(kScissorOff + ml::kItemKind, 12), PutWord(kScissorOff, 12001);
  PutNode(Rec(183), El(503), 4);
  PutEl(503, 70, -22, 500, 404, kScissorOn, 0);
  PutEl(504, 135, 11, 0, 0, Rec(137), 0);
  PutEl(505, 0, 0, 0, 0, kScissorOff, 0);
  PutEl(506, 600, 100, 40, 40, kPicItem, 4);
  PutNode(Rec(137), El(540), 9, 9);
  for (int c = 0; c < 9; ++c) PutEl(540 + c, 70.f + 118.f * float(c), 139, 140, 238, kPicItem, 4, 1);
}

// The place search before PLACEBOX (src\mouse_editor.h PlaceOf: the record's children, or one child group down).
static ml::Rect FlatPlaced(uint32_t X, int32_t key, int32_t i) {
  const uint32_t rec = ml::Record(X, key), e = ml::Element(X, i);
  if (!rec || !e) return {};
  const ml::Place c = ml::EnterNode(ml::Root(), rec);
  const uint32_t kids = ml::Word(rec + ml::kNodeChildren), n = ml::Word(rec + ml::kNodeChildCount);
  return ml::LeafBox(kids && e >= kids && e < kids + ml::kElemStride * n ? c : ml::GroupHolding(c, rec, e), e);
}

struct Env {
  uint64_t frame = 100;
  bool scripted = false;
  uint32_t Rd(uint32_t a) const { return ml::Word(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return false; }
  // As src\mouse_mixin_page.h Env::IndexBox: the drawn box, else (Cells::placed_record) the layout's placement.
  mr::Box IndexBox(const mr::Rule& r, uint32_t page, int32_t index) const {
    if (!r.cells.settled || index < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    if (!X || index >= int32_t(Rd(X + mr::kLayElemCount))) return {};
    if (auto it = g_drawn.find(index); it != g_drawn.end()) return it->second;
    const int32_t key = mr::PlacedKey(*this, r, page);  // as the SDK Env (S114 WM30LIST: the page word, else the rule's constant key)
    if (key < 0 || g_plant == "no_placed") return {};
    const ml::Rect b = g_plant == "flat" ? FlatPlaced(X, key, index) : ml::PlacedBox(X, key, index);
    return mr::Box{b.x0, b.y0, b.x1, b.y1, b.set};
  }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    if (!r.cells.settled || element < 0) return {};
    const uint32_t X = mr::LayoutOf(*this, r, page);
    const int32_t i = X ? mr::LayoutIndex(*this, X, element, r.cells.remap) : -1;
    return i < 0 ? mr::Box{} : IndexBox(r, page, i);
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
};

static const mr::Rule* RuleNamed(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}
static bool Near(const ml::Rect& r, float x0, float y0, float x1, float y1) {
  auto eq = [](float a, float b) { return a > b - 0.01f && a < b + 0.01f; };
  return r.set && eq(r.x0, x0) && eq(r.y0, y0) && eq(r.x1, x1) && eq(r.y1, y1);
}
static int Signed(uint32_t w) { return int(int32_t(w)); }

// The mixin page at `page` (the mixin at page + 28): rows / columns, both wrapping, cursor (0, 0).
static void PlantMixin(uint32_t page, uint32_t vt, int rows, int cols) {
  const uint32_t obj = page + 28;
  PutWord(page, vt);
  PutWord(obj + mr::kMPadSlot, 0);
  PutWord(obj + mr::kMRow, 0), PutWord(obj + mr::kMRows, uint32_t(rows)), PutWord(obj + mr::kMRowWrap, 1), PutWord(obj + mr::kMRowOn, 1);
  PutWord(obj + mr::kMCol, 0), PutWord(obj + mr::kMCols, uint32_t(cols)), PutWord(obj + mr::kMColWrap, 1), PutWord(obj + mr::kMColOn, 1);
  PutWord(page + 656, kX);
}
static void MoveAxis(uint32_t obj, uint32_t cur, uint32_t count, int d) {
  const int n = Signed(ml::Word(obj + count));
  int v = Signed(ml::Word(obj + cur)) + d;
  v = n > 0 ? (v % n + n) % n : 0;
  PutWord(obj + cur, uint32_t(v));
}
// ABILITIES after a fill: the game's move, then only the cursor cell's dummy is drawn (sub_833F5350 / sub_833F5250).
static void AbilFill(uint32_t bits) {
  const uint32_t obj = kAbil + 28;
  if (bits & mr::kUp) MoveAxis(obj, mr::kMRow, mr::kMRows, -1);
  if (bits & mr::kDown) MoveAxis(obj, mr::kMRow, mr::kMRows, +1);
  if (bits & mr::kLeft) MoveAxis(obj, mr::kMCol, mr::kMCols, -1);
  if (bits & mr::kRight) MoveAxis(obj, mr::kMCol, mr::kMCols, +1);
  for (int k = 0; k < 10; ++k) g_drawn.erase(2128 + k);
  const int c = Signed(ml::Word(obj + mr::kMCol)), r = Signed(ml::Word(obj + mr::kMRow));
  g_drawn[2128 + 5 * r + c] = B(218.f + 64.f * float(c), 156.f + 64.f * float(r), 278.f + 64.f * float(c), 216.f + 64.f * float(r));
}
// SLIDER after a fill: UP / DOWN move the row; LEFT / RIGHT in the press word step row [obj+20]'s value word by 1 while the counter
// page+1368 is below 10 (each step counts it), clamped to [page+1232] .. [page+1228]; a fill with neither restarts the counter. At
// 10 the step reads only the held word +88 / the stick (sub_833E9140 +C4..+F4 -> sub_833E7AE0 +C4..+100), which this unit (as the
// press walk) never sets: the fill steps nothing and restarts the counter (sub_833E7AE0 +32C).
static void SliderFill(uint32_t bits) {
  const uint32_t obj = kSlider + 28;
  if (bits & mr::kUp) MoveAxis(obj, mr::kMRow, mr::kMRows, -1);
  if (bits & mr::kDown) MoveAxis(obj, mr::kMRow, mr::kMRows, +1);
  const uint32_t counter = kSlider + 1368;
  if (!(bits & (mr::kLeft | mr::kRight)) || Signed(ml::Word(counter)) >= 10) {
    PutWord(counter, 0);
    return;
  }
  const uint32_t a = kSlider + 1160 + 4 * ml::Word(obj + mr::kMRow);
  const int lo = Signed(ml::Word(kSlider + 1232)), hi = Signed(ml::Word(kSlider + 1228));
  int v = Signed(ml::Word(a)) + ((bits & mr::kRight) ? 1 : -1);
  PutWord(a, uint32_t(v < lo ? lo : v > hi ? hi : v));
  PutWord(counter, ml::Word(counter) + 1);
}
struct Walk {
  int fills = 0, accepts = 0;
  bool done = false;
};
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, void (*game)(uint32_t), int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    PutWord(obj + mr::kMPressWord, 0);
    mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    ++w.fills;
    if (st.bits & mr::kAccept) ++w.accepts;
    game(st.bits);
    w.done = st.done;
  }
  return w;
}

static int Suite() {
  g_fail = 0;
  BuildScene();
  Env e;
  const mr::Rule* grid = RuleNamed("cas_abilities_grid");
  const mr::Rule* sl = RuleNamed("cas_slider_overlay");
  CHECK(grid && sl, "the two rows are in kRules");
  if (!grid || !sl) return g_fail;
  CHECK(grid->cells.placed_record == 448 && sl->cells.placed_record == 448, "both rows place from the page's record [page + 448]");
  CHECK(sl->adapter && sl->adapter->value_element && sl->value.bar >= 0, "the slider row has a bar and the value_element adapter");

  // ---- The placement itself (mouse_layout::PlacedBox): the layout tool's screen boxes.
  CHECK(Near(ml::PlacedBox(kX, 344, 2128), 218, 156, 278, 216), "ABILITIES dummy 2128 (hidden) placed at 218,156..278,216");
  CHECK(Near(ml::PlacedBox(kX, 344, 2136), 410, 220, 470, 280), "ABILITIES dummy 2136 (col 3, row 1) placed at 410,220..470,280");
  CHECK(Near(ml::PlacedBox(kX, 338, 214), 160, 232, 440, 264), "SLIDER row 2 track 214 placed at 160,232..440,264 (two groups down)");
  CHECK(Near(ml::PlacedBox(kX, 338, 234), 160, 472, 440, 504), "SLIDER row 7 track 234 placed at 160,472..440,504");
  CHECK(!ml::PlacedBox(kX, 338, 2027).set, "a text label (height 0) has no placed box");
  CHECK(!ml::PlacedBox(kX, 344, 214).set, "an element not below the record has no placed box");
  PutWord(El(2553) + ml::kElHidden, 1);
  CHECK(!ml::PlacedBox(kX, 344, 2128).set, "below a hidden group (the list's mode) nothing is placed");
  PutWord(El(2553) + ml::kElHidden, 0);
  PutWord(Rec(344) + ml::kNodeSkip, 1);
  CHECK(!ml::PlacedBox(kX, 344, 2128).set, "a skipped record places nothing");
  PutWord(Rec(344) + ml::kNodeSkip, 0);
  // S114 WM30LIST review: the layout scissor (kind 12, sub_823C54C8 +E0..+128) clips what is drawn after it until a ScissorEnd: a card
  // past the strip's window is cut at x 1140, one wholly outside has no box (no click on an invisible card); after the End nothing.
  CHECK(Near(ml::PlacedBox(kX, 183, 540), 270, 62, 550, 538), "era shadow 0 inside the scissor: 270,62..550,538");
  CHECK(Near(ml::PlacedBox(kX, 183, 543), 978, 62, 1140, 538), "era shadow 3 cut at the scissor's right edge: 978,62..1140,538");
  CHECK(!ml::PlacedBox(kX, 183, 544).set, "era shadow 4 (1214..1494) wholly outside the scissor has a placed box");
  CHECK(Near(ml::PlacedBox(kX, 183, 506), 1160, 160, 1240, 240), "a picture after the ScissorEnd is not clipped: 1160,160..1240,240");
  PutWord(El(503) + ml::kElHidden, 1);  // a hidden ScissorSet is not drawn: it sets nothing
  CHECK(Near(ml::PlacedBox(kX, 183, 544), 1214, 62, 1494, 538), "with the ScissorSet hidden, shadow 4 is placed whole");
  PutWord(El(503) + ml::kElHidden, 0);

  // ---- The slider adapter: the gauge's track (fill - 2) and the number from the page's element tables.
  PlantMixin(kSlider, 0x821BEE28u, 8, 0);
  PutWord(kSlider + cr::kSliderKind, 13), PutWord(kSlider + 448, 338);
  for (int k = 0; k < 8; ++k) PutWord(kSlider + 980 + 4 * k, uint32_t(kSliderPieces[k] + 3)), PutWord(kSlider + 1012 + 4 * k, uint32_t(2035 + k));
  PutWord(kSlider + 1232, uint32_t(-100)), PutWord(kSlider + 1228, 100);
  const mr::Reader rd = mr::Reader::Of(e);
  constexpr int kBar = mr::kValuePartBar;
  CHECK(sl->adapter->value_element(rd, *sl, kSlider, 0, 2, kBar) == 214 && sl->adapter->value_element(rd, *sl, kSlider, 0, 0, kBar) == 134,
        "slider bar element of rows 2 / 0 = 214 / 134 (got %d / %d)", sl->adapter->value_element(rd, *sl, kSlider, 0, 2, kBar),
        sl->adapter->value_element(rd, *sl, kSlider, 0, 0, kBar));
  CHECK(sl->adapter->value_element(rd, *sl, kSlider, 0, 3, mr::kValuePartLeft) == 724 &&
            sl->adapter->value_element(rd, *sl, kSlider, 0, 3, mr::kValuePartRight) == 725,
        "slider row 3 arrows = 724 / 725");
  CHECK(sl->adapter->value_element(rd, *sl, kSlider, 0, 8, kBar) == -1, "slider row 8 (past the tables) = none");
  const mr::Box track2 = mr::ValueBox(e, *sl, kSlider, mr::Cell{0, 2, true}, kBar);
  CHECK(Near(ml::Rect{track2.x0, track2.y0, track2.x1, track2.y1, track2.set}, 160, 232, 440, 264), "ValueBox(row 2, bar) = the placed track");

  // ---- SLIDER end to end: a bar click on row 2 at value -26 (37 % of -100 .. 100), then a drag to 0, then the right arrow (+1),
  // then the bar's two ends: -100, and +100 (200 steps: 219 pressed fills, the page's counter restart every 11th).
  mr::State s;
  const uint32_t sobj = kSlider + 28;
  mr::NoteFill(s, e, sobj);
  CHECK(mr::InputRule(s) == sl, "the slider page selects its row");
  const float y2 = 245.f;
  CHECK(mr::Click(s, e, 160.f + 0.37f * 280.f, y2), "(slider) bar click taken");
  CHECK(mr::Unpack(s.want.load()).val == mr::kValBar, "(slider) the click is a bar click");
  RunFills(s, e, sobj, SliderFill, 80);
  CHECK(ml::Word(sobj + mr::kMRow) == 2 && Signed(ml::Word(kSlider + 1168)) == -26, "(slider) bar click: row %u, value %d (want 2, -26)",
        ml::Word(sobj + mr::kMRow), Signed(ml::Word(kSlider + 1168)));
  CHECK(mr::Drag(s, e, 300.f, y2), "(slider) drag taken");
  RunFills(s, e, sobj, SliderFill, 80);
  CHECK(Signed(ml::Word(kSlider + 1168)) == 0, "(slider) drag to the middle: value %d (want 0)", Signed(ml::Word(kSlider + 1168)));
  mr::Release(s);
  CHECK(mr::Click(s, e, 460.f, y2 - 20.f), "(slider) right arrow click taken");
  RunFills(s, e, sobj, SliderFill, 20);
  CHECK(Signed(ml::Word(kSlider + 1168)) == 1, "(slider) the right arrow: value %d (want 1)", Signed(ml::Word(kSlider + 1168)));
  CHECK(mr::Click(s, e, 160.5f, y2), "(slider) left end click taken");
  RunFills(s, e, sobj, SliderFill, 300);
  mr::Release(s);
  CHECK(Signed(ml::Word(kSlider + 1168)) == -100, "(slider) the bar's left end: value %d (want -100)", Signed(ml::Word(kSlider + 1168)));
  CHECK(mr::Click(s, e, 439.5f, y2), "(slider) right end click taken");
  RunFills(s, e, sobj, SliderFill, 300);
  mr::Release(s);
  CHECK(Signed(ml::Word(kSlider + 1168)) == 100, "(slider) the bar's right end, 200 steps away: value %d (want 100)",
        Signed(ml::Word(kSlider + 1168)));

  // ---- ABILITIES grid (mode 1): a click on a hidden cell walks there and picks it.
  PlantMixin(kAbil, 0x821C0228u, 2, 5);
  PutWord(kAbil + cr::kAbilityMode, 1), PutWord(kAbil + 448, 344);
  AbilFill(0);  // the cursor cell (0, 0) is drawn
  mr::State a;
  const uint32_t aobj = kAbil + 28;
  mr::NoteFill(a, e, aobj);
  CHECK(mr::InputRule(a) == grid, "the ABILITIES page in mode 1 selects the grid row");
  const mr::Cell c = mr::CellAt(e, *grid, aobj, 440, 250);
  CHECK(c.ok && c.col == 3 && c.row == 1, "(grid) the hidden cell (3, 1) is under (440, 250): ok %d col %d row %d", c.ok, c.col, c.row);
  CHECK(mr::Click(a, e, 440, 250), "(grid) click on a hidden cell taken");
  const Walk w = RunFills(a, e, aobj, AbilFill, 30);
  CHECK(ml::Word(aobj + mr::kMCol) == 3 && ml::Word(aobj + mr::kMRow) == 1 && w.accepts == 1,
        "(grid) walked to col %u row %u, %d accepts (want 3, 1, 1)", ml::Word(aobj + mr::kMCol), ml::Word(aobj + mr::kMRow), w.accepts);
  return g_fail;
}

int main() {
  int bad = 0;
  g_plant.clear();
  const int fails = Suite();
  std::printf("%s checks (%d failing)\n", fails ? "FAIL" : "PASS", fails);
  if (fails) bad = 1;
  for (const char* p : {"flat", "no_placed"}) {
    g_plant = p;
    std::printf("-- plant %s:\n", p);
    const int f = Suite();
    std::printf("plant %s: %d failing checks (%s)\n", p, f, f ? "seen" : "NOT SEEN");
    if (!f) bad = 1;
  }
  std::printf("%s mouse_placebox_unit\n", bad ? "FAIL" : "PASS");
  return bad;
}
