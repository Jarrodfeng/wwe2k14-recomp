// wwe2k14 - S111 MOUSEMIXIN: the GENERIC mouse core for menu pages driven by the shared front-end input mixin (vtable family
// 0x8200F5E8: tick sub_823BD358, per-pad fill sub_823BD788, dispatch sub_823BC8C0, generic move sub_823BC968), pure (an Env
// supplies guest reads, the rects and the frame clock) so a host unit can drive it (tools\input_scripts\mouse_mixin_page_unit.cpp).
// src\mouse_mixin_page.h is the thin SDK layer (the real Env, the hook entry points). Design: docs\research\s111\CREATEIN_MOVES.md.
//
// One struct, `Rule`, describes a page; one set of functions serves every rule; a new screen family is a new row in kRules, not new
// logic:
//   - how to FIND the page (the mixin the fill sees, minus page_off; the page's own vtable must equal page_vt),
//   - the selection fields of the mixin: `row` (+20 / count +24 / wrap +28) and `col` (+36 / +40 / +44), or fixed counts / wrap
//     where a page has no such word (an axis with cur = 0 is unused),
//   - where a pointer cell's rect comes from (`Cells`: layout elements first + col x col_step + row x row_step of the layout held
//     at page + layout_off, or at [page + layout_via] + layout_off; `settled` = the element rule is [C], so the Env's box is the
//     game's own draw of that element (src\ui_box_recorder_core.h Find); false = the Env returns no rect, never a guess); a row
//     takes the mouse across the whole row it takes up: its band element (`band_first`, the layout's row box), DrawnCellBox,
//   - a state gate (gate_off / gate_states) for a page whose ONE mixin serves several lists by a state word (S111 FIXMIXIN),
//   - the item a cell stands for (item_stride: item = col x stride + row), the accept / back bits, and LB / RB indicator elements.
// A hover does not write the cursor: it presses the mixin's OWN direction bits (the masks of the pad table 0x8200F510, row [m + 12],
// 16 bytes: up, right, down, left), one per fill, so the game's move (sub_823BC968: sound, moved flags, the page's reaction and its
// highlight) runs by itself. Wrap: the short way. An axis whose on word is 0 (row +32, column +48) is never moved by the game: a
// target off the cursor on it is not reachable and nothing is pressed. A hover fixes its target once (the cursor moving on does not
// re-target it; only a new pointer move does). A click is the same walk, then the accept bit once; a target that is gone when the
// fill comes (the count shrank) is dropped, never accepted on the row the cursor happens to be on. An LB / RB indicator click is one
// press of that button (one per tick). The player's own press in the same tick (the press word after the game's fill) wins: the
// mouse's asks are dropped and the pad continues from the cursor. While a script runs, what the OS mouse armed before it is dropped
// (src\mouse_script_core.h StepHolds); the script's own mouse events walk.
// THE ADAPTER SEAM (S111 SEAM): the stepper (Step / Next / NoteFill / Hover / Click) ASKS its Env five optional questions; the `Rule`
// fields are the DEFAULT answers, so a plain page stays a data row with no code (an Env that has none of the methods = the old
// behaviour, bit for bit). Each is an Env method of this exact shape (a method of another shape is NOT seen: the default answers);
// see the Ask* functions below:
//   int Cursor(const Rule&, uint32_t obj, bool col)            the cursor now on that axis (default the axis's cursor word)
//   int Count(const Rule&, uint32_t obj, bool col)             the cursor axis's count = the modulus the game's move wraps at
//                                                              (default the count word / fixed)
//   int Shown(const Rule&, uint32_t obj, bool col)             how many cells that axis has on screen (default Count)
//   int Target(const Rule&, uint32_t obj, int col, int row, bool col_axis)   the cursor value a pointed cell means (default col / row);
//                                                              read ONCE, on the UI thread when the pointer aims (Aim): the walk's
//                                                              own presses may scroll the window, the aim stays the item pointed at
//   int Element(const Rule&, int col, int row)                 the layout element of cell (col, row) (default first + col x col_step
//                                                              + row x row_step; the SDK Env's CellBox asks it through AskElement)
// What the seam does NOT ask (S111 SEAM review): the pressed object. mouse_press presses into the FILLED object's own word (its
// OnFill ORs the bits into the fill's r3 + 56, at that object's fill only), so the player's same-tick press, the pad slot of the
// direction masks and the axis's wrap / on words (Wraps / Moves: the Rule's offsets) are all read from the filled object. A cursor
// the game moves by other bits or other gates than that object's d-pad move is no adapter here.
// Kinds the seam admits as adapters (a few Env lines, no stepping code): a scroll / window offset where one d-pad press moves the
// cursor one item (Target = scroll + row, Shown = the window); a run-time element base (Element reads it: the story widgets'
// [O+312] - [O+48]).
// NOT admitted: the CAS tab bar (its cursor T+940 is stepped by LB / RB pressed into the host mixin H+28, not by the d-pad masks
// Next presses); a child mixin behind a pointer (the colour page's [page+1536]: it is pressed at its OWN fill, so the rule must find
// the child as the filled object, which Find's fixed page_off cannot); the arena part list (its own step sub_8337DBC8 skips the
// rows it cannot land on, so a press is not one item); paging at an edge (the arena picker: a target on another page needs a re-aim
// after the page turns, which Next does not do); value setters (sliders, the 2-D field: one setter call, not stepping). The in-match
// widget (press word +76, a fill of its own) needs its own press path and the second fill hook (Hook::InMatchFill).
#pragma once

