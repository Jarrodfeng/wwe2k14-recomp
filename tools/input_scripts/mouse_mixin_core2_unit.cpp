// S114 MOUSECORE2: unit for the core additions of src/mouse_mixin_page_rules.h (the held-word press path, the layout id remap, the
// group / record cells, the LB / RB element from a page word, the page arrows, the wheel that turns pages, the wheel's CountCell, the
// arena_categories LB / RB elements). Pure: planted guest words in a map, planted boxes, no game, no SDK. The pages' reactions are
// modelled after the game's code named at each case (the held repeat of sub_833F43B8 / sub_828F7DE8, the per-fill held step of
// sub_8333EAD8 / sub_83339D10).
//   mouse_mixin_core2_unit                 run every case (exit 0 = all pass)
//   mouse_mixin_core2_unit --plant NAME    NAME = held_as_press (the held bits go into the press word +56, as the S114 core pressed)
//                                          | remap_ignored (a remapped layout's number read as an index) | group_ignored (a group
//                                          rule's child numbers read as element numbers) | tab_word_ignored (the LB / RB element
//                                          page word not read) | arrows_ignored (the page arrows' boxes not asked) | wheel_pages_off
//                                          (Rule::wheel_pages not read) | arena_no_tabs (the arena row without its LB / RB elements):
//                                          the checks must SEE the plant, so it exits 1 (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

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
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
static int GetByte(uint32_t a) { return int((rd(a & ~3u) >> ((3u - (a & 3u)) * 8u)) & 0xFFu); }
static void PutByte(uint32_t a, int v) {
  const uint32_t sh = (3u - (a & 3u)) * 8u;
  put(a & ~3u, (rd(a & ~3u) & ~(0xFFu << sh)) | (uint32_t(v & 0xFF) << sh));
}

// Boxes by the rule's element number (ElementBox), by the layout's element index (IndexBox), by tab element (TabBox) and the arrows.
static std::map<int, mr::Box> g_drawn, g_index;
struct Env {
  uint64_t frame = 100;
  bool scripted = false, busy = false;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return busy; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    const auto it = g_drawn.find(element);
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box IndexBox(const mr::Rule&, uint32_t, int32_t index) const {
    const auto it = g_index.find(index);
    return it == g_index.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    mr::Rule rr = r;
    if (g_plant == "group_ignored") rr.cells.group = -1;
    return mr::DrawnCellBox(*this, rr, page, col, row);
  }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const {
    const int32_t el = g_plant == "tab_word_ignored" ? (rb ? r.cells.rb_element : r.cells.lb_element) : mr::TabElement(*this, r, page, rb);
    return ElementBox(r, page, el);
  }
};
// The same with the page arrows' boxes (the SDK Env's ArrowBox: the drawn boxes of left_element / right_element).
struct ArrowEnv : Env {
  mr::Box ArrowBox(const mr::Rule& r, uint32_t page, uint32_t, bool right) const {
    return ElementBox(r, page, right ? r.cells.right_element : r.cells.left_element);
  }
};
// A layout whose element numbers go through the id remap (the SDK Env's ElementBox: LayoutIndex, then the recorder's box by index).
struct RemapEnv : Env {
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    const uint8_t mode = g_plant == "remap_ignored" ? mr::kRemapIndex : r.cells.remap;
    const int32_t i = mr::LayoutIndex(*this, mr::LayoutOf(*this, r, page), element, mode);
    return i < 0 ? mr::Box{} : IndexBox(r, page, i);
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
};

static void PlantPadTable() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
}
static void PlantPage(const mr::Rule& r, uint32_t obj, int rows, int wrap_row, int cur_row) {
  put(obj - r.page_off, r.page_vt);
  put(obj + mr::kMPadSlot, 0);
  put(obj + mr::kMRow, uint32_t(cur_row)), put(obj + mr::kMRows, uint32_t(rows)), put(obj + mr::kMRowWrap, uint32_t(wrap_row));
  put(obj + mr::kMRowOn, 1), put(obj + mr::kMColOn, 1);
}