#include <atomic>
#include <concepts>
#include <cstdint>

namespace wwe2k14::mouse_mixin_page_rules {

// The press word's bits (sub_823BD788 / sub_823BDDB8; the d-pad row of the pad table for slot 0) and the buttons.
constexpr uint32_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kAccept = 0x10, kBack = 0x20, kLb = 0x100, kRb = 0x200;
// The mixin's words (sub_823BC968).
constexpr uint32_t kMPadSlot = 12, kMRow = 20, kMRows = 24, kMRowWrap = 28, kMRowOn = 32, kMCol = 36, kMCols = 40, kMColWrap = 44,
                   kMColOn = 48, kMPressWord = 56;
constexpr uint32_t kPadTable = 0x8200F510, kPadRowBytes = 16, kPadSlots = 16;  // up, right, down, left masks per pad slot
constexpr int kMaxAxis = 256;                // cells scanned per axis (the entrance list has 70 rows)
constexpr uint64_t kSeenFrames = 10;         // the page's mixin filled within this many guest frames: it has the input
constexpr int kPressSlack = 4;               // presses allowed beyond the walk's own length (a count read wrong)
constexpr uint64_t kClickLive = 90;          // a click not stepped for this many frames is dropped (= mouse_press::kExpireFrames)
constexpr uint32_t kTabsScripted = 0x80000000u;  // State::tabs: the pending LB / RB presses were armed by a script's event

enum class Hook : uint8_t {
  MixinFill,     // the shared mixin's per-pad fill sub_823BD788 (src\mouse_press.h)
  InMatchFill,   // the in-match widget's fill sub_824097A0 (src\mouse_pause.h): a later lane wires it
};

// One selection axis: the cursor word, and the count / wrap, each a word of the object (offset) or fixed.
struct Axis {
  uint32_t cur = 0;        // offset of the cursor word, 0 = the page has no such axis
  uint32_t count_off = 0;  // offset of the count word, 0 = `fixed`
  int fixed = 0;
  uint32_t wrap_off = 0;   // offset of the wrap word, 0 = `wrap_fixed`
  bool wrap_fixed = false; // [U] where unread: clamp (a direct walk is right for either)
  uint32_t on_off = 0;     // offset of the axis's on word (the game moves the axis only while it is nonzero), 0 = always on
};

// Where a cell's rect comes from: elements of the YXMLBIN layout X (sub_823BF6B8 numbering) held at page + layout_off, or, when
// layout_via is set, at [page + layout_via] + layout_off (a list drawn by a child object of the page that holds the layout).
struct Cells {
  uint32_t layout_off = 0;
  int32_t first = -1, row_step = 1, col_step = 0;  // element of cell (col, row) = first + col x col_step + row x row_step
  int32_t lb_element = -1, rb_element = -1;        // the LB / RB indicators (tabbed pages), -1 = none
  bool settled = false;                            // the element rule is [C] (the boxes are the game's draws); false = no rect
  uint32_t layout_via = 0;                         // 0 = X at page + layout_off; else X at [page + layout_via] + layout_off
  int32_t band_first = -1;                         // the row band of cell (0, 0): the layout's row box drawn behind the label
                                                   // (same steps as the labels); -1 = the label's own box (DrawnCellBox)
};

struct Rule {
  const char* name;
  Hook hook;
  uint32_t page_vt;      // the page's own vtable ([page])
  uint32_t page_off;     // the filled object's distance from the page (the mixin sits at page + page_off); 0 = the object is the page
  Axis row, col;
  uint32_t item_stride;  // item = col x item_stride + row (0 = the item is the row)
  bool pad_table;        // direction bits from the pad table row [obj + 12] (the mixin); false = the fixed d-pad bits
  Cells cells;
  const char* note;
  // A page whose ONE mixin serves several lists by a state word (its post-move dispatches on it): the rule holds only while the
  // page's word at gate_off is a state whose bit is set in gate_states (states 0..63); gate_states 0 = no gate.
  uint32_t gate_off = 0;
  uint64_t gate_states = 0;
};

// ---- The rule tables. Offsets are from the filled object (the mixin: page + 28 / 44). Cursor words are the mixin's (+20 / +36);
// the counts are read from it (+24 / +40) except where the page has none.
constexpr Axis kMixinRow{kMRow, kMRows, 0, kMRowWrap, false, kMRowOn};
constexpr Axis kMixinCol{kMCol, kMCols, 0, kMColWrap, false, kMColOn};
constexpr Axis kNoAxis{};
// The arena editor host's list states (sub_83375888's table 0x833758D4: the states whose post-move hands the row to the list object).
constexpr uint64_t kArenaListStates =
    (1ull << 12) | (1ull << 13) | (1ull << 14) | (1ull << 15) | (1ull << 18) | (1ull << 22) | (1ull << 25) | (1ull << 30);

constexpr Rule kRules[] = {
    // Finisher EDIT list (seq 26 state 6): row page+48 (0..9), column page+64 = the page of ten; item = column x 10 + row
    // (sub_82276930). Only the current page's ten rows are on screen, so the column is not a pointer axis (a hover on row r keeps
    // the page; LEFT / RIGHT page it). Rects [U]: the ten rows are a list widget built by sub_82276F30 (464 bytes), no layout element
    // of its own found.
    {"finisher_edit", Hook::MixinFill, 0x82003A68, 28, kMixinRow, kNoAxis, 10, true, Cells{}, "rects unsettled: list widget, no layout rows"},
    // Finisher editor (state 10): the column is the step cursor (page+64), count = steps + 1 (page+68). Rects [U]: the step cells
    // are drawn by the timeline object [0x836F2B78] (sub_822835A0 / sub_822839A0), not by fixed layout elements.
    {"finisher_editor", Hook::MixinFill, 0x82003D70, 28, kNoAxis, kMixinCol, 0, true, Cells{}, "rects unsettled: timeline object cells"},
    // Moveset CATEGORIES (sub_829D6200): row page+48, 14 rows, wrap on. Row k is element 776 + k of the layout at page+636 [C, ROWRULE:
    // sub_829D6200 shows 776 + k for k < 14 through the getter wrapper sub_829D7BB8 (r3 = [page+636]) and stores 14 as the row count;
    // sub_829D4D38 colours [page+48] + 776]. All 14 rows are on screen (no scroll): each row's box is the game's own draw of it.
    // The row's band is element 759 + k (MnLayHD p23/7000 record 80 `beta|_01..14`: a 512 x 24 sprite at the label's own y, the
    // panel's full width, alpha 0.137, drawn behind the label; rows 10 / 11 are 4 px apart: `beta|_red`).
    {"moveset_categories", Hook::MixinFill, 0x820556A0, 28, kMixinRow, kNoAxis, 0, true, Cells{636, 776, 1, 0, -1, -1, true, 0, 759},
     "rects: bands 759..772 (labels 776..789), drawn boxes"},
    // Create-an-Arena category list (a tab's rows: STAGE DISPLAY / MINI-TRON / ... / EDIT LAYERS). Not a page of its own: the editor
    // host H (vt 0x821B7CF8, ctor sub_83374400) takes UP / DOWN through its OWN mixin at H+28 (vt 0x821B7C20: the shared tick /
    // dispatch / move / fill), row H+48. Its post-move sub_83375888 dispatches on the state H+264: in kArenaListStates it copies the row
    // to the list object L = [H+884] (L+156; vt 0x821B8870, sub_83389F70) and redraws it (sub_8338A308: rows k < 10 are elements
    // 333 + k of L's layout [L+32]). At most ten fixed rows, no scroll. In the other states the row is another list's. The row's
    // band is element 323 + k (MnLayHD p24/7000 record 124 `beta|_01..10`: a 380 x 24 sprite at the label's own y).
    {"arena_categories", Hook::MixinFill, 0x821B7CF8, 28, kMixinRow, kNoAxis, 0, true, Cells{32, 333, 1, 0, -1, -1, true, 884, 323},
     "rects: bands 323..332 (labels 333..342) of [[H+884]+32], drawn boxes", 264, kArenaListStates},
    // Entrance first pages (sub_8226B048 / sub_8226A8C8): row page+64 (mixin page+44), 0x82003388 rows page+68 (70 or 2).
    // Rects [U] (sub_82269AD8 / sub_822696D0 not read for elements).
    {"entrance_first_a", Hook::MixinFill, 0x82003250, 44, kMixinRow, kNoAxis, 0, true, Cells{}, "rects unsettled"},
    {"entrance_first_b", Hook::MixinFill, 0x82003388, 44, kMixinRow, kNoAxis, 0, true, Cells{}, "rects unsettled"},
    // (The entrance PART page, class 0x821B5D30, is no row: its widget is the POINTER [menu+36] and its press word is at another
    // offset than the +56 mouse_press presses into, so a row could never match. It needs its own press path into that word and the
    // second fill hook Hook::InMatchFill; no seam answer gives either.)
    // S111 FIXSTORY: the game's message box [0x839294BC] (vtable 0x82047548, ctor sub_82920CF0) as a list, kinds 4 / 5: its mixin at
    // +28 (vtable 0x82047470, stored by the same ctor: dispatch sub_823BC8C0, move sub_823BC968, fill sub_823BD788, A = slot 22).
    // sub_8291FEF8 sets row +48 = 0, rows +52 = the row count +1804, wrap +56 = 1, rows on +60 = 1; every other kind (the YES / NO
    // kinds 2 / 3 included) leaves the rows 0, so it has no cell here. Row k's text is element 138 + k of the layout [box + 1960]
    // (sub_82920A40, kinds 4 / 5); its box is the game's draw of it (no band read: the label's own box). The Create-A-Story welcome
    // (SKIP TUTORIAL / TUTORIAL, sub_82A80B28 case 0) is one.
    {"message_box_list", Hook::MixinFill, 0x82047548, 28, kMixinRow, kNoAxis, 0, true, Cells{1960, 138, 1, 0, -1, -1, true, 0, -1},
     "rects: labels 138 + k of [box + 1960], drawn boxes"},
};
constexpr int kRuleCount = int(sizeof(kRules) / sizeof(kRules[0]));

struct Box {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
};
struct Cell {
  int col = -1, row = -1;
  bool ok = false;
};
// What a hover / click wants of the cursor (game thread reads it at the fill): col / row are CURSOR values (the seam's Target of the
// pointed cell, read when the pointer aimed; the pointed cell itself for a plain page), -1 = that axis is not walked.
struct Want {
  bool valid = false, click = false;
  int col = -1, row = -1;
  bool scripted = false;  // armed by a script's mouse event (src\mouse_script_core.h ArmedBy)
};
struct StepResult {
  uint32_t bits = 0;
  bool done = false;  // nothing left to press: the caller drops the armed action
};

inline int Signed(uint32_t w) { return int(int32_t(w)); }

// Env: uint32_t Rd(uint32_t a); Box CellBox(const Rule&, uint32_t page, uint32_t obj, int col, int row) (the SDK Env: DrawnCellBox
//      over its ElementBox(const Rule&, uint32_t page, int32_t element), the drawn box of one element of the rule's layout);
//      Box TabBox(const Rule&, uint32_t page, uint32_t obj, bool rb); uint64_t Frame();
//      bool Scripted() (UI thread: the event being delivered is a script's); bool ScriptBusy() (game thread: a script runs).
//      Optional (the seam, header comment): Cursor, Count, Shown, Target, Element.

// The page object of a filled object `obj` under rule r.
inline uint32_t PageOf(const Rule& r, uint32_t obj) { return obj >= r.page_off ? obj - r.page_off : 0; }

// The layout X the rule's cells are elements of (0 = none): [page + layout_off], or [[page + layout_via] + layout_off].
template <class Env>
inline uint32_t LayoutOf(Env& e, const Rule& r, uint32_t page) {
  if (!page || !r.cells.layout_off) return 0;
  const uint32_t holder = r.cells.layout_via ? e.Rd(page + r.cells.layout_via) : page;
  return holder ? e.Rd(holder + r.cells.layout_off) : 0;
}
// The rule's state gate: open when it has none, or when the page's state word is one of its states.
template <class Env>
inline bool GateOpen(Env& e, const Rule& r, uint32_t page) {
  if (!r.gate_states) return true;
  const uint32_t st = e.Rd(page + r.gate_off);
  return st < 64 && ((r.gate_states >> st) & 1);
}

// The rule of a filled mixin, -1 when none (only rules of `hook`).
template <class Env>
inline int Find(Env& e, uint32_t obj, Hook hook = Hook::MixinFill, const Rule* table = kRules, int count = kRuleCount) {
  if (!obj) return -1;
  for (int i = 0; i < count; ++i) {
    const Rule& r = table[i];
    if (r.hook != hook) continue;
    const uint32_t page = PageOf(r, obj);
    if (page && e.Rd(page) == r.page_vt && GateOpen(e, r, page)) return i;
  }
  return -1;
}

template <class Env>
inline int Cur(Env& e, uint32_t obj, const Axis& a) { return a.cur ? Signed(e.Rd(obj + a.cur)) : 0; }
template <class Env>
inline int Count(Env& e, uint32_t obj, const Axis& a) {
  const int n = !a.cur ? 0 : a.count_off ? Signed(e.Rd(obj + a.count_off)) : a.fixed;
  return n < 0 ? 0 : n > kMaxAxis ? kMaxAxis : n;
}
template <class Env>
inline bool Wraps(Env& e, uint32_t obj, const Axis& a) { return a.wrap_off ? e.Rd(obj + a.wrap_off) != 0 : a.wrap_fixed; }
// The game moves the axis (sub_823BC968 +C..+30: row only while +32 and +24 are nonzero; +120..+134: column while +48 and +40).
template <class Env>
inline bool Moves(Env& e, uint32_t obj, const Axis& a) { return !a.on_off || e.Rd(obj + a.on_off) != 0; }

// ---- The seam: each Ask* uses the Env's own answer when it has the method, else the Rule's default.
inline int ElementDefault(const Rule& r, int col, int row) { return r.cells.first + col * r.cells.col_step + row * r.cells.row_step; }
template <class Env>
inline int AskCursor(Env& e, const Rule& r, uint32_t obj, bool col) {
  if constexpr (requires { { e.Cursor(r, obj, col) } -> std::convertible_to<int>; }) return e.Cursor(r, obj, col);
  else return Cur(e, obj, col ? r.col : r.row);
}
template <class Env>
inline int AskCount(Env& e, const Rule& r, uint32_t obj, bool col) {
  if constexpr (requires { { e.Count(r, obj, col) } -> std::convertible_to<int>; }) {
    const int n = e.Count(r, obj, col);
    return n < 0 ? 0 : n > kMaxAxis ? kMaxAxis : n;
  } else return Count(e, obj, col ? r.col : r.row);
}
template <class Env>
inline int AskShown(Env& e, const Rule& r, uint32_t obj, bool col) {
  if constexpr (requires { { e.Shown(r, obj, col) } -> std::convertible_to<int>; }) {
    const int n = e.Shown(r, obj, col);
    return n < 0 ? 0 : n > kMaxAxis ? kMaxAxis : n;
  } else return AskCount(e, r, obj, col);
}
template <class Env>
inline int AskTarget(Env& e, const Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if constexpr (requires { { e.Target(r, obj, col, row, col_axis) } -> std::convertible_to<int>; }) return e.Target(r, obj, col, row, col_axis);
  else return col_axis ? col : row;
}
template <class Env>
inline int AskElement(Env& e, const Rule& r, int col, int row) {
  if constexpr (requires { { e.Element(r, col, row) } -> std::convertible_to<int>; }) return e.Element(r, col, row);
  else return ElementDefault(r, col, row);
}

// Signed presses from cur to target (> 0 forward: down / right): wrap = the short way, ties forward.
inline int Delta(int cur, int target, int count, bool wrap) {
  if (!wrap || count <= 0) return target - cur;
  const int fwd = ((target - cur) % count + count) % count;
  if (fwd == 0) return 0;
  return fwd <= count - fwd ? fwd : -(count - fwd);
}

// The item a cell stands for.
inline int Item(const Rule& r, int col, int row) { return r.item_stride ? col * int(r.item_stride) + row : row; }

// The pointer box of cell (col, row) from what the game drew: e.ElementBox(r, page, element) = the drawn box of one element of the
// rule's layout (not set when it was not drawn lately). A row takes the mouse across the WHOLE row it takes up (Jarrod, S111
// FIXMIXIN review): the box is the row's band (cells.band_first: the layout's own row box, drawn behind the label), reaching down
// to the next row's band top when a gap lies between them (a point between two rows is the upper row's: the row step). A row whose
// label the game did not draw is no target (a hidden or empty row), whatever its band; a band not drawn, or one that does not hold
// the label's middle (not that row's), leaves the label's own box.
template <class Env>
inline Box DrawnCellBox(Env& e, const Rule& r, uint32_t page, int col, int row) {
  if (r.cells.first < 0) return {};
  const int label = AskElement(e, r, col, row);
  const Box l = e.ElementBox(r, page, label);
  if (!l.set || r.cells.band_first < 0) return l;
  const int band = label - r.cells.first + r.cells.band_first;
  Box b = e.ElementBox(r, page, band);
  const float mid = (l.y0 + l.y1) * 0.5f;
  if (!b.set || mid < b.y0 || mid >= b.y1) return l;
  const Box next = e.ElementBox(r, page, band + r.cells.row_step);
  if (next.set && next.y0 > b.y1 && next.y0 - b.y1 < b.y1 - b.y0) b.y1 = next.y0;
  return b;
}

// The cell under the point (units of the Env's boxes), not ok when none.
template <class Env>
inline Cell CellAt(Env& e, const Rule& r, uint32_t obj, float ux, float uy) {
  const uint32_t page = PageOf(r, obj);
  const int rows = r.row.cur ? AskShown(e, r, obj, false) : 1, cols = r.col.cur ? AskShown(e, r, obj, true) : 1;
  for (int c = 0; c < cols; ++c)
    for (int w = 0; w < rows; ++w)
      if (e.CellBox(r, page, obj, c, w).Contains(ux, uy)) return Cell{c, w, true};
  return Cell{};
}

// UI thread: the cursor values a pointed cell means NOW (the seam's Target, read once here, so the walk's own scrolling never moves
// the aim); not ok when a walked axis's value is negative. A value past the count is kept (clamped to kMaxAxis, past every count):
// Next finds it unreachable at the fill, as it does a cell whose row is gone.
template <class Env>
inline Cell Aim(Env& e, const Rule& r, uint32_t obj, Cell c) {
  if (!c.ok) return c;
  const auto value = [&](bool col_axis) {
    const int t = AskTarget(e, r, obj, c.col, c.row, col_axis);
    return t > kMaxAxis ? kMaxAxis : t;
  };
  if (r.col.cur) c.col = value(true);
  if (r.row.cur) c.row = value(false);
  if ((r.col.cur && c.col < 0) || (r.row.cur && c.row < 0)) return Cell{};
  return c;
}

// The press mask of direction d (0 up, 1 right, 2 down, 3 left) of the object: the pad table's row of its slot, or the fixed bits.
template <class Env>
inline uint32_t DirMask(Env& e, const Rule& r, uint32_t obj, int d) {
  if (!r.pad_table) {
    constexpr uint32_t fixed[4] = {kUp, kRight, kDown, kLeft};
    return fixed[d & 3];
  }
  const uint32_t slot = e.Rd(obj + kMPadSlot);
  return slot < kPadSlots ? e.Rd(kPadTable + kPadRowBytes * slot + 4 * uint32_t(d & 3)) : 0;
}

// The next press toward the wanted cursor values (Want: already the seam's Target), one direction per fill; `arrived` when the
// cursor is on them; `unreachable` when a value is out of the axis's count now, or off the cursor on an axis the game does not move
// (nothing to press, never an accept). The column axis goes first (a page flip may reset the row), then the row.
template <class Env>
inline uint32_t Next(Env& e, const Rule& r, uint32_t obj, const Want& w, bool& arrived, bool& unreachable) {
  arrived = false, unreachable = false;
  if (r.col.cur && w.col >= 0) {
    const int n = AskCount(e, r, obj, true), d = Delta(AskCursor(e, r, obj, true), w.col, n, Wraps(e, obj, r.col));
    if (w.col >= n || (d && !Moves(e, obj, r.col))) { unreachable = true; return 0; }
    if (d) return DirMask(e, r, obj, d > 0 ? 1 : 3);
  }
  if (r.row.cur && w.row >= 0) {
    const int n = AskCount(e, r, obj, false), d = Delta(AskCursor(e, r, obj, false), w.row, n, Wraps(e, obj, r.row));
    if (w.row >= n || (d && !Moves(e, obj, r.row))) { unreachable = true; return 0; }
    if (d) return DirMask(e, r, obj, d > 0 ? 2 : 0);
  }
  arrived = true;
  return 0;
}
template <class Env>
inline uint32_t Next(Env& e, const Rule& r, uint32_t obj, const Want& w, bool& arrived) {
  bool unreachable = false;
  const uint32_t bits = Next(e, r, obj, w, arrived, unreachable);
  if (unreachable) arrived = true;  // (the walk's end either way; Step tells the two apart)
  return bits;
}

// ---- The state shared by the UI thread (hover / click) and the game thread (the fill's step).
struct State {
  std::atomic<uint32_t> obj{0};       // the filled object that matched a rule last (game thread)
  std::atomic<int> rule{-1};
  std::atomic<uint64_t> seen{0};      // the frame it filled
  std::atomic<uint64_t> want{0};      // packed Want (Pack / Unpack), UI thread -> game thread
  std::atomic<uint32_t> tabs{0};      // pending LB / RB presses (+ kTabsScripted: armed by a script's event)
  std::atomic<uint64_t> click_frame{0};  // the frame a click was armed / last stepped (a click older than kClickLive is stale)
  int presses = 0;                    // game thread: presses spent on the current want
  uint64_t last_want = 0;             // game thread: the packed want `presses` counts for (a new aim gets its own budget)
  uint64_t serial = 0;                // UI thread
  const Rule* table = kRules;         // the rule table (a unit plants another)
  int table_count = kRuleCount;
};

inline uint64_t Pack(const Want& w, uint64_t serial) {
  return (w.valid ? 1ull << 63 : 0) | (w.click ? 1ull << 62 : 0) | (w.scripted ? 1ull << 61 : 0) | ((serial & 0xFFFF) << 32) |
         (uint64_t(uint32_t(w.col + 1) & 0xFFFF) << 16) | uint64_t(uint32_t(w.row + 1) & 0xFFFF);
}
inline Want Unpack(uint64_t v) {
  Want w;
  w.valid = (v >> 63) & 1, w.click = (v >> 62) & 1, w.scripted = (v >> 61) & 1;
  w.col = int((v >> 16) & 0xFFFF) - 1, w.row = int(v & 0xFFFF) - 1;
  return w;
}

// Game thread, at the page's fill (r3 = obj): note which page has the input.
template <class Env>
inline int NoteFill(State& s, Env& e, uint32_t obj, Hook hook = Hook::MixinFill) {
  const int i = Find(e, obj, hook, s.table, s.table_count);
  if (i >= 0) {
    if (s.obj.load() != obj || s.rule.load() != i) {  // another page has the input: what was armed for the old one is dropped
      s.presses = 0;
      s.want = 0, s.tabs = 0;
    }
    s.obj = obj, s.rule = i, s.seen = e.Frame();
  } else if (s.obj.load() == obj) {
    s.obj = 0, s.rule = -1;
    s.want = 0, s.tabs = 0;
  }
  return i;
}

// UI thread: a mixin page has the input now.
template <class Env>
inline bool Up(State& s, Env& e) {
  const uint32_t obj = s.obj.load();
  const uint64_t seen = s.seen.load(), now = e.Frame();
  return obj && s.rule.load() >= 0 && seen && now <= seen + kSeenFrames;
}

// UI thread: the pointer moved to (ux, uy). The cell under it becomes the target (fixed once: the cursor moving on does not
// re-target it); outside every cell the target is dropped. A pending click wins (false: refused, the next move aims it) while it is
// live: one not stepped for kClickLive frames (its page stopped filling, its press expired) is dropped by the next move.
template <class Env>
inline bool Hover(State& s, Env& e, float ux, float uy) {
  if (!Up(s, e)) return false;
  if (Unpack(s.want.load()).click && e.Frame() <= s.click_frame.load() + kClickLive) return false;
  const Rule& r = s.table[s.rule.load()];
  const uint32_t obj = s.obj.load();
  const Cell c = Aim(e, r, obj, CellAt(e, r, obj, ux, uy));
  if (!c.ok) {
    s.want = 0;
    return true;
  }
  s.want = Pack(Want{true, false, c.col, c.row, e.Scripted()}, ++s.serial);
  return true;
}

// UI thread: a left click at (ux, uy): an LB / RB indicator = one press of that button; a cell = the walk, then the accept bit once.
// Returns true when the click was on something of the page (the caller then spends it).
template <class Env>
inline bool Click(State& s, Env& e, float ux, float uy) {
  if (!Up(s, e)) return false;
  const Rule& r = s.table[s.rule.load()];
  const uint32_t obj = s.obj.load(), page = PageOf(r, obj);
  const bool lb = e.TabBox(r, page, obj, false).Contains(ux, uy), rb = !lb && e.TabBox(r, page, obj, true).Contains(ux, uy);
  if (lb || rb) {  // the press and its source in one word; a pending press of the other source is replaced, not joined
    const uint32_t src = e.Scripted() ? kTabsScripted : 0, bit = lb ? kLb : kRb;
    uint32_t t = s.tabs.load();
    while (!s.tabs.compare_exchange_weak(t, ((t & kTabsScripted) == src ? t : 0) | bit | src)) {
    }
    return true;
  }
  const Cell c = Aim(e, r, obj, CellAt(e, r, obj, ux, uy));
  if (!c.ok) return false;
  s.click_frame = e.Frame();
  s.want = Pack(Want{true, true, c.col, c.row, e.Scripted()}, ++s.serial);
  return true;
}

// Game thread, at the fill of `obj` (after the game's own): the bits to press (0 = not this tick).
template <class Env>
inline StepResult Step(State& s, Env& e, uint32_t obj) {
  StepResult out;
  if (s.obj.load() != obj || s.rule.load() < 0) { out.done = true; return out; }
  const bool busy = e.ScriptBusy();
  const uint64_t packed = s.want.load();
  const Want w = Unpack(packed);
  uint32_t t = s.tabs.load();
  const Rule& r = s.table[s.rule.load()];
  // The bits go into obj's own press word (mouse_press::OnFill, at obj's fill): an Env naming another pressed object would split the
  // press from every read below (the player's press, the pad slot, the axis words), so it is refused at compile time.
  static_assert(!requires { e.PressObj(r, obj); }, "the pressed object is always the filled one (S111 SEAM review)");
  if (!GateOpen(e, r, PageOf(r, obj))) {  // the page's state moved to another list since the aim: nothing of this rule is pressed
    s.presses = 0;
    out.done = true;
    return out;
  }
  // The player pressed something this tick (the press word after the game's own fill; the tick cleared it before the fills,
  // sub_823BD358 +24): the controller wins and continues from the cursor, the mouse's asks are dropped (only the words read).
  if (e.Rd(obj + kMPressWord) != 0) {
    uint64_t exp = packed;
    s.want.compare_exchange_strong(exp, 0);
    s.tabs.compare_exchange_strong(t, 0);
    s.presses = 0;
    out.done = true;
    return out;
  }
  if (t && (!(t & (kLb | kRb)) || (busy && !(t & kTabsScripted)))) {  // only the source bit left, or an OS leftover in a script
    s.tabs.compare_exchange_strong(t, 0);
    t = 0;
  }
  if (t) {  // one press each, one per tick
    const uint32_t b = (t & kLb) ? kLb : kRb;
    const uint32_t left = s.tabs.fetch_and(~b) & ~b;
    out.bits = b;
    out.done = !(left & (kLb | kRb)) && !w.valid;
    return out;
  }
  if (!w.valid) { s.presses = 0; out.done = true; return out; }
  if (busy && !w.scripted) {  // what the OS mouse armed before the script started (src\mouse_script_core.h StepHolds)
    uint64_t exp = packed;
    s.want.compare_exchange_strong(exp, 0);
    s.presses = 0;
    out.done = true;
    return out;
  }
  if (packed != s.last_want) s.presses = 0, s.last_want = packed;  // a new aim gets its own budget
  if (w.click) s.click_frame = e.Frame();                          // a click being walked stays live
  bool arrived = false, unreachable = false;
  const uint32_t bits = Next(e, r, obj, w, arrived, unreachable);
  const int budget = (r.row.cur ? AskCount(e, r, obj, false) : 0) + (r.col.cur ? AskCount(e, r, obj, true) : 0) + kPressSlack;
  if (arrived || unreachable || s.presses >= budget) {
    uint64_t exp = packed;
    if (!s.want.compare_exchange_strong(exp, 0)) return out;  // the UI thread aimed again since the load: the next fill walks that
    out.bits = arrived && w.click ? kAccept : 0;
    s.presses = 0;
    out.done = true;
    return out;
  }
  ++s.presses;
  out.bits = bits;
  return out;
}

}  // namespace wwe2k14::mouse_mixin_page_rules