// The pages' reactions after each fill (the game's update reading the words our fill left).
enum class Page { PressRows, HeldRows, CasValue, CabValue, None };
static Page g_page = Page::None;
static uint32_t g_value_at = 0;  // the value byte of the value pages
static int g_cas_count = 0, g_cas_steps = 0;
static void PageReacts(const mr::Rule& r, uint32_t obj) {
  const uint32_t press = rd(obj + mr::kMPressWord), held = rd(obj + mr::kMHeldWord);
  const auto move_row = [&](int d) {
    const int n = int(rd(obj + mr::kMRows)), wrap = int(rd(obj + mr::kMRowWrap));
    int v = int(rd(obj + mr::kMRow)) + d;
    if (v < 0) v = wrap ? n - 1 : 0;
    if (v >= n) v = wrap ? 0 : n - 1;
    put(obj + mr::kMRow, uint32_t(v));
  };
  switch (g_page) {
    case Page::PressRows:  // the shared move sub_823BC968 on the press word
      if (press & mr::kUp) move_row(-1);
      if (press & mr::kDown) move_row(+1);
      break;
    case Page::HeldRows:  // a page that moves its rows from the held word, one step per held fill (sub_83339D10's form)
      if (held & mr::kUp) move_row(-1);
      if (held & mr::kDown) move_row(+1);
      break;
    case Page::CasValue: {  // sub_833F43B8 / sub_828F7DE8: the repeat counter on the held word, 1..99
      if (press & mr::kUp) move_row(-1);
      if (press & mr::kDown) move_row(+1);
      const int d = (held & mr::kLeft) ? -1 : (held & mr::kRight) ? 1 : 0;
      if (!d) {
        g_cas_count = 0, g_cas_steps = 0;
        break;
      }
      ++g_cas_count;
      int step = 0;
      if (g_cas_steps <= 5) {
        if (g_cas_count % 5 == 0) ++g_cas_steps, step = d;
      } else if (g_cas_count % 2 == 0) {
        step = 2 * d;
      }
      int v = GetByte(g_value_at) + step;
      PutByte(g_value_at, v < 1 ? 1 : v > 99 ? 99 : v);
      break;
    }
    case Page::CabValue: {  // sub_8333EAD8: +-1 on every held fill, 0..255
      if (press & mr::kUp) move_row(-1);
      if (press & mr::kDown) move_row(+1);
      const int d = (held & mr::kLeft) ? -1 : (held & mr::kRight) ? 1 : 0;
      int v = GetByte(g_value_at) + d;
      PutByte(g_value_at, v < 0 ? 0 : v > 255 ? 255 : v);
      break;
    }
    case Page::None: break;
  }
  (void)r;
}

struct Walk {
  int fills = 0, presses = 0, holds = 0, accepts = 0, lbs = 0, rbs = 0, lefts = 0, rights = 0;
  uint32_t bits[16] = {}, held[16] = {};
  bool done = false;
};
static uint32_t g_player_held = 0;
// Fill the page until the action is done: the tick clears +56 / +60 (sub_823BD358 +24 / +40), the game's fill puts the player's held
// bits in +60, our step runs, its press bits go into +56 and its held bits into +60 (the SDK's OnFill), then the page reacts.
template <class E>
static Walk RunFills(mr::State& s, E& e, uint32_t obj, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, 0), put(obj + mr::kMHeldWord, g_player_held);
    const int ri = mr::NoteFill(s, e, obj);
    mr::StepResult st = mr::Step(s, e, obj);
    if (g_plant == "held_as_press") st.bits |= st.held, st.held = 0;
    mr::NoteHeld(s, obj, st.held, e.frame);
    put(obj + mr::kMPressWord, st.bits);
    put(obj + mr::kMHeldWord, rd(obj + mr::kMHeldWord) | mr::TakeHeld(s, obj, e.frame));
    if (w.fills < 16) w.bits[w.fills] = st.bits, w.held[w.fills] = st.held;
    ++w.fills;
    const uint32_t dirs = mr::kUp | mr::kDown | mr::kLeft | mr::kRight;
    if (st.bits & dirs) ++w.presses;
    if (st.held & dirs) ++w.holds;
    if ((st.bits | st.held) & mr::kLeft) ++w.lefts;
    if ((st.bits | st.held) & mr::kRight) ++w.rights;
    if (st.bits & mr::kAccept) ++w.accepts;
    if (st.bits & mr::kLb) ++w.lbs;
    if (st.bits & mr::kRb) ++w.rbs;
    if (ri >= 0) PageReacts(s.table[ri], obj);
    w.done = st.done;
  }
  return w;
}

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantPadTable();
  const int msi = RuleIndex("moveset_categories");
  CHECK(msi >= 0, "the moveset row is missing");
  if (msi < 0) return 1;
  const mr::Rule MS = mr::kRules[msi];  // a plain page: page_off 28, kMixinRow, pad table, cells 776 + k of [page+636]

  // ---- (7) core.inc arena_categories: LB / RB indicators 303 / 304 (CARI p24/7000 record 199, the same layout [[0x839294B4]+116]
  // that sub_8338D300 stores at +32 of the list object and of the part list that draws record 199).
  {
    const int ai = RuleIndex("arena_categories");
    CHECK(ai >= 0, "arena row missing");
    if (ai >= 0) {
      mr::Rule a = mr::kRules[ai];
      if (g_plant == "arena_no_tabs") a.cells.lb_element = -1, a.cells.rb_element = -1;
      CHECK(a.cells.lb_element == 303 && a.cells.rb_element == 304 && a.cells.lb_off == 0 && a.cells.rb_off == 0,
            "arena_categories LB / RB %d / %d (want 303 / 304)", a.cells.lb_element, a.cells.rb_element);
      CHECK(a.cells.first == 333 && a.cells.band_first == 323 && a.cells.layout_via == 884 && a.cells.layout_off == 32,
            "arena_categories cells changed");
    }
    // Every core row (src\mouse_rules\core.inc, by name: the family rows follow it in kRules and may set the new fields) still sets
    // none of the S114 MOUSECORE2 fields but the arena tabs.
    for (const char* core : {"moveset_categories", "arena_categories", "message_box_list"}) {
      const int i = RuleIndex(core);
      CHECK(i >= 0, "core row %s missing", core);
      if (i < 0) continue;
      const mr::Rule& r = mr::kRules[i];
      CHECK(!r.held_walk && !r.wheel_pages && !r.value.held && r.cells.remap == mr::kRemapRefuse && r.cells.group < 0 && !r.cells.lb_off &&
                !r.cells.rb_off && r.cells.left_element < 0 && r.cells.right_element < 0,
            "core row %s sets a MOUSECORE2 field", r.name);
    }
  }

  // ---- (1a) a HELD value bar, the CAS / Universe attribute repeat (sub_833F43B8 / sub_828F7DE8): the 5th held fill steps 1, six
  // times, then 2 on every even fill. Row 2's value byte page+0x102 = 10, range 1..99, bar 902 at x 300..500. A click at value 47:
  // walk on the row (it is the cursor's), then LEFT / RIGHT held in +60 (never +56) until the byte is 47 exactly (the last unit
  // after a released fill: the 2-steps would pass it).
  {
    mr::Rule vr[1] = {MS};
    vr[0].value.word = 0x100, vr[0].value.size = 1, vr[0].value.word_step = 1, vr[0].value.min = 1, vr[0].value.max = 99;
    vr[0].value.bar = 900, vr[0].value.rows = 1ull << 2, vr[0].value.held = true;
    g_drawn.clear();
    for (int k = 0; k < 6; ++k) {
      const float y = 100.f + 24.f * float(k);
      g_drawn[776 + k] = mr::Box{24, y + 4, 120, y + 20, true};
      g_drawn[759 + k] = mr::Box{0, y, 512, y + 24, true};  // the row band (the whole row)
      g_drawn[900 + k] = mr::Box{300, y + 8, 500, y + 16, true};
      g_drawn[950 + k] = mr::Box{300, y, 330, y + 24, true};  // S114 ARROWS: the left / right arrow glyphs
      g_drawn[970 + k] = mr::Box{370, y, 400, y + 24, true};
    }
    const uint32_t obj = 0x50000000u + 28, page = obj - 28;
    PlantPage(vr[0], obj, 6, 0, 2);
    g_value_at = page + 0x102, PutByte(g_value_at, 10);
    g_page = Page::CasValue, g_cas_count = 0, g_cas_steps = 0;
    Env e;
    mr::State s;
    s.table = vr, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    const float y2 = 100.f + 24.f * 2 + 12;
    const float x47 = 300.f + 200.f * float(47 - 1) / float(99 - 1);
    CHECK(mr::Click(s, e, x47, y2), "(held bar) click taken");
    const Walk w = RunFills(s, e, obj, 400);
    CHECK(GetByte(g_value_at) == 47 && w.done && w.presses == 0 && w.accepts == 0 && w.holds > 0,
          "(held bar) value %d after %d fills, %d presses in +56, %d holds, done %d (want 47, 0 presses)", GetByte(g_value_at), w.fills,
          w.presses, w.holds, int(w.done));
    // Down to 12 from 47: LEFT held; exact again.
    const float x12 = 300.f + 200.f * float(12 - 1) / float(99 - 1);
    CHECK(mr::Click(s, e, x12, y2), "(held bar) second click taken");
    const Walk d = RunFills(s, e, obj, 400);
    CHECK(GetByte(g_value_at) == 12 && d.done && d.rights == 0, "(held bar) value %d (want 12), %d rights", GetByte(g_value_at), d.rights);
    // (1a) arrows, held: a click on row 2's right arrow = one unit up (12 -> 13): held until the word changed.
    mr::Rule va[1] = {vr[0]};
    va[0].value.bar = -1, va[0].value.left = 950, va[0].value.right = 970, va[0].value.arrow_step = 1;
    mr::State s2;
    s2.table = va, s2.table_count = 1;
    mr::NoteFill(s2, e, obj);
    CHECK(mr::Click(s2, e, 390, y2), "(held arrows) click taken");
    const Walk a = RunFills(s2, e, obj, 60);
    CHECK(GetByte(g_value_at) == 13 && a.done && a.accepts == 0 && a.presses == 0, "(held arrows) value %d (want 13), %d presses",
          GetByte(g_value_at), a.presses);
    CHECK(mr::Click(s2, e, 310, y2), "(held arrows) left click taken");
    RunFills(s2, e, obj, 60);
    CHECK(GetByte(g_value_at) == 12, "(held arrows) left: value %d (want 12)", GetByte(g_value_at));
    // The player holds a direction on the pad (the game's fill put it in +60): the controller wins, nothing of the mouse is pressed.
    CHECK(mr::Click(s2, e, 390, y2), "(held arrows) click before the player's hold");
    g_player_held = mr::kDown;
    const Walk p = RunFills(s2, e, obj, 3);
    g_player_held = 0;
    CHECK(p.holds == 0 && p.presses == 0 && p.done && !mr::Unpack(s2.want.load()).valid, "(held) the mouse held %d over the player's hold",
          p.holds);
    // (review) The last unit when the page's counter is still running: 7 up from a zero counter (six 1-steps by the 30th held fill,
    // then the next step is the 32nd fill's 2: holding on with one unit left would land 1 past), and a re-aim in the middle of a
    // running walk (a drag / a second click: the counter keeps counting through it, already at the 2-steps). Both land exactly.
    {
      const auto xv = [](int v) { return 300.f + 200.f * float(v - 1) / float(99 - 1); };
      const int from = GetByte(g_value_at);
      mr::NoteFill(s, e, obj);  // the bar rule's state has the page again (the arrows' state filled meanwhile)
      CHECK(mr::Click(s, e, xv(from + 7), y2), "(held run) click taken");
      const Walk r7 = RunFills(s, e, obj, 400);
      CHECK(GetByte(g_value_at) == from + 7 && r7.done, "(held run) 7 up from %d: value %d (want %d)", from, GetByte(g_value_at), from + 7);
      CHECK(mr::Click(s, e, xv(90), y2), "(held run) the long click taken");
      const Walk part = RunFills(s, e, obj, 50);
      const int mid = GetByte(g_value_at);
      CHECK(!part.done && g_cas_steps > 5, "(held run) the walk to 90 is not in its 2-steps after 50 fills (value %d)", mid);
      CHECK(mr::Click(s, e, xv(mid + 1), y2), "(held run) the re-aim taken");
      RunFills(s, e, obj, 400);
      CHECK(GetByte(g_value_at) == mid + 1, "(held run) re-aimed one up from %d: value %d (want %d)", mid, GetByte(g_value_at), mid + 1);
    }
    g_page = Page::None;
  }

  // ---- (1a) a HELD value that steps on every held fill (the CAB value page, sub_8333EAD8: row 4, 0..255): 0 -> 200 exactly.
  {
    mr::Rule vr[1] = {MS};
    vr[0].value.word = 0x200, vr[0].value.size = 1, vr[0].value.word_step = 0, vr[0].value.min = 0, vr[0].value.max = 255;
    vr[0].value.bar = 900, vr[0].value.rows = 1ull << 4, vr[0].value.held = true;
    const uint32_t obj = 0x50100000u + 28, page = obj - 28;
    PlantPage(vr[0], obj, 6, 0, 4);
    g_value_at = page + 0x200, PutByte(g_value_at, 0);
    g_page = Page::CabValue;
    Env e;
    mr::State s;
    s.table = vr, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 300.f + 200.f * 200.f / 255.f + 0.1f, 100.f + 24.f * 4 + 12), "(cab held) click taken");
    const Walk w = RunFills(s, e, obj, 600);
    CHECK(GetByte(g_value_at) == 200 && w.done && w.holds == 200, "(cab held) value %d after %d holds (want 200, 200)", GetByte(g_value_at),
          w.holds);
    g_page = Page::None;
  }

  // ---- (1b) a HELD cursor walk (Rule::held_walk: a page that moves its rows from +60 on every held fill, sub_83339D10's form): a
  // hover on row 3 from 0 holds DOWN three fills (nothing in +56); a click on row 1 holds UP twice, then the accept in +56.
  {
    mr::Rule hw[1] = {MS};
    hw[0].held_walk = true;
    g_drawn.clear();
    for (int k = 0; k < 6; ++k) g_drawn[776 + k] = mr::Box{24, 100.f + 24.f * float(k), 400, 124.f + 24.f * float(k), true};
    const uint32_t obj = 0x50200000u + 28;
    PlantPage(hw[0], obj, 6, 0, 0);
    g_page = Page::HeldRows;
    Env e;
    mr::State s;
    s.table = hw, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Hover(s, e, 50, 100.f + 24.f * 3 + 5), "(held walk) hover taken");
    const Walk h = RunFills(s, e, obj, 30);
    CHECK(rd(obj + mr::kMRow) == 3 && h.holds == 3 && h.presses == 0 && h.accepts == 0 && h.held[0] == mr::kDown,
          "(held walk) row %u, %d holds, %d presses (want 3, 3, 0)", rd(obj + mr::kMRow), h.holds, h.presses);
    CHECK(mr::Click(s, e, 50, 100.f + 24.f * 1 + 5), "(held walk) click taken");
    const Walk c = RunFills(s, e, obj, 30);
    CHECK(rd(obj + mr::kMRow) == 1 && c.holds == 2 && c.accepts == 1, "(held walk) click: row %u, %d holds, %d accepts", rd(obj + mr::kMRow),
          c.holds, c.accepts);
    // A plain rule on the same page never holds: its presses go to +56 (bit for bit as before).
    mr::Rule pl[1] = {MS};
    g_page = Page::PressRows;
    mr::State s2;
    s2.table = pl, s2.table_count = 1;
    mr::NoteFill(s2, e, obj);
    CHECK(mr::Hover(s2, e, 50, 100.f + 24.f * 4 + 5), "(plain) hover taken");
    const Walk p = RunFills(s2, e, obj, 30);
    CHECK(rd(obj + mr::kMRow) == 4 && p.holds == 0 && p.presses == 3, "(plain) row %u, %d holds, %d presses", rd(obj + mr::kMRow), p.holds,
          p.presses);
    g_page = Page::None;
  }
  // TakeHeld: once, for the same mixin in the same frame only.
  {
    mr::State s;
    mr::NoteHeld(s, 0x1000, mr::kRight, 7);
    CHECK(mr::TakeHeld(s, 0x2000, 7) == 0 && mr::TakeHeld(s, 0x1000, 7) == 0, "(take) another mixin's take kept the bits");
    mr::NoteHeld(s, 0x1000, mr::kRight, 7);
    CHECK(mr::TakeHeld(s, 0x1000, 8) == 0, "(take) a later frame took them");
    mr::NoteHeld(s, 0x1000, mr::kRight, 9);
    CHECK(mr::TakeHeld(s, 0x1000, 9) == mr::kRight && mr::TakeHeld(s, 0x1000, 9) == 0, "(take) not exactly once");
  }

  // ---- (2) the layout id remap (sub_823BF6B8 -> sub_82411690): X+40 / X+48 set, {key, index} records at [[X+48]], count [[X+48]+8].
  {
    const uint32_t X = 0x51000000u, M = 0x51100000u, R = 0x51200000u;
    put(X + mr::kLayElems, 0x51300000u), put(X + mr::kLayElemCount, 50), put(X + mr::kLayById, 1), put(X + mr::kLayRemap, M);
    put(M, R), put(M + 8, 4);
    const uint32_t keys[4] = {0x150012, 0x150013, 0x150014, 0x15001B}, idx[4] = {37, 38, 39, 60};
    for (int k = 0; k < 4; ++k) put(R + 8u * uint32_t(k), keys[k]), put(R + 8u * uint32_t(k) + 4, idx[k]);
    Env e;
    CHECK(mr::LayoutIndex(e, X, 0x150013, mr::kRemapKey) == 38, "(remap) key 0x150013 -> %d (want 38)", mr::LayoutIndex(e, X, 0x150013, mr::kRemapKey));
    CHECK(mr::LayoutIndex(e, X, 0x15001B, mr::kRemapKey) == -1, "(remap) an index past the count was accepted");
    CHECK(mr::LayoutIndex(e, X, 0x150099, mr::kRemapKey) == -1, "(remap) a key with no record was accepted");
    CHECK(mr::LayoutIndex(e, X, 0x150013, mr::kRemapRefuse) == -1 && mr::LayoutIndex(e, X, 38, mr::kRemapIndex) == 38,
          "(remap) refuse / index modes");
    put(X + mr::kLayById, 0);  // no remap: the number is the index, whatever the mode
    CHECK(mr::LayoutIndex(e, X, 12, mr::kRemapRefuse) == 12 && mr::LayoutIndex(e, X, 50, mr::kRemapKey) == -1, "(remap) a plain layout");
    put(X + mr::kLayById, 1);
    // A rule naming keys (the Streak Victims' name keys 0x150012 + k) finds its rows' drawn boxes by the resolved index.
    mr::Rule kr = MS;
    kr.cells.layout_off = 264, kr.cells.first = 0x150012, kr.cells.band_first = -1, kr.cells.remap = mr::kRemapKey;
    const uint32_t obj = 0x51400000u + 28, page = obj - 28;
    PlantPage(kr, obj, 3, 0, 0);
    put(page + 264, X);
    g_index.clear();
    for (int k = 0; k < 3; ++k) g_index[37 + k] = mr::Box{0, 100.f + 24.f * float(k), 400, 124.f + 24.f * float(k), true};
    RemapEnv re;
    const mr::Cell c = mr::CellAt(re, kr, obj, 50, 100.f + 24.f * 2 + 5);
    CHECK(c.ok && c.row == 2, "(remap) the row under key 0x150014's box: ok %d row %d (want row 2)", int(c.ok), c.row);
  }

  // ---- (3) group / record cells: child k of a layout group (sub_823BE9A0) or of a record node (sub_823BF640 + sub_82A1A2E8).
  {
    const uint32_t X = 0x52000000u, arr = 0x52100000u, G = 0x52200000u, REC = 0x52300000u;
    put(X + mr::kLayElems, arr), put(X + mr::kLayElemCount, 1200), put(X + mr::kLayGroups, G), put(X + mr::kLayGroupCount, 100);
    // groups 77 + k (k < 14): nine children from element 742 + 9k (the Universe attribute gauges, MnLayHD p12/7000)
    for (int k = 0; k < 14; ++k) {
      put(G + 16u * uint32_t(77 + k), 9), put(G + 16u * uint32_t(77 + k) + 4, arr + 192u * uint32_t(742 + 9 * k));
    }
    // record nodes by index (X+40 = 0): node 276 has 40 children from element 500
    put(X + mr::kLayRecords, REC), put(X + mr::kLayRecordCount, 300);
    put(REC + 124u * 276 + mr::kNodeChildCount, 40), put(REC + 124u * 276 + mr::kNodeChildren, arr + 192u * 500);
    Env e;
    CHECK(mr::GroupChildIndex(e, X, 79, 1, mr::kGroupTable) == 743 + 18, "(group) group 79 child 1 -> %d (want 761)",
          mr::GroupChildIndex(e, X, 79, 1, mr::kGroupTable));
    CHECK(mr::GroupChildIndex(e, X, 79, 9, mr::kGroupTable) == -1 && mr::GroupChildIndex(e, X, 100, 0, mr::kGroupTable) == -1,
          "(group) out of the group / table");
    CHECK(mr::GroupChildIndex(e, X, 276, 18, mr::kGroupRecord) == 518 && mr::GroupChildIndex(e, X, 276, 40, mr::kGroupRecord) == -1,
          "(record) record 276 child 18 -> %d (want 518)", mr::GroupChildIndex(e, X, 276, 18, mr::kGroupRecord));
    put(X + mr::kLayById, 1), put(REC + 124u * 5, 276);  // by id: the node whose id word is 276 (the 6th)
    put(REC + 124u * 5 + mr::kNodeChildCount, 4), put(REC + 124u * 5 + mr::kNodeChildren, arr + 192u * 900);
    CHECK(mr::GroupChildIndex(e, X, 276, 2, mr::kGroupRecord) == 902, "(record) by id -> %d (want 902)",
          mr::GroupChildIndex(e, X, 276, 2, mr::kGroupRecord));
    put(X + mr::kLayById, 0);
    // A rule whose row k is child 1 (the gauge's _C) of group 77 + k: the pointer on row 5's gauge box (index 743 + 45) is row 5.
    mr::Rule gr[1] = {MS};
    gr[0].cells.layout_off = 336, gr[0].cells.first = 1, gr[0].cells.row_step = 0, gr[0].cells.band_first = -1;
    gr[0].cells.group = 77, gr[0].cells.group_row_step = 1, gr[0].cells.group_kind = mr::kGroupTable;
    const uint32_t obj = 0x52400000u + 28, page = obj - 28;
    PlantPage(gr[0], obj, 14, 0, 0);
    put(page + 336, X);
    g_drawn.clear(), g_index.clear();
    for (int k = 0; k < 14; ++k) {
      g_index[743 + 9 * k] = mr::Box{100, 50.f + 20.f * float(k), 300, 66.f + 20.f * float(k), true};
      g_drawn[k] = mr::Box{100, 50.f + 20.f * float(k), 300, 66.f + 20.f * float(k), true};  // what "child number = element" would find
    }
    g_drawn.erase(1);  // (the element numbering reads child 1 as element 1 for every row: only row 0's box would be found)
    Env ge;
    const mr::Cell c = mr::CellAt(ge, gr[0], obj, 150, 50.f + 20.f * 5 + 5);
    CHECK(c.ok && c.row == 5, "(group) the row under group 82's child 1: ok %d row %d (want 5)", int(c.ok), c.row);
    // The record form: row k = child 18 + k of record 276 (the story CONDITIONS page).
    mr::Rule rr[1] = {gr[0]};
    rr[0].cells.first = 18, rr[0].cells.row_step = 1, rr[0].cells.group = 276, rr[0].cells.group_row_step = 0;
    rr[0].cells.group_kind = mr::kGroupRecord;
    g_index.clear();
    for (int k = 0; k < 8; ++k) g_index[518 + k] = mr::Box{100, 300.f + 20.f * float(k), 300, 316.f + 20.f * float(k), true};
    const mr::Cell c2 = mr::CellAt(ge, rr[0], obj, 150, 300.f + 20.f * 3 + 5);
    CHECK(c2.ok && c2.row == 3, "(record) the row under record 276's child 21: ok %d row %d (want 3)", int(c2.ok), c2.row);
    // Adapter::group: the group comes from the page (a run-time group).
    static const mr::Adapter kGroupFromPage{.group = [](mr::Reader r, const mr::Rule&, uint32_t pg, int, int row) {
      return int(r(pg + 400)) + row;
    }};
    mr::Rule ag[1] = {gr[0]};
    ag[0].adapter = &kGroupFromPage, ag[0].cells.group = 0;
    put(page + 400, 80);  // rows start at group 80 (= row 3 of the plain rule)
    g_index.clear();
    for (int k = 0; k < 14; ++k) g_index[743 + 9 * k] = mr::Box{100, 50.f + 20.f * float(k), 300, 66.f + 20.f * float(k), true};
    const mr::Cell c3 = mr::CellAt(ge, ag[0], obj, 150, 50.f + 20.f * 5 + 5);
    CHECK(c3.ok && c3.row == 2, "(group adapter) row %d (want 2: group 82 = 80 + 2)", c3.row);
  }

  // ---- (4) the LB / RB indicator element from a page word (the moveset lists: [page+1352] = 484 / 538 / 560, RB = that + 1).
  {
    mr::Rule tr[1] = {MS};
    tr[0].cells.lb_off = 1352, tr[0].cells.rb_off = 1352, tr[0].cells.lb_element = -1, tr[0].cells.rb_element = 1;
    const uint32_t obj = 0x53000000u + 28, page = obj - 28;
    PlantPage(tr[0], obj, 14, 1, 0);
    put(page + 1352, 538);
    g_drawn.clear();
    g_drawn[538] = mr::Box{200, 0, 240, 8, true}, g_drawn[539] = mr::Box{300, 0, 340, 8, true};
    g_drawn[484] = mr::Box{500, 0, 540, 8, true}, g_drawn[485] = mr::Box{600, 0, 640, 8, true};
    Env e;
    CHECK(mr::TabElement(e, tr[0], page, false) == 538 && mr::TabElement(e, tr[0], page, true) == 539, "(tab word) %d / %d",
          mr::TabElement(e, tr[0], page, false), mr::TabElement(e, tr[0], page, true));
    mr::State s;
    s.table = tr, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Click(s, e, 210, 3), "(tab word) the 538 indicator click not taken");
    const Walk w = RunFills(s, e, obj, 5);
    CHECK(w.lbs == 1 && w.rbs == 0 && w.done, "(tab word) LB %d RB %d", w.lbs, w.rbs);
    put(page + 1352, 484);  // 25 tabs: the indicators move to 484 / 485
    CHECK(!mr::Click(s, e, 210, 3) && mr::Click(s, e, 610, 3), "(tab word) the page word's new pair not followed");
    const Walk r = RunFills(s, e, obj, 5);
    CHECK(r.rbs == 1 && r.lbs == 0, "(tab word) RB %d", r.rbs);
  }
  // ---- (4) page arrows (the arena slot list's 68 / 69): a click = one LEFT / RIGHT press, one per tick; a held_walk page holds it.
  {
    mr::Rule ar[1] = {MS};
    ar[0].cells.left_element = 68, ar[0].cells.right_element = 69;
    const uint32_t obj = 0x53100000u + 28;
    PlantPage(ar[0], obj, 14, 1, 0);
    g_drawn.clear();
    g_drawn[68] = mr::Box{0, 300, 20, 340, true}, g_drawn[69] = mr::Box{600, 300, 620, 340, true};
    ArrowEnv e;
    Env plain;
    mr::State s;
    s.table = ar, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    const bool took = g_plant == "arrows_ignored" ? mr::Click(s, plain, 5, 310) : mr::Click(s, e, 5, 310);
    CHECK(took, "(arrows) the left arrow click not taken");
    const Walk l = RunFills(s, e, obj, 5);
    CHECK(l.lefts == 1 && l.rights == 0 && l.bits[0] == mr::kLeft && l.done, "(arrows) left: %d lefts", l.lefts);
    mr::Click(s, e, 5, 310), mr::Click(s, e, 605, 310);
    const Walk b = RunFills(s, e, obj, 6);
    CHECK(b.lefts == 1 && b.rights == 1 && b.fills == 2, "(arrows) both: %d lefts %d rights in %d fills", b.lefts, b.rights, b.fills);
    mr::Rule ah[1] = {ar[0]};
    ah[0].held_walk = true;
    mr::State s2;
    s2.table = ah, s2.table_count = 1;
    mr::NoteFill(s2, e, obj);
    mr::Click(s2, e, 605, 310);
    const Walk h = RunFills(s2, e, obj, 5);
    CHECK(h.held[0] == mr::kRight && h.bits[0] == 0, "(arrows) a held page's arrow: held %x bits %x", h.held[0], h.bits[0]);
  }

  // ---- (5) the wheel turns pages (Rule::wheel_pages: the finisher EDIT list, whose page column is no pointer axis): one RIGHT per
  // notch down, LEFT per notch up, though every row is on screen (no Shown answer).
  {
    mr::Rule wp[1] = {MS};
    wp[0].wheel_pages = g_plant != "wheel_pages_off";
    const uint32_t obj = 0x54000000u + 28;
    PlantPage(wp[0], obj, 10, 0, 0);
    Env e;
    mr::State s;
    s.table = wp, s.table_count = 1;
    mr::NoteFill(s, e, obj);
    CHECK(mr::Wheel(s, e, 2), "(wheel pages) two notches not taken");
    const Walk w = RunFills(s, e, obj, 6);
    CHECK(w.rights == 2 && w.lefts == 0 && w.bits[0] == mr::kRight && w.done, "(wheel pages) %d rights", w.rights);
    CHECK(mr::Wheel(s, e, -1), "(wheel pages) a notch up not taken");
    const Walk u = RunFills(s, e, obj, 6);
    CHECK(u.lefts == 1 && u.bits[0] == mr::kLeft, "(wheel pages) %d lefts", u.lefts);
    // The wheel word carries its source: OS notches armed before a script started are dropped while it runs; a script's walk.
    CHECK(mr::Wheel(s, e, 3), "(wheel src) OS notches");
    e.busy = true;
    const Walk d = RunFills(s, e, obj, 4);
    CHECK(d.rights == 0 && s.wheel.Load().n == 0, "(wheel src) an OS leftover turned %d pages during a script", d.rights);
    e.scripted = true;
    CHECK(mr::Wheel(s, e, 1), "(wheel src) the script's notch");
    const Walk k = RunFills(s, e, obj, 4);
    CHECK(k.rights == 1, "(wheel src) the script's notch: %d rights", k.rights);
  }

  if (g_fail) {
    std::printf("mouse_mixin_core2_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_mixin_core2_unit: all passed\n");
  return 0;
}
