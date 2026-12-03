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
// THE ADAPTER SEAM (S111 SEAM): the stepper (Step / Next / NoteFill / Hover / Click) ASKS five optional questions; the `Rule`
// fields are the DEFAULT answers, so a plain page stays a data row with no code. S114 MOUSECORE: each question is asked, in this
// order, of the rule's own `adapter` (a function pointer of `Adapter`, nullptr = not answered), then of the Env (a method of this
// exact shape; a method of another shape is NOT seen), then the Rule default (an Env with none of the methods and a rule with no
// adapter = the old behaviour, bit for bit); see the Ask* functions below. The Env methods:
//   int Cursor(const Rule&, uint32_t obj, bool col)            the cursor now on that axis (default the axis's cursor word)
//   int Count(const Rule&, uint32_t obj, bool col)             the cursor axis's count = the modulus the game's move wraps at
//                                                              (default the count word / fixed)
//   int Shown(const Rule&, uint32_t obj, bool col)             how many cells that axis has on screen (default Count)
//   int Target(const Rule&, uint32_t obj, int col, int row, bool col_axis)   the cursor value a pointed cell means (default col / row);
//                                                              read ONCE, on the UI thread when the pointer aims (Aim): the walk's
//                                                              own presses may scroll the window, the aim stays the item pointed at
//   int Element(const Rule&, int col, int row)                 the layout element of cell (col, row) (default first + col x col_step
//                                                              + row x row_step; the SDK Env's CellBox asks it through AskElement)
// The Adapter's are the same questions with a guest reader first: `(Reader rd, const Rule&, uint32_t obj, ...)`, element's with the
// PAGE (`(Reader, const Rule&, uint32_t page, int col, int row)`: a run-time element base is read from the page).
// What the seam does NOT ask (S111 SEAM review): the pressed object. mouse_press presses into the FILLED object's own word (its
// OnFill ORs the bits into the fill's r3 + 56, at that object's fill only), so the player's same-tick press, the pad slot of the
// direction masks and the axis's wrap / on words (Wraps / Moves: the Rule's offsets) are all read from the filled object. A cursor
// the game moves by other bits or other gates than that object's d-pad move is no adapter here.
// Kinds the seam admits as adapters (a few lines, no stepping code): a scroll / window offset where one d-pad press moves the
// cursor one item (Target = scroll + row, Shown = the window); a run-time element base (Element reads it: the story widgets'
// [O+312] - [O+48]).
// S114 MOUSECORE adds three row fields, a family hook table and the wheel (the API the family lanes write against:
// docs\research\s114\MOUSECORE.md):
//   - `Rule::value` (Value): a value cell on the value rows (a slider bar or arrows). A click on the bar walks to the row, then
//     presses the page's own LEFT / RIGHT (DirMask, as the walk does) one per fill until the value word equals the value under the
//     pointer (linear from min at the bar's drawn left edge to max at its right edge), or has passed it (stop); a drag (the left
//     button held, Drag) re-aims that target. S114 ARROWS (Jarrod, 2026-12-03: "tapping the text ... should simply select it, and
//     tapping the arrows is what changes things"): a click on a value row's left / right ARROW glyph (Value::left / right, the
//     sprites the game draws beside the value; ArrowAt) walks to that row, then presses ONE LEFT / RIGHT; a click anywhere else on a
//     value row (its text, its band) walks to it and presses nothing (kValSelect); a hover on a value row selects the row only.
//     A value row whose game draws neither arrows nor a bar (Value::rows alone: StepsWhenSelected) takes the touch rule's
//     select-then-act shape (S114 ARROWS review, the main session's decision): a click on the row the cursor is on steps it once
//     (RIGHT); a click on any other row selects it.
//   - `Rule::edge_paging`: the page turns at an edge (a wrap there is a page turn, not a wrap): the walk never takes the short way
//     over the wrap, reads the cursor at every fill (so after a turn it walks on from wherever the turn put the cursor: the re-aim)
//     and has twice the press budget. A target on ANOTHER page is walked when the adapter's Cursor / Target / Count answer in one
//     numbering across the pages (page x per_page + slot, the count of all pages); with page-local answers the target is the
//     pointed cell of the page on screen and the walk stays inside it.
//   - Families with pointer code of their own register a `FamilyHook` row (src\mouse_creation.h kFamilyHooks; RunHooks below).
//   - `Cells::layout_global`: the layout held by a global object (X = [[layout_global] + layout_off]); `Rule::whole_screen`: ONE
//     cell, the whole screen (a click anywhere = the accept once, no walk; a hover selects nothing).
//   - The wheel on a rule page whose row axis scrolls (Shown < Count: the stepper's own meaning, Shown defaults to Count = every row
//     on screen) is one UP / DOWN press per notch (Wheel); it replaces the pending hover target.
// S114 MOUSECORE2 adds (additive: a row that sets none of them steps bit for bit as before; docs\research\s114\MOUSECORE2.md):
//   - the HELD word: `Rule::held_walk` (the page moves its cursor from the mixin's held word +60, not the press word +56: the walk,
//     the wheel and the page arrows hold their direction there, one fill at a time, StepResult::held) and `Value::held` (a value row
//     stepped from the held word through the page's own repeat counter: the bar / arrows hold LEFT / RIGHT on consecutive fills
//     until the value word reaches the target, releasing one fill when the repeat's step would pass it). The tick clears +60 before
//     its fills (sub_823BD358 +40) and the fill ORs the pad's held bits in (sub_823BDDB8 +554..+5CC), so a held bit lasts one tick;
//     the SDK ORs StepResult::held into the filled mixin's +60 after the game's fill (src\mouse_mixin_page.h OnFill, TakeHeld).
//   - `Cells::remap`: a layout with the getter's id remap ([X+40] and [X+48] set: sub_823BF6B8 -> sub_82411690): the rule's element
//     numbers are KEYS resolved as the game does (kRemapKey), or indices already resolved (kRemapIndex); kRemapRefuse = no box.
//   - `Cells::group` (+ its steps, group_kind; Adapter::group): a cell's element is child k of a layout group (sub_823BE9A0) or of
//     a record node (sub_823BF640 + sub_82A1A2E8): the rule's element numbers are then CHILD numbers (PartBox; Env::IndexBox).
//   - `Cells::lb_off` / `rb_off` (the LB / RB indicator element read from a page word: TabElement) and `left_element` /
//     `right_element` (page arrows: one LEFT / RIGHT press per click; Env::ArrowBox).
//   - `Rule::wheel_pages`: the wheel turns the page: one RIGHT (down) / LEFT (up) per notch, whatever the row axis.
//   - `Rule::wheel_strip` (S114 TABS2): the wheel presses the rule's own tab presses, Strip::next per notch down, Strip::prev per
//     notch up (the IN-GAME MANUAL 9809 turns its page on LB / RB, sub_828955A0). A Strip press kTabLeft / kTabRight is the page's
//     own LEFT / RIGHT of its pad slot (StripBits: the manual 9813 turns on the pad table's directions, sub_82895E58).
//   - `Rule::held_press` (S114 CABHELD): the held bits are ALSO pressed into +56 on the same fill. For a page that reads its held
//     word in its mixin's post-move slot 24 (the CAB base picker, value page, word picker, MOVE LAYER): the shared move sub_823BC968
//     calls slot 24 only after a press direction moved an axis (its +80), so a hold alone never reaches it (the pad's d-pad puts one
//     press in both words: sub_823BDDB8).
//   - the wheel's pending notches are a mouse_ask::CountCell (the source in the word, drop-if-unchanged: S111 ARMATOMIC).
// S114 MOUSECORE3 adds (additive; docs\research\s114\MOUSECORE3.md):
//   - `Cells::layout_global` WITH `layout_via`: X = [[[layout_global] + layout_via] + layout_off] (a layout held by the object a
//     global points to: the Paint Tool's PTLI [[[0x839BFC8C] + 8] + 44]).
//   - `Cells::row_first`: the walk moves the row before the column (a page whose row holds the column: the Paint Tool's ACCEPT row).
//   - `Cells::arrows_to_edge`: on an edge_paging grid a page arrow walks the column to that edge, then presses once (the wrap is
//     the page turn: Create a Logo's grid, post-move sub_833D08A0).
// S114 NAVTABLE adds (additive; docs\research\s114\NAVTABLE.md):
//   - `Adapter::nav`: the row the page's OWN navigation table moves a row to on each direction (NavTable reads a 16-byte image
//     table): the row walk presses the first step of a shortest path through it (NavDir), not the index (the Universe SETTINGS
//     page, slot 37 sub_828F1DA8: rows 2 / 3 side by side, row 3 entered only by LEFT / RIGHT). A press that keeps the row where
//     it is is never a step (the game stores no such move; that page's row 5 toggles its flag on LEFT / RIGHT).
// S114 TABSTRIP adds (additive: a row whose `strip.next` is 0, every row before it, is untouched; docs\research\s114\TABSTRIP.md):
//   - `Rule::strip` (Strip): the page's own tab presses, ANY press bits (`next` / `prev`: LB / RB, or 0x80 for unit 10095's
//     SUPERSTARS / CUSTOM switch). Indicator elements `ind_first` .. + `ind_count` - 1: a click on any drawn one = one `next`
//     press (State::tabs bit kTabNext). A tab strip (`word` = the page's tab word, tab k = element `first` + k x `step`, or
//     Adapter::strip; `count` tabs): a click on tab k presses `prev` (k < the word, when set) or `next` once per turn of the word,
//     re-read each fill, until it is k (StepStrip); a click on the current tab is taken and presses nothing.
//   - `Rule::side` / `State::side`: a container whose own mixin fills in the same tick as its shown page's mixin (the Universe
//     container 10050) is noted in a SIDE State (Find's `side`), so neither page's fill resets the other's aims; the SDK keeps two.
// NOT admitted: the CAS tab bar (its cursor T+940 is stepped by LB / RB pressed into the host mixin H+28, not by the d-pad masks
// Next presses); a child mixin behind a pointer (the colour page's [page+1536]: it is pressed at its OWN fill, so the rule must find
// the child as the filled object, which Find's fixed page_off cannot); the arena part list (its own step sub_8337DBC8 skips the
// rows it cannot land on, so a press is not one item); one-call setters (the 2-D field: one setter call, not stepping; a family
// hook). The in-match widget (press word +76, a fill of its own) needs its own press path and the second fill hook (Hook::InMatchFill).
#pragma once

#include <atomic>
#include <concepts>
#include <cstdint>

#include "mouse_ask.h"  // S114 MOUSECORE2: the wheel's notches with their source in one word (CountCell)

namespace wwe2k14::mouse_mixin_page_rules {

// The press word's bits (sub_823BD788 / sub_823BDDB8; the d-pad row of the pad table for slot 0) and the buttons.
constexpr uint32_t kUp = 0x1, kDown = 0x2, kLeft = 0x4, kRight = 0x8, kAccept = 0x10, kBack = 0x20, kLb = 0x100, kRb = 0x200;
// S114 MATCHSETUPREST: LT / RT (the dispatch table 0x8200F580: 0x400 / 0x800 run the object's slots 15 / 18); pending tab presses too.
constexpr uint32_t kLt = 0x400, kRt = 0x800;
// The mixin's words (sub_823BC968).
constexpr uint32_t kMPadSlot = 12, kMRow = 20, kMRows = 24, kMRowWrap = 28, kMRowOn = 32, kMCol = 36, kMCols = 40, kMColWrap = 44,
                   kMColOn = 48, kMPressWord = 56;
constexpr uint32_t kPadTable = 0x8200F510, kPadRowBytes = 16, kPadSlots = 16;  // up, right, down, left masks per pad slot
constexpr int kMaxAxis = 256;                // cells scanned per axis (the entrance list has 70 rows)
constexpr uint64_t kSeenFrames = 10;         // the page's mixin filled within this many guest frames: it has the input
constexpr int kPressSlack = 4;               // presses allowed beyond the walk's own length (a count read wrong)
constexpr uint64_t kClickLive = 90;          // a click not stepped for this many frames is dropped (= mouse_press::kExpireFrames)
constexpr uint32_t kTabsScripted = 0x80000000u;  // State::tabs: the pending LB / RB presses were armed by a script's event
constexpr int kWheelMax = 16;                // pending wheel notches kept at most (each way)
constexpr int kValueStall = 3;               // a value bar walk stops after this many presses that left the value word unchanged
constexpr int kValueMaxPresses = 512;        // and never presses more than this for one aim
// S114 MOUSECORE2.
constexpr uint32_t kMHeldWord = 60;          // the mixin's held word (sub_823BD358 +40 clears it; sub_823BDDB8 ORs the pad's held bits)
constexpr uint32_t kTabLeft = 0x1000u, kTabRight = 0x2000u;  // State::tabs: a pending page-arrow press (LEFT / RIGHT), not press bits
// S114 TABSTRIP: State::tabs: a pending press of the rule's Strip::next (an indicator click), not a press bit.
constexpr uint32_t kTabNext = 0x4000u;
constexpr uint32_t kTabPending = kLb | kRb | kLt | kRt | kTabLeft | kTabRight | kTabNext;
// S114 TABSTRIP: State::strip_aim = kStripArmed | kStripScripted (a script's event armed it) | serial << 16 | the clicked tab.
constexpr uint32_t kStripArmed = 0x80000000u, kStripScripted = 0x40000000u;
constexpr int kStripWait = 30;  // fills a strip walk waits for the tab word to turn after a press (a page that turns it after a
                                // rebuild); then the aim is dropped
constexpr int kHeldStall = 12;      // a held value walk stops after this many fills that left the value word unchanged (the slowest
                                    // repeat read steps on the 5th held fill: sub_833F43B8 / sub_828F7DE8)
constexpr int kHeldRepeat = 6;      // fills one held step may take (5 held + 1 released), for the held budgets
constexpr int kHeldMaxFills = 2048; // a held walk never holds longer than this for one aim
constexpr uint8_t kRemapRefuse = 0, kRemapKey = 1, kRemapIndex = 2;  // Cells::remap
constexpr uint8_t kGroupTable = 0, kGroupRecord = 1;                 // Cells::group_kind
// The YXMLBIN layout X's words (sub_823BF6B8 / sub_82411690 / sub_823BE9A0 / sub_823BF640) and a record node's children.
constexpr uint32_t kLayRecords = 4, kLayElems = 8, kLayGroups = 12, kLayRecordCount = 20, kLayElemCount = 24, kLayGroupCount = 28,
                   kLayById = 40, kLayRemap = 48, kLayElemStride = 192, kLayRecordStride = 124, kLayGroupStride = 16,
                   kNodeChildCount = 76, kNodeChildren = 100;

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
  uint32_t layout_global = 0;                      // S114 MOUSECORE: nonzero = X at [[layout_global] + layout_off] (a layout
                                                   // held by a global object, not by the page); S114 MOUSECORE3: with
                                                   // layout_via also set, X at [[[layout_global] + layout_via] + layout_off]
  // S114 MOUSECORE2 (header comment).
  uint8_t remap = kRemapRefuse;                    // a layout with the id remap: the rule's numbers are keys / indices / refused
  int32_t group = -1;                              // >= 0: cell (col, row)'s element is a CHILD of group / record (group +
  int32_t group_row_step = 0, group_col_step = 0;  // col x group_col_step + row x group_row_step); first / the steps /
  uint8_t group_kind = kGroupTable;                // band_first / the value elements are then child numbers (Adapter::group)
  uint32_t lb_off = 0, rb_off = 0;                 // nonzero: the LB / RB indicator element is the page word [page + off]
                                                   // (+ lb_element / rb_element when > 0: the moveset's RB = [page+1352] + 1)
  int32_t left_element = -1, right_element = -1;   // page arrows: a click = one LEFT / RIGHT press (-1 = none)
  // S114 MOUSECORE3: an edge_paging grid that turns its page only when the column wraps (0 -> last or last -> 0: Create a Logo's
  // grid, sub_833D08A0): a page-arrow click walks the column to the edge it points at (left 0, right the count - 1), then presses
  // that LEFT / RIGHT once. Not on a held_walk or held-value rule (there the arrow stays one press).
  bool arrows_to_edge = false;
  // S114 MOUSECORE3: the walk moves the row before the column (default: the column first). The Paint Tool's tools panel puts the
  // column back every frame while the row is its ACCEPT row (sub_833C9970), so a walk off that row must leave it first.
  bool row_first = false;
  // S114 PLACEBOX: nonzero = an element of the rule (a cell, a band, a value bar / arrows) the game did not draw lately takes the box
  // the layout places it in under the record node [page + placed_record] of X (the SDK Env's IndexBox: mouse_layout::PlacedBox);
  // 0 = drawn boxes only. For a page that hides the cells it does not highlight (ABILITIES' grid: only the cursor cell is drawn).
  uint32_t placed_record = 0;
  // S114 WM30LIST: the record node key itself, for a page whose draw enters a constant record (no page word holds it: the 30 Years
  // era cards' draw sub_828765E0 enters record 183); -1 = none. placed_record wins when both are set (PlacedKey).
  int32_t placed_key = -1;
};

// S114 MOUSECORE: a guest reader an adapter gets (a small non-template wrapper over the Env's Rd, so an adapter is a plain function).
struct Reader {
  const void* env = nullptr;
  uint32_t (*read)(const void* env, uint32_t a) = nullptr;
  uint32_t Rd(uint32_t a) const { return read ? read(env, a) : 0u; }
  uint32_t operator()(uint32_t a) const { return Rd(a); }
  template <class Env>
  static Reader Of(const Env& e) {
    return Reader{&e, [](const void* p, uint32_t a) -> uint32_t { return static_cast<const Env*>(p)->Rd(a); }};
  }
};

struct Rule;
// S114 ARROWS: which value element Adapter::value_element / ValueBox name: the slider bar, the left or the right arrow glyph.
constexpr int kValuePartBar = 0, kValuePartLeft = 1, kValuePartRight = 2;
// S114 MOUSECORE: a rule's own answers to the seam's questions (header comment); a nullptr field = not answered (the Env's method,
// else the Rule default). obj = the filled object (the mixin); element's `page` = the page object.
struct Adapter {
  int (*cursor)(Reader rd, const Rule& r, uint32_t obj, bool col) = nullptr;
  int (*count)(Reader rd, const Rule& r, uint32_t obj, bool col) = nullptr;
  int (*shown)(Reader rd, const Rule& r, uint32_t obj, bool col) = nullptr;
  int (*target)(Reader rd, const Rule& r, uint32_t obj, int col, int row, bool col_axis) = nullptr;
  int (*element)(Reader rd, const Rule& r, uint32_t page, int col, int row) = nullptr;
  // S114 MOUSECORE2: the group / record of cell (col, row) when Cells::group >= 0 (default group + the group steps); -1 = none.
  int (*group)(Reader rd, const Rule& r, uint32_t page, int col, int row) = nullptr;
  // S114 MATCHSETUPREST: the indicator element of the page (which: 0 LB, 1 RB, 2 LT, 3 RT; -1 = none), in the rule's numbering
  // (Cells::remap): a page whose indicators sit at a run-time index (an instanced group). Asked before Cells::lb_* / rb_*.
  int (*tab)(Reader rd, const Rule& r, uint32_t page, int which) = nullptr;
  // S114 NAVTABLE: the row the page's OWN navigation moves `row` to on direction `dir` (0 up, 1 right, 2 down, 3 left: DirMask's
  // order), -1 = that press does not move it there. Set: Next walks the row axis through it (NavDir: the first press of a shortest
  // path), not by the index. NavTable below answers it from a 16-byte image table.
  int (*nav)(Reader rd, const Rule& r, uint32_t obj, int row, int dir) = nullptr;
  // S114 PLACEBOX: the bar (part kValuePartBar) or, S114 ARROWS, the left / right arrow glyph (kValuePartLeft / kValuePartRight) of
  // the value row on screen at (col, row), in the rule's numbering, -1 = none: a row whose value elements are no constant step (the
  // SLIDER overlay's gauges, a pop-up's parts, rows of two kinds). Asked by ValueBox before Value::bar's / left's / right's step;
  // Value::bar / left / right >= 0 still say the rule has that kind of value cell.
  int (*value_element)(Reader rd, const Rule& r, uint32_t page, int col, int row, int part) = nullptr;
  // S114 TABSTRIP: tab k's element of the rule's Strip (asked before Strip::first / step), -1 = none (a tab not shown now).
  int (*strip)(Reader rd, const Rule& r, uint32_t page, int k) = nullptr;
  // S114 ARROWS: a second element of cell (col, row) whose drawn box joins the cell's (DrawnCellBox: their union), -1 = none: a row
  // whose name and value are apart with no row band behind them (the 30 Years options: a click on the name selects the row too).
  int (*join)(Reader rd, const Rule& r, uint32_t page, int col, int row) = nullptr;
  // S114 ROWBOX: which draw this frame (0 = the first) of the elements of the cell on screen at (col, row) is that cell's, -1 = none
  // (not drawn for it). For a list that draws ONE layout record per row at a place the page computes (the Universe PLAY MATCHES
  // cards, the calendar history): the record's elements are drawn once per row and the recorder keeps every draw (ui_box_recorder_core.h
  // FindIn's nth). Asked by PartBox; nullptr = draw 0 (every other rule).
  int (*draw)(Reader rd, const Rule& r, uint32_t page, int col, int row) = nullptr;
  // S114 BANDHOOK: the band element of the cell on screen at (col, row) (the row box DrawnCellBox takes the mouse across), in the
  // rule's numbering; -1 = the Cells default (label - first + band_first). For a rule whose label is not a constant step from its
  // band: the Universe logo picker's label carries a mode offset (+ 1 / + 2: the custom logos) that its plate does not.
  int (*band)(Reader rd, const Rule& r, uint32_t page, int col, int row) = nullptr;
};

// S114 NAVTABLE: Adapter::nav for a page whose own move reads a 16-byte image table: row k's four target words at kTable + 16 k;
// kWordUp / kWordRight / kWordDown / kWordLeft = the word index (0..3) of that direction; kRows rows. Read live (the Env's reader);
// a target outside 0..kRows-1 is no move.
template <uint32_t kTable, int kRows, int kWordUp, int kWordRight, int kWordDown, int kWordLeft>
inline int NavTable(Reader rd, const Rule&, uint32_t, int row, int dir) {
  constexpr int word[4] = {kWordUp, kWordRight, kWordDown, kWordLeft};
  if (row < 0 || row >= kRows || dir < 0 || dir > 3) return -1;
  const int32_t t = static_cast<int32_t>(rd(kTable + 16u * static_cast<uint32_t>(row) + 4u * static_cast<uint32_t>(word[dir])));
  return t >= 0 && t < kRows ? t : -1;
}

// S114 MOUSECORE: a row's value cell (header comment). A rule has value rows when `bar`, `left` / `right` or `rows` is set. Offsets
// are from the PAGE (the filled object - page_off). Rows: the cursor value the pointed row means (the seam's Target), 0..63.
struct Value {
  uint32_t word = 0;          // the value word of value row 0 (page offset); 0 = none (a bar needs it, arrows do not)
  uint8_t size = 4;           // its size in bytes: 1, 2 or 4 (a big-endian guest word)
  bool is_signed = false;     // a 1 / 2-byte word is sign-extended
  int32_t word_step = 0;      // bytes from one row's value word to the next row's (row k's word = word + k x word_step)
  int32_t min = 0, max = 0;   // the bar's range, inclusive (min at the bar's left edge, max at its right edge)
  uint32_t min_off = 0, max_off = 0;  // page offsets of min / max words (read with size / is_signed); 0 = the fixed min / max
  int32_t bar = -1;           // a slider: the bar element of row 0 (row k's = bar + the row's cell element - cells.first); -1 = none
  // S114 ARROWS (Jarrod, 2026-12-03): the arrow glyphs the game draws left / right of the value (often the two children of a cursor
  // set the page shows on the cursor row only). Row k's = left / right + k x arrow_step (k = the row on screen; step 0 = one pair the
  // rows share, the cursor row's), or Adapter::value_element. A click on one = ONE LEFT / RIGHT on that row (ArrowAt); -1 = none. A
  // row whose arrows the game does not draw sets neither: a click on it selects the row only.
  int32_t left = -1, right = -1;
  int32_t arrow_step = 0;
  uint64_t rows = 0;          // the value rows: bit k = row k; 0 = every row (S114 ARROWS: `rows` alone, no bar / arrows = value
                              // rows with no value cell: a click there selects only)
  bool held = false;          // S114 MOUSECORE2: the page steps the value from the HELD word +60 (its own repeat counter): the bar
                              // and the arrows hold LEFT / RIGHT there (StepValueHeld; an arrow click = until the word changes by
                              // one: held arrows need `word`)
  // S114 ARROWS: the two glyphs are the two answers of a two-value column (the column the page turns on for the row, +36, holds the
  // answer: left = 0, right = 1): a click on the answer the column already holds presses nothing (every LEFT / RIGHT flips it).
  bool choice = false;
};

// S114 TABSTRIP: the page's own tab presses (header comment). Elements are in the rule's numbering (Cells::remap) of its layout.
struct Strip {
  uint32_t next = 0;          // the press that turns the tab word on (any press bits: kRb, 0x80, ...); 0 = no indicator, no strip
  uint32_t prev = 0;          // the press that turns it back (kLb); 0 = the page turns one way (the strip walk wraps with `next`)
  int32_t ind_first = -1;     // indicator elements ind_first .. ind_first + ind_count - 1: a click on a drawn one = one `next`
  int32_t ind_count = 0;
  uint32_t word = 0;          // page offset of the tab word (the tab the page shows); 0 = no strip
  int32_t first = -1;         // tab k's element = first + k x step (or Adapter::strip); -1 = none
  int32_t step = 1;
  int32_t count = 0;          // the tabs (k < count); the walk's press budget is count + kPressSlack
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
  const Adapter* adapter = nullptr;  // S114 MOUSECORE: the rule's own seam answers (nullptr = none)
  Value value{};                     // S114 MOUSECORE: the value cell of the value rows (none by default)
  bool edge_paging = false;          // S114 MOUSECORE: the page turns at an edge (header comment)
  bool whole_screen = false;         // S114 MOUSECORE: ONE cell, the whole screen: a click anywhere = the accept once (no walk),
                                     // a hover selects nothing (a result / info screen where A continues)
  bool held_walk = false;            // S114 MOUSECORE2: the page moves its cursor from the HELD word +60: the walk's, the wheel's and
                                     // the page arrows' directions are held there, one fill each (the accept stays a press)
  bool wheel_pages = false;          // S114 MOUSECORE2: the wheel turns the page: one RIGHT (down) / LEFT (up) per notch
  bool accept_elsewhere = false;     // S114 SELECTPICK: the cells as usual, and a click on NO cell of the page = the accept once (no
                                     // walk; a pop-up whose options take clicks and whose A continues: src\mouse_rules\matchsetup_popup.h)
  bool held_press = false;           // S114 CABHELD: every held direction (walk, wheel, arrows, held value) is pressed into +56 on the
                                     // same fill too (a page reading +60 in its slot-24 post-move: header comment)
  Strip strip{};                     // S114 TABSTRIP: the page's own tab presses: indicator and tab strip (header comment)
  bool side = false;                 // S114 TABSTRIP: a container's own mixin that fills in the same tick as its shown page's
                                     // (the Universe container 10050): noted in the SIDE State, never in the page's (Find's side)
  bool wheel_strip = false;          // S114 TABS2: the wheel presses Strip::next (down) / Strip::prev (up), one per notch, whatever
                                     // the row axis (header comment)
  // S114 WM30LIST review (the main session's design call, as CASTHUMB's carousels): a strip / carousel whose cells' content moves
  // with the cursor (the 30 Years era cards and the match list's timeline). A hover arms nothing (Hover: a walk would move the strip,
  // the next move would aim the item now under the pointer, and the walk would run on); a click aims the ITEM under the pointer once
  // (Aim: Adapter::target) and the walk compares the cursor to that item each fill, then presses A (a touch tap: the walk, then a
  // second tap enters, src\touch_tap.h). Where its cells overlap, CellAt takes the one drawn on top (the later element).
  bool click_only = false;
  // New fields go HERE, at the end: the rows are positional, so a field inserted above shifts every row's initialisers after it
  // (S114 MATCHSETUPREST review: held_press, once inserted before accept_elsewhere, took the select pop-ups' accept_elsewhere).
};

// S114 MOUSECORE: a family's own pointer code (a canvas, a keyboard, a widget that is no mixin page): one row in its
// src\mouse_rules\<family>_hooks.inc, `{"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},` (any may be nullptr). The listener's
// creation entry points (src\mouse_creation.h) call them in table order BEFORE the mixin-page stepper; the first that returns true
// takes the event. OnUp = "my screen has the input now": a row whose OnUp answers false is skipped for every event.
struct FamilyHook {
  const char* name;
  bool (*OnMove)(float ux, float uy);
  bool (*OnClick)(float ux, float uy);
  bool (*OnDrag)(float ux, float uy);   // a move with the left button held
  bool (*OnWheel)(int detents);         // + = down (towards the player)
  bool (*OnUp)();
};
enum class HookEvent : uint8_t { Move, Click, Drag, Wheel };
// The table's rows in order (a row with name nullptr ends it), the first that takes the event wins.
inline bool RunHooks(const FamilyHook* t, int n, HookEvent ev, float ux, float uy, int detents) {
  for (int i = 0; t && i < n && t[i].name; ++i) {
    const FamilyHook& h = t[i];
    bool (*pt)(float, float) = ev == HookEvent::Move ? h.OnMove : ev == HookEvent::Click ? h.OnClick : ev == HookEvent::Drag ? h.OnDrag : nullptr;
    if (ev == HookEvent::Wheel ? !h.OnWheel : !pt) continue;
    if (h.OnUp && !h.OnUp()) continue;
    if (ev == HookEvent::Wheel ? h.OnWheel(detents) : pt(ux, uy)) return true;
  }
  return false;
}

// ---- The rule tables. Offsets are from the filled object (the mixin: page + 28 / 44). Cursor words are the mixin's (+20 / +36);
// the counts are read from it (+24 / +40) except where the page has none.
constexpr Axis kMixinRow{.cur = kMRow, .count_off = kMRows, .wrap_off = kMRowWrap, .on_off = kMRowOn};
constexpr Axis kMixinCol{.cur = kMCol, .count_off = kMCols, .wrap_off = kMColWrap, .on_off = kMColOn};
constexpr Axis kNoAxis{};
// The arena editor host's list states (sub_83375888's table 0x833758D4: the states whose post-move hands the row to the list object).
constexpr uint64_t kArenaListStates =
    (1ull << 12) | (1ull << 13) | (1ull << 14) | (1ull << 15) | (1ull << 18) | (1ull << 22) | (1ull << 25) | (1ull << 30);

}  // namespace wwe2k14::mouse_mixin_page_rules

// S114 MOUSECORE: each family's own code (adapters, constants; its SDK code only inside #ifndef WWE2K14_MOUSE_RULES_HOST, which the
// host unit defines), then its rows. A family edits only its own three files in src\mouse_rules.
#include "mouse_rules/core.h"
#include "mouse_rules/universe_a.h"
#include "mouse_rules/universe_b.h"
#include "mouse_rules/wm30_streak.h"
#include "mouse_rules/titles.h"
#include "mouse_rules/matchsetup.h"
#include "mouse_rules/replay.h"
#include "mouse_rules/finisher.h"
#include "mouse_rules/entrance.h"
#include "mouse_rules/cas_values.h"
#include "mouse_rules/cas_grids.h"
#include "mouse_rules/moveset.h"
#include "mouse_rules/story_a.h"
#include "mouse_rules/story_b.h"
#include "mouse_rules/logo.h"
#include "mouse_rules/frontend.h"
#include "mouse_rules/shop.h"
#include "mouse_rules/caa.h"
#include "mouse_rules/universe_c.h"
#include "mouse_rules/cab.h"
#include "mouse_rules/streak.h"
#include "mouse_rules/cas_grids_b.h"
#include "mouse_rules/story_c.h"
#include "mouse_rules/story_d.h"
#include "mouse_rules/universe_d.h"
#include "mouse_rules/universe_e.h"
#include "mouse_rules/wm30_b.h"
#include "mouse_rules/titles_b.h"
#include "mouse_rules/story_e.h"
#include "mouse_rules/story_f.h"
#include "mouse_rules/arena.h"
#include "mouse_rules/cas_misc.h"
#include "mouse_rules/pickers.h"
#include "mouse_rules/frontend_b.h"

namespace wwe2k14::mouse_mixin_page_rules {

constexpr Rule kRules[] = {
#include "mouse_rules/core.inc"
#include "mouse_rules/universe_a.inc"
#include "mouse_rules/universe_b.inc"
#include "mouse_rules/wm30_streak.inc"
#include "mouse_rules/titles.inc"
#include "mouse_rules/matchsetup.inc"
#include "mouse_rules/replay.inc"
#include "mouse_rules/finisher.inc"
#include "mouse_rules/entrance.inc"
#include "mouse_rules/cas_values.inc"
#include "mouse_rules/cas_grids.inc"
#include "mouse_rules/moveset.inc"
#include "mouse_rules/story_a.inc"
#include "mouse_rules/story_b.inc"
#include "mouse_rules/logo.inc"
#include "mouse_rules/frontend.inc"
#include "mouse_rules/shop.inc"
#include "mouse_rules/caa.inc"
#include "mouse_rules/universe_c.inc"
#include "mouse_rules/cab.inc"
#include "mouse_rules/streak.inc"
#include "mouse_rules/cas_grids_b.inc"
#include "mouse_rules/story_c.inc"
#include "mouse_rules/story_d.inc"
#include "mouse_rules/universe_d.inc"
#include "mouse_rules/universe_e.inc"
#include "mouse_rules/wm30_b.inc"
#include "mouse_rules/titles_b.inc"
#include "mouse_rules/story_e.inc"
#include "mouse_rules/story_f.inc"
#include "mouse_rules/arena.inc"
#include "mouse_rules/cas_misc.inc"
#include "mouse_rules/pickers.inc"
#include "mouse_rules/frontend_b.inc"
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
// What a value click asks (Want::val): none (a plain hover / click), a bar target (State::value_target), one LEFT, one RIGHT, or
// (S114 ARROWS) the row only: a click on a value row's text / band walks there and presses nothing.
constexpr uint8_t kValNone = 0, kValBar = 1, kValLeft = 2, kValRight = 3, kValSelect = 4;
// A value click that changes the value (a bar target or an arrow), not a select.
inline bool ValuePress(uint8_t v) { return v == kValBar || v == kValLeft || v == kValRight; }
// What a hover / click wants of the cursor (game thread reads it at the fill): col / row are CURSOR values (the seam's Target of the
// pointed cell, read when the pointer aimed; the pointed cell itself for a plain page), -1 = that axis is not walked.
struct Want {
  bool valid = false, click = false;
  int col = -1, row = -1;
  bool scripted = false;  // armed by a script's mouse event (src\mouse_script_core.h ArmedBy)
  uint8_t val = kValNone; // S114 MOUSECORE: a value click (kVal*): at the cell, the value presses instead of the accept
};
struct StepResult {
  uint32_t bits = 0;
  bool done = false;  // nothing left to press: the caller drops the armed action
  uint32_t held = 0;  // S114 MOUSECORE2: bits to OR into the filled mixin's HELD word +60 this fill (NoteHeld / TakeHeld)
};

inline int Signed(uint32_t w) { return int(int32_t(w)); }

// Env: uint32_t Rd(uint32_t a); Box CellBox(const Rule&, uint32_t page, uint32_t obj, int col, int row) (the SDK Env: DrawnCellBox
//      over its ElementBox(const Rule&, uint32_t page, int32_t element), the drawn box of one element of the rule's layout);
//      Box TabBox(const Rule&, uint32_t page, uint32_t obj, bool rb); uint64_t Frame();
//      bool Scripted() (UI thread: the event being delivered is a script's); bool ScriptBusy() (game thread: a script runs).
//      Optional (the seam, header comment): Cursor, Count, Shown, Target, Element; ElementBox (the value cells' boxes: an Env
//      without it has no value cells); S114 MOUSECORE2: IndexBox(const Rule&, uint32_t page, int32_t index) (the drawn box of the
//      layout's element INDEX, no remap: the group / record cells), ArrowBox(const Rule&, uint32_t page, uint32_t obj, bool right)
//      (the page arrows' boxes).

// The page object of a filled object `obj` under rule r.
inline uint32_t PageOf(const Rule& r, uint32_t obj) { return obj >= r.page_off ? obj - r.page_off : 0; }

// The layout X the rule's cells are elements of (0 = none): [page + layout_off], or [[page + layout_via] + layout_off], or
// [[layout_global] + layout_off], or (S114 MOUSECORE3, both set) [[[layout_global] + layout_via] + layout_off].
template <class Env>
inline uint32_t LayoutOf(Env& e, const Rule& r, uint32_t page) {
  if (!page || !r.cells.layout_off) return 0;
  uint32_t holder = r.cells.layout_global ? e.Rd(r.cells.layout_global)
                    : r.cells.layout_via   ? e.Rd(page + r.cells.layout_via)
                                           : page;
  if (holder && r.cells.layout_global && r.cells.layout_via) holder = e.Rd(holder + r.cells.layout_via);
  return holder ? e.Rd(holder + r.cells.layout_off) : 0;
}
// The rule's state gate: open when it has none, or when the page's state word is one of its states.
template <class Env>
inline bool GateOpen(Env& e, const Rule& r, uint32_t page) {
  if (!r.gate_states) return true;
  const uint32_t st = e.Rd(page + r.gate_off);
  return st < 64 && ((r.gate_states >> st) & 1);
}
// S114 WM30LIST: the record node key the rule's placed boxes are placed under (Cells::placed_record: the page word; else
// Cells::placed_key), -1 = none (drawn boxes only). The SDK Env's IndexBox asks it for an element the game did not draw lately.
template <class Env>
inline int32_t PlacedKey(Env& e, const Rule& r, uint32_t page) {
  if (r.cells.placed_record) return page ? int32_t(e.Rd(page + r.cells.placed_record)) : -1;
  return r.cells.placed_key;
}

// The rule of a filled mixin, -1 when none (only rules of `hook`).
template <class Env>
inline int Find(Env& e, uint32_t obj, Hook hook = Hook::MixinFill, const Rule* table = kRules, int count = kRuleCount, int side = 0) {
  if (!obj) return -1;
  for (int i = 0; i < count; ++i) {
    const Rule& r = table[i];
    if (r.hook != hook || int(r.side) != side) continue;  // S114 TABSTRIP: side rows in the side State only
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

// ---- The seam: each Ask* uses the rule's adapter's answer, else the Env's own method, else the Rule's default.
inline int ElementDefault(const Rule& r, int col, int row) { return r.cells.first + col * r.cells.col_step + row * r.cells.row_step; }
inline int ClampAxis(int n) { return n < 0 ? 0 : n > kMaxAxis ? kMaxAxis : n; }
template <class Env>
inline int AskCursor(Env& e, const Rule& r, uint32_t obj, bool col) {
  if (r.adapter && r.adapter->cursor) return r.adapter->cursor(Reader::Of(e), r, obj, col);
  if constexpr (requires { { e.Cursor(r, obj, col) } -> std::convertible_to<int>; }) return e.Cursor(r, obj, col);
  else return Cur(e, obj, col ? r.col : r.row);
}
template <class Env>
inline int AskCount(Env& e, const Rule& r, uint32_t obj, bool col) {
  if (r.adapter && r.adapter->count) return ClampAxis(r.adapter->count(Reader::Of(e), r, obj, col));
  if constexpr (requires { { e.Count(r, obj, col) } -> std::convertible_to<int>; }) {
    return ClampAxis(e.Count(r, obj, col));
  } else return Count(e, obj, col ? r.col : r.row);
}
template <class Env>
inline int AskShown(Env& e, const Rule& r, uint32_t obj, bool col) {
  if (r.adapter && r.adapter->shown) return ClampAxis(r.adapter->shown(Reader::Of(e), r, obj, col));
  if constexpr (requires { { e.Shown(r, obj, col) } -> std::convertible_to<int>; }) {
    return ClampAxis(e.Shown(r, obj, col));
  } else return AskCount(e, r, obj, col);
}
template <class Env>
inline int AskTarget(Env& e, const Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (r.adapter && r.adapter->target) return r.adapter->target(Reader::Of(e), r, obj, col, row, col_axis);
  if constexpr (requires { { e.Target(r, obj, col, row, col_axis) } -> std::convertible_to<int>; }) return e.Target(r, obj, col, row, col_axis);
  else return col_axis ? col : row;
}
// The element of cell (col, row) of the page (page 0: an adapter's element answer is asked with no page).
template <class Env>
inline int AskElement(Env& e, const Rule& r, uint32_t page, int col, int row) {
  if (r.adapter && r.adapter->element) return r.adapter->element(Reader::Of(e), r, page, col, row);
  if constexpr (requires { { e.Element(r, col, row) } -> std::convertible_to<int>; }) return e.Element(r, col, row);
  else return ElementDefault(r, col, row);
}
template <class Env>
inline int AskElement(Env& e, const Rule& r, int col, int row) { return AskElement(e, r, 0u, col, row); }
// S114 MOUSECORE2: the group / record of cell (col, row) of a group-form rule (Cells::group >= 0), -1 = none.
template <class Env>
inline int AskGroup(Env& e, const Rule& r, uint32_t page, int col, int row) {
  if (r.cells.group < 0) return -1;
  if (r.adapter && r.adapter->group) return r.adapter->group(Reader::Of(e), r, page, col, row);
  return r.cells.group + col * r.cells.group_col_step + row * r.cells.group_row_step;
}

// ---- S114 MOUSECORE2: the layout's own element numbering (pure models of the getters, read through the Env).
// The element INDEX the getter sub_823BF6B8 reads for number n of layout X (-1 = none): n itself when X has no id remap; when
// [X+40] and [X+48] are both set the getter looks n up as a KEY (sub_82411690: 8-byte {key, index} records at [[X+48]], count
// [[X+48]+8]; the index is the record's second word), and `remap` says what the rule's number is there (kRemapKey: a key, as the
// game's code passes it; kRemapIndex: an index the rule already resolved; kRemapRefuse: no box, the S111 behaviour). The index
// must be 0 <= i < [X+24] (sub_823BF6B8 +4C..+58).
template <class Env>
inline int32_t LayoutIndex(Env& e, uint32_t X, int32_t n, uint8_t remap) {
  if (!X || n < 0 || !e.Rd(X + kLayElems)) return -1;
  int32_t i = n;
  if (e.Rd(X + kLayById) && e.Rd(X + kLayRemap)) {
    if (remap == kRemapRefuse) return -1;
    if (remap == kRemapKey) {
      const uint32_t m = e.Rd(X + kLayRemap), recs = e.Rd(m);
      const int32_t k = Signed(e.Rd(m + 8));
      i = -1;
      for (int32_t j = 0; recs && j < k && j < 4096; ++j)
        if (e.Rd(recs + 8u * uint32_t(j)) == uint32_t(n)) {
          i = Signed(e.Rd(recs + 8u * uint32_t(j) + 4));
          break;
        }
    }
  }
  return i >= 0 && i < Signed(e.Rd(X + kLayElemCount)) ? i : -1;
}
// Record node `key` of layout X (sub_823BF640: by the id word +0 when [X+40] is set, else by index), 0 when none.
template <class Env>
inline uint32_t RecordNode(Env& e, uint32_t X, int32_t key) {
  const uint32_t arr = X ? e.Rd(X + kLayRecords) : 0;
  if (!arr) return 0;
  const int32_t n = Signed(e.Rd(X + kLayRecordCount));
  if (e.Rd(X + kLayById)) {
    for (int32_t k = 0; k < n && k < 4096; ++k)
      if (Signed(e.Rd(arr + kLayRecordStride * uint32_t(k))) == key) return arr + kLayRecordStride * uint32_t(k);
    return 0;
  }
  return key >= 0 && key < n ? arr + kLayRecordStride * uint32_t(key) : 0;
}
// The element INDEX of child c of group g (kGroupTable: sub_823BE9A0, the group table [X+12] of 16-byte {child count, children},
// g < [X+28], c < the count) or of record node g (kGroupRecord: sub_823BF640's node, children [node+100]; sub_82A1A2E8 = (child
// pointer - element 0) / 192; the bound c < [node+76] is ours, the helper reads none), -1 = none or not an element of X's array.
template <class Env>
inline int32_t GroupChildIndex(Env& e, uint32_t X, int32_t g, int32_t c, uint8_t kind) {
  if (!X || g < 0 || c < 0) return -1;
  uint32_t first = 0;
  if (kind == kGroupRecord) {
    const uint32_t node = RecordNode(e, X, g);
    if (!node || c >= Signed(e.Rd(node + kNodeChildCount))) return -1;
    first = e.Rd(node + kNodeChildren);
  } else {
    const uint32_t groups = e.Rd(X + kLayGroups);
    if (!groups || g >= Signed(e.Rd(X + kLayGroupCount))) return -1;
    const uint32_t row = groups + kLayGroupStride * uint32_t(g);
    if (c >= Signed(e.Rd(row))) return -1;
    first = e.Rd(row + 4);
  }
  const uint32_t arr = e.Rd(X + kLayElems), p = first + kLayElemStride * uint32_t(c);
  if (!arr || !first || p < arr || (p - arr) % kLayElemStride) return -1;
  const uint32_t i = (p - arr) / kLayElemStride;
  return i < e.Rd(X + kLayElemCount) ? int32_t(i) : -1;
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

// The drawn box of one element of the rule's layout, when the Env draws them (ElementBox).
template <class Env>
inline Box ElementBoxOf(Env& e, const Rule& r, uint32_t page, int32_t element) {
  if constexpr (requires { { e.ElementBox(r, page, element) } -> std::convertible_to<Box>; }) {
    return element >= 0 ? e.ElementBox(r, page, element) : Box{};
  } else return {};
}
// S114 ROWBOX: the draw of cell (col, row)'s elements this frame (0 = the first): Adapter::draw, else 0; -1 = not drawn for it.
template <class Env>
inline int AskDraw(Env& e, const Rule& r, uint32_t page, int col, int row) {
  return r.adapter && r.adapter->draw ? r.adapter->draw(Reader::Of(e), r, page, col, row) : 0;
}
// S114 MOUSECORE2: the drawn box of element `number` of cell (col, row): the rule's own numbering (ElementBox) or, for a group-form
// rule, child `number` of the cell's group / record resolved to the layout's element index (GroupChildIndex) and the Env's IndexBox.
// S114 ROWBOX: a cell whose draw (AskDraw) is n > 0 takes the box of the n-th draw (the Env's ElementBox with a draw number); an Env
// without that form, or a group-form rule, gives none.
template <class Env>
inline Box PartBox(Env& e, const Rule& r, uint32_t page, int col, int row, int32_t number) {
  const int nth = AskDraw(e, r, page, col, row);
  if (nth < 0) return {};
  if (nth > 0) {
    if constexpr (requires { { e.ElementBox(r, page, number, nth) } -> std::convertible_to<Box>; }) {
      return r.cells.group < 0 && number >= 0 ? e.ElementBox(r, page, number, nth) : Box{};
    } else return {};
  }
  if (r.cells.group < 0) return ElementBoxOf(e, r, page, number);
  if constexpr (requires { { e.IndexBox(r, page, number) } -> std::convertible_to<Box>; }) {
    const int32_t i = GroupChildIndex(e, LayoutOf(e, r, page), AskGroup(e, r, page, col, row), number, r.cells.group_kind);
    return i >= 0 ? e.IndexBox(r, page, i) : Box{};
  } else return {};
}

// The pointer box of cell (col, row) from what the game drew: e.ElementBox(r, page, element) = the drawn box of one element of the
// rule's layout (not set when it was not drawn lately). A row takes the mouse across the WHOLE row it takes up (Jarrod, S111
// FIXMIXIN review): the box is the row's band (cells.band_first: the layout's own row box, drawn behind the label), reaching down
// to the next row's band top when a gap lies between them (a point between two rows is the upper row's: the row step). A row whose
// label the game did not draw is no target (a hidden or empty row), whatever its band; a band not drawn, or one that does not hold
// the label's middle (not that row's), leaves the label's own box. (S114 MOUSECORE2: each box through PartBox, so a group-form
// rule's numbers are children of the cell's group. S114 BANDHOOK: the band element through AskBand, so an Adapter::band names it.)
// S114 ARROWS: the cell box `b` joined with the drawn box of the rule's Adapter::join element of the cell (their union), when both
// are drawn; else `b` as it is.
template <class Env>
inline Box JoinBox(Env& e, const Rule& r, uint32_t page, int col, int row, Box b) {
  if (!b.set || !r.adapter || !r.adapter->join) return b;
  const int32_t el = r.adapter->join(Reader::Of(e), r, page, col, row);
  const Box j = el < 0 ? Box{} : PartBox(e, r, page, col, row, el);
  if (!j.set) return b;
  b.x0 = j.x0 < b.x0 ? j.x0 : b.x0, b.y0 = j.y0 < b.y0 ? j.y0 : b.y0;
  b.x1 = j.x1 > b.x1 ? j.x1 : b.x1, b.y1 = j.y1 > b.y1 ? j.y1 : b.y1;
  return b;
}
// S114 BANDHOOK: the band element of cell (col, row) whose label is `label`: Adapter::band, else (or -1 from it) the Cells default
// label - first + band_first; -1 = no band (the label's own box).
template <class Env>
inline int AskBand(Env& e, const Rule& r, uint32_t page, int col, int row, int label) {
  if (r.adapter && r.adapter->band)
    if (const int b = r.adapter->band(Reader::Of(e), r, page, col, row); b >= 0) return b;
  return r.cells.band_first < 0 || label < 0 ? -1 : label - r.cells.first + r.cells.band_first;
}
template <class Env>
inline Box DrawnCellBox(Env& e, const Rule& r, uint32_t page, int col, int row) {
  if (r.cells.first < 0) return {};
  const int label = AskElement(e, r, page, col, row);
  const Box l = PartBox(e, r, page, col, row, label);
  if (!l.set) return JoinBox(e, r, page, col, row, l);
  const int band = AskBand(e, r, page, col, row, label);
  if (band < 0) return JoinBox(e, r, page, col, row, l);
  Box b = PartBox(e, r, page, col, row, band);
  const float mid = (l.y0 + l.y1) * 0.5f;
  if (!b.set || mid < b.y0 || mid >= b.y1) return JoinBox(e, r, page, col, row, l);
  // The next row's band: the adapter's answer for it, else one row step on (the old rule, kept for a rule without Adapter::band).
  int next_band = band + r.cells.row_step;
  if (r.adapter && r.adapter->band)
    if (const int nb = r.adapter->band(Reader::Of(e), r, page, col, row + 1); nb >= 0) next_band = nb;
  const Box next = PartBox(e, r, page, col, row + 1, next_band);
  if (next.set && next.y0 > b.y1 && next.y0 - b.y1 < b.y1 - b.y0) b.y1 = next.y0;
  return JoinBox(e, r, page, col, row, b);
}

// The cell under the point (units of the Env's boxes), not ok when none. S114 WM30LIST review: a click_only strip's cells overlap
// (the 30 Years era cards by 44 px, the match list's group 26 lies on group 25 in window slots 0 / 1); there the cell drawn on top
// wins: the one whose element is later in the layout (siblings draw in child order: the cursor card's frame 585 + c after the shadows
// and icon sets of group 30; group 26 after 25 and the select card group 27 last, under the slot's TimeLineSet group).
template <class Env>
inline Cell CellAt(Env& e, const Rule& r, uint32_t obj, float ux, float uy) {
  const uint32_t page = PageOf(r, obj);
  const int rows = r.row.cur ? AskShown(e, r, obj, false) : 1, cols = r.col.cur ? AskShown(e, r, obj, true) : 1;
  Cell top{};
  int top_element = -1;
  for (int c = 0; c < cols; ++c)
    for (int w = 0; w < rows; ++w) {
      if (!e.CellBox(r, page, obj, c, w).Contains(ux, uy)) continue;
      if (!r.click_only) return Cell{c, w, true};
      const int element = AskElement(e, r, page, c, w);
      if (!top.ok || element > top_element) top = Cell{c, w, true}, top_element = element;
    }
  return top;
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

// S114 NAVTABLE: the direction (DirMask's order) of the first press of a shortest path from row `cur` to row `want` through the
// rule's Adapter::nav (rows 0..n-1; a press that keeps the row is no step), -1 when no path reaches it (or no nav). Breadth first,
// the directions tried up, right, down, left at each row.
template <class Env>
inline int NavDir(Env& e, const Rule& r, uint32_t obj, int cur, int want, int n) {
  if (!r.adapter || !r.adapter->nav || n <= 0 || n > kMaxAxis || cur < 0 || cur >= n || want < 0 || want >= n || cur == want) return -1;
  int8_t first[kMaxAxis];   // the first direction of the path that reached the row; -1 = not reached; 4 = the start
  int16_t queue[kMaxAxis];  // each row is queued once
  for (int i = 0; i < n; ++i) first[i] = -1;
  first[cur] = 4;
  int head = 0, tail = 0;
  queue[tail++] = static_cast<int16_t>(cur);
  const Reader rd = Reader::Of(e);
  while (head < tail) {
    const int row = queue[head++];
    for (int d = 0; d < 4; ++d) {
      const int to = r.adapter->nav(rd, r, obj, row, d);
      if (to < 0 || to >= n || first[to] != -1) continue;
      first[to] = static_cast<int8_t>(row == cur ? d : first[row]);
      if (to == want) return first[to];
      queue[tail++] = static_cast<int16_t>(to);
    }
  }
  return -1;
}

// S114 MOUSECORE2: the LB / RB indicator element of the page: the page word [page + lb_off / rb_off] (+ lb_element / rb_element
// when > 0) when the offset is set, else lb_element / rb_element; -1 = none.
template <class Env>
inline int32_t TabElement(Env& e, const Rule& r, uint32_t page, bool rb) {
  if (r.adapter && r.adapter->tab) return page ? r.adapter->tab(Reader::Of(e), r, page, rb ? 1 : 0) : -1;
  const uint32_t off = rb ? r.cells.rb_off : r.cells.lb_off;
  const int32_t el = rb ? r.cells.rb_element : r.cells.lb_element;
  if (!off) return el;
  if (!page) return -1;
  const int32_t w = Signed(e.Rd(page + off));
  return w < 0 ? -1 : w + (el > 0 ? el : 0);
}
// S114 MATCHSETUPREST: the LT / RT indicator element (only an adapter's tab answers it), -1 = none.
template <class Env>
inline int32_t TriggerElement(Env& e, const Rule& r, uint32_t page, bool rt) {
  return r.adapter && r.adapter->tab && page ? r.adapter->tab(Reader::Of(e), r, page, rt ? 3 : 2) : -1;
}
// S114 TABSTRIP: tab k's element of the rule's strip (Adapter::strip, else Strip::first + k x step), -1 = none.
template <class Env>
inline int32_t StripElement(Env& e, const Rule& r, uint32_t page, int k) {
  if (k < 0 || k >= r.strip.count || !page) return -1;
  if (r.adapter && r.adapter->strip) return r.adapter->strip(Reader::Of(e), r, page, k);
  return r.strip.first < 0 ? -1 : r.strip.first + k * r.strip.step;
}
// S114 MOUSECORE2: a held-word rule (held_walk, or a held value) is pressed by the player when the game's own fill put one of the
// object's direction masks into its held word (the tick cleared it before the fills: sub_823BD358 +40; ours is ORed after Step).
template <class Env>
inline bool PlayerHolds(Env& e, const Rule& r, uint32_t obj) {
  if (!r.held_walk && !r.value.held) return false;
  const uint32_t dirs = DirMask(e, r, obj, 0) | DirMask(e, r, obj, 1) | DirMask(e, r, obj, 2) | DirMask(e, r, obj, 3);
  return (e.Rd(obj + kMHeldWord) & dirs) != 0;
}

// The next press toward the wanted cursor values (Want: already the seam's Target), one direction per fill; `arrived` when the
// cursor is on them; `unreachable` when a value is out of the axis's count now, or off the cursor on an axis the game does not move
// (nothing to press, never an accept). The column axis goes first (a page flip may reset the row), then the row (S114 MOUSECORE3:
// Cells::row_first the other way). An edge_paging rule walks directly (never the short way over the wrap: there the page turns).
template <class Env>
inline uint32_t Next(Env& e, const Rule& r, uint32_t obj, const Want& w, bool& arrived, bool& unreachable) {
  arrived = false, unreachable = false;
  uint32_t bits = 0;
  // One axis: true when it decides this fill (a press toward its value, or the value is unreachable).
  const auto axis = [&](bool col) -> bool {
    const Axis& a = col ? r.col : r.row;
    const int want = col ? w.col : w.row;
    if (!a.cur || want < 0) return false;
    const int n = AskCount(e, r, obj, col), cur = AskCursor(e, r, obj, col);
    if (!col && r.adapter && r.adapter->nav) {  // S114 NAVTABLE: the page's own table moves the row (NavDir)
      if (want >= n) { unreachable = true; return true; }
      if (cur == want) return false;
      const int dir = NavDir(e, r, obj, cur, want, n);
      if (dir < 0 || !Moves(e, obj, a)) { unreachable = true; return true; }
      bits = DirMask(e, r, obj, dir);
      return true;
    }
    const int d = r.edge_paging ? want - cur : Delta(cur, want, n, Wraps(e, obj, a));
    if (want >= n || (d && !Moves(e, obj, a))) { unreachable = true; return true; }
    if (d) { bits = DirMask(e, r, obj, col ? (d > 0 ? 1 : 3) : (d > 0 ? 2 : 0)); return true; }
    return false;
  };
  const bool col_first = !r.cells.row_first;
  if (axis(col_first) || axis(!col_first)) return bits;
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

// ---- S114 MOUSECORE: value cells (header comment; Rule::value).
inline bool HasValue(const Rule& r) { return r.value.bar >= 0 || r.value.left >= 0 || r.value.right >= 0 || r.value.rows != 0; }
inline bool IsValueRow(const Rule& r, int row) {
  if (!HasValue(r) || row < 0) return false;
  return !r.value.rows || (row < 64 && ((r.value.rows >> row) & 1));
}
// S114 ARROWS review (the main session's decision, 2026-12-03): a value rule whose game draws no value control (no arrow glyph,
// no bar: cab_info's yes / no rows, the Match Up picture) steps its row by a click on the row the cursor is already on (Click: one
// RIGHT), the select-then-act shape of the touch rule; a held one only with its value word (StepValueHeld steps toward word +- 1).
inline bool StepsWhenSelected(const Rule& r) {
  return r.value.bar < 0 && r.value.left < 0 && r.value.right < 0 && (!r.value.held || r.value.word);
}
// A 1 / 2 / 4-byte big-endian guest value at a (read through its aligned word).
template <class Env>
inline int ReadSized(Env& e, uint32_t a, int size, bool is_signed) {
  if (size != 1 && size != 2) return Signed(e.Rd(a));
  if ((a & 3u) + uint32_t(size) > 4u) return 0;
  const uint32_t w = e.Rd(a & ~3u), sh = (4u - uint32_t(size) - (a & 3u)) * 8u;
  const uint32_t v = (w >> sh) & (size == 1 ? 0xFFu : 0xFFFFu);
  if (!is_signed) return int(v);
  return size == 1 ? int(int8_t(uint8_t(v))) : int(int16_t(uint16_t(v)));
}
template <class Env>
inline bool ValueRange(Env& e, const Rule& r, uint32_t page, int& lo, int& hi) {
  const Value& v = r.value;
  lo = v.min_off ? ReadSized(e, page + v.min_off, v.size, v.is_signed) : v.min;
  hi = v.max_off ? ReadSized(e, page + v.max_off, v.size, v.is_signed) : v.max;
  return hi > lo;
}
template <class Env>
inline bool ValueNow(Env& e, const Rule& r, uint32_t page, int row, int& out) {
  if (!r.value.word || row < 0) return false;
  out = ReadSized(e, page + r.value.word + uint32_t(row * r.value.word_step), r.value.size, r.value.is_signed);
  return true;
}
// The bar (part kValuePartBar) or an arrow glyph (kValuePartLeft / kValuePartRight, S114 ARROWS) of the on-screen cell `screen`:
// the adapter's value_element when it has one (S114 PLACEBOX); else the bar = the row's element + the bar's offset from first, an
// arrow = Value::left / right + the on-screen row x arrow_step.
template <class Env>
inline Box ValueBox(Env& e, const Rule& r, uint32_t page, const Cell& screen, int part) {
  const int32_t first = part == kValuePartBar ? r.value.bar : part == kValuePartLeft ? r.value.left : r.value.right;
  if (first < 0 || !screen.ok) return {};
  if (r.adapter && r.adapter->value_element) {
    const int el = r.adapter->value_element(Reader::Of(e), r, page, screen.col, screen.row, part);
    return el < 0 ? Box{} : PartBox(e, r, page, screen.col, screen.row, el);
  }
  if (part != kValuePartBar) return PartBox(e, r, page, screen.col, screen.row, first + screen.row * r.value.arrow_step);
  if (r.cells.first < 0) return {};
  return PartBox(e, r, page, screen.col, screen.row, AskElement(e, r, page, screen.col, screen.row) - r.cells.first + first);
}
// The value under x on the bar's box: min at its left edge, max at its right edge, linear, rounded; clamped outside it.
inline int ValueAtX(const Box& b, float x, int lo, int hi) {
  const float wd = b.x1 - b.x0;
  float f = wd > 0 ? (x - b.x0) / wd : 0.f;
  f = f < 0 ? 0 : f > 1 ? 1 : f;
  return lo + int(f * float(hi - lo) + 0.5f);
}
// S114 ARROWS: the on-screen value cell whose arrow glyph (Value::left / right) holds the point, `val` = kValLeft / kValRight; not
// ok when none. Every on-screen value row is tried; a glyph several rows share (arrow_step 0: one pair, drawn on the cursor row) is
// the cursor row's, so a hit on the cursor row wins over the others.
template <class Env>
inline Cell ArrowAt(Env& e, const Rule& r, uint32_t obj, float ux, float uy, uint8_t& val) {
  val = kValNone;
  if (r.value.left < 0 && r.value.right < 0) return Cell{};
  const uint32_t page = PageOf(r, obj);
  const int rows = r.row.cur ? AskShown(e, r, obj, false) : 1, cols = r.col.cur ? AskShown(e, r, obj, true) : 1;
  const int cur = r.row.cur ? AskCursor(e, r, obj, false) : 0;
  Cell hit{};
  uint8_t hit_val = kValNone;
  for (int c = 0; c < cols; ++c)
    for (int w = 0; w < rows; ++w) {
      const Cell screen{c, w, true};
      const Cell aim = Aim(e, r, obj, screen);
      if (!aim.ok || !IsValueRow(r, aim.row)) continue;
      const bool left = ValueBox(e, r, page, screen, kValuePartLeft).Contains(ux, uy);
      if (!left && !ValueBox(e, r, page, screen, kValuePartRight).Contains(ux, uy)) continue;
      const uint8_t v = left ? kValLeft : kValRight;
      if (aim.row == cur) {
        val = v;
        return screen;
      }
      if (!hit.ok) hit = screen, hit_val = v;
    }
  val = hit_val;
  return hit;
}

// ---- The state shared by the UI thread (hover / click) and the game thread (the fill's step).
struct State {
  std::atomic<uint32_t> obj{0};       // the filled object that matched a rule last (game thread)
  std::atomic<int> rule{-1};
  std::atomic<uint64_t> seen{0};      // the frame it filled
  std::atomic<uint64_t> want{0};      // packed Want (Pack / Unpack), UI thread -> game thread
  std::atomic<uint32_t> tabs{0};      // pending LB / RB / page-arrow presses (kTabPending) (+ kTabsScripted: a script's event armed them)
  std::atomic<uint64_t> click_frame{0};  // the frame a click was armed / last stepped (a click older than kClickLive is stale)
  std::atomic<uint64_t> value_target{0};  // S114: a bar's target value (low 32 bits) and the serial of the want it is for (bits 32..47)
  mouse_ask::CountCell wheel;         // S114: pending wheel notches (+ = DOWN) and who armed them, one word (S114 MOUSECORE2)
  int presses = 0;                    // game thread: presses spent on the current want
  uint64_t last_want = 0;             // game thread: the packed want `presses` counts for (a new aim gets its own budget)
  int val_dir = 0;                    // game thread: the bar walk's press direction for the current want (0 = none yet)
  int val_last = 0, val_stall = 0;    // game thread: the value word at the bar walk's last press; presses that left it unchanged
  int val_step = 0;                   // game thread (S114 MOUSECORE2): the largest change one held fill made (the repeat's step)
  int val_run = 0;                    // game thread (S114 MOUSECORE2 review): consecutive fills, up to the last, whose step held
                                      //   bits (the page's repeat counter counts them: sub_828F7DE8 +74..+A8); 0 = it restarted
  bool val_run_short = false;         // game thread: the held run began with less than one repeat step left (its first step is 1)
  int val_arrow = 0;                  // game thread (S114 MOUSECORE2): a held arrow click's target (the value +- 1)
  uint64_t val_arrow_for = 0;         // game thread: the packed want val_arrow is for
  uint32_t held_obj = 0, held_bits = 0;  // game thread (S114 MOUSECORE2): the held bits the SDK's step left for its mixin's OnFill
  uint64_t held_frame = 0;            //   (NoteHeld / TakeHeld) and the frame they are for
  uint64_t serial = 0;                // UI thread
  struct DragCell {                   // UI thread: the bar a left click started on (Drag re-aims it until the release)
    bool on = false;
    uint32_t obj = 0;
    int rule = -1, col = -1, row = -1, aim_col = -1, aim_row = -1, last = 0;
  } drag;
  const Rule* table = kRules;         // the rule table (a unit plants another)
  int table_count = kRuleCount;
  // S114 TABSTRIP: a pending tab-strip click (kStripArmed | kStripScripted | serial << 16 | tab), UI thread -> game thread, and the
  // game thread's walk of it (StepStrip).
  std::atomic<uint32_t> strip_aim{0};
  uint32_t strip_for = 0;             // game thread: the aim strip_presses counts for
  int strip_presses = 0, strip_wait = 0, strip_last = 0;  // presses spent; fills waited since the last; the word at the last press
  bool side = false;                  // S114 TABSTRIP: the SIDE State: it notes Rule::side rows only (the SDK's S2)
};

// (S114 ARROWS: Want::val in bits 56..58, kValSelect needs three)
inline uint64_t Pack(const Want& w, uint64_t serial) {
  return (w.valid ? 1ull << 63 : 0) | (w.click ? 1ull << 62 : 0) | (w.scripted ? 1ull << 61 : 0) | (uint64_t(w.val & 7) << 56) |
         ((serial & 0xFFFF) << 32) | (uint64_t(uint32_t(w.col + 1) & 0xFFFF) << 16) | uint64_t(uint32_t(w.row + 1) & 0xFFFF);
}
inline Want Unpack(uint64_t v) {
  Want w;
  w.valid = (v >> 63) & 1, w.click = (v >> 62) & 1, w.scripted = (v >> 61) & 1, w.val = uint8_t((v >> 56) & 7);
  w.col = int((v >> 16) & 0xFFFF) - 1, w.row = int(v & 0xFFFF) - 1;
  return w;
}
inline uint64_t PackValue(int target, uint64_t serial) { return ((serial & 0xFFFF) << 32) | uint64_t(uint32_t(target)); }
// S114 MOUSECORE2: the source an arm carries = the event being delivered (the Env's Scripted: in the SDK mouse_script::Scripted, the
// same test mouse_script::ArmedBy maps), so the unit's planted script events arm as the SDK's do.
template <class Env>
inline mouse_ask::Src ArmSrcOf(Env& e) { return mouse_ask::Src(uint8_t(e.Scripted() ? 1 : 0)); }

// Game thread, at the page's fill (r3 = obj): note which page has the input.
template <class Env>
inline int NoteFill(State& s, Env& e, uint32_t obj, Hook hook = Hook::MixinFill) {
  const int i = Find(e, obj, hook, s.table, s.table_count, s.side ? 1 : 0);
  if (i >= 0) {
    if (s.obj.load() != obj || s.rule.load() != i) {  // another page has the input: what was armed for the old one is dropped
      s.presses = 0;
      s.want = 0, s.tabs = 0, s.strip_aim = 0;
      s.wheel.Clear();
    }
    s.obj = obj, s.rule = i, s.seen = e.Frame();
  } else if (s.obj.load() == obj) {
    s.obj = 0, s.rule = -1;
    s.want = 0, s.tabs = 0, s.strip_aim = 0;
    s.wheel.Clear();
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
// UI thread: the rule of the page that has the input, from ONE load of s.rule (the game thread's NoteFill sets it to -1 when the page
// goes, so a second load after Up's may index the table at -1, and a rule's adapter is a function pointer); nullptr = none.
inline const Rule* InputRule(const State& s) {
  const int ri = s.rule.load();
  return ri >= 0 && ri < s.table_count ? &s.table[ri] : nullptr;
}

// UI thread: the pointer moved to (ux, uy). The cell under it becomes the target (fixed once: the cursor moving on does not
// re-target it); outside every cell the target is dropped. A pending click wins (false: refused, the next move aims it) while it is
// live: one not stepped for kClickLive frames (its page stopped filling, its press expired) is dropped by the next move.
template <class Env>
inline bool Hover(State& s, Env& e, float ux, float uy) {
  if (!Up(s, e)) return false;
  if (Unpack(s.want.load()).click && e.Frame() <= s.click_frame.load() + kClickLive) return false;
  const Rule* rp = InputRule(s);
  if (!rp) return false;
  const Rule& r = *rp;
  const uint32_t obj = s.obj.load();
  // a whole-screen cell: no hover; S114 WM30LIST review: a click_only strip neither (Rule::click_only: the walk moves what is under it)
  const Cell c = r.whole_screen || r.click_only ? Cell{} : Aim(e, r, obj, CellAt(e, r, obj, ux, uy));
  if (!c.ok) {
    s.want = 0;
    return true;
  }
  s.want = Pack(Want{true, false, c.col, c.row, e.Scripted()}, ++s.serial);
  return true;
}

// UI thread: a pending tab-word press (an LB / RB indicator; S114 MOUSECORE2: a page arrow): the press and its source in one word;
// a pending press of the other source is replaced, not joined. S114 TABSTRIP review: it replaces a pending strip walk (State::strip_aim:
// one left by an action the press sink no longer holds would otherwise walk on to its old tab after this press).
template <class Env>
inline void ArmTab(State& s, Env& e, uint32_t bit) {
  s.strip_aim = 0;
  const uint32_t src = e.Scripted() ? kTabsScripted : 0;
  uint32_t t = s.tabs.load();
  while (!s.tabs.compare_exchange_weak(t, ((t & kTabsScripted) == src ? t : 0) | bit | src)) {
  }
}

// UI thread: a left click at (ux, uy): an LB / RB indicator = one press of that button; a page arrow = one LEFT / RIGHT (S114
// MOUSECORE2); a value row's arrow glyph = the walk to that row, then one LEFT / RIGHT (S114 ARROWS: ArrowAt); a cell = the walk,
// then the accept bit once (on a value row: its bar = the value walk, S114 MOUSECORE; anywhere else = the walk only, S114 ARROWS).
// Returns true when the click was on something of the page (the caller then spends it).
template <class Env>
inline bool Click(State& s, Env& e, float ux, float uy) {
  if (!Up(s, e)) return false;
  const Rule* rp = InputRule(s);
  if (!rp) return false;
  const Rule& r = *rp;
  const uint32_t obj = s.obj.load(), page = PageOf(r, obj);
  const bool lb = e.TabBox(r, page, obj, false).Contains(ux, uy), rb = !lb && e.TabBox(r, page, obj, true).Contains(ux, uy);
  if (lb || rb) {
    ArmTab(s, e, lb ? kLb : kRb);
    return true;
  }
  // S114 MATCHSETUPREST: an LT / RT indicator (Adapter::tab 2 / 3; the Env's TriggerBox) = one press of that button.
  if constexpr (requires { { e.TriggerBox(r, page, obj, true) } -> std::convertible_to<Box>; }) {
    const bool lt = e.TriggerBox(r, page, obj, false).Contains(ux, uy), rt = !lt && e.TriggerBox(r, page, obj, true).Contains(ux, uy);
    if (lt || rt) {
      ArmTab(s, e, lt ? kLt : kRt);
      return true;
    }
  }
  // S114 TABSTRIP: the page's own tab indicator (a drawn element of Strip::ind_first ..: one Strip::next press) and its tab strip
  // (tab k: the page's tab presses until its tab word is k, StepStrip; the current tab: taken, nothing pressed).
  if constexpr (requires { { e.ElementBox(r, page, 0) } -> std::convertible_to<Box>; }) {
    if (r.strip.next && page) {
      for (int i = 0; i < r.strip.ind_count; ++i) {
        if (e.ElementBox(r, page, r.strip.ind_first + i).Contains(ux, uy)) {
          ArmTab(s, e, kTabNext);
          return true;
        }
      }
      for (int k = 0; r.strip.word && k < r.strip.count; ++k) {
        if (!e.ElementBox(r, page, StripElement(e, r, page, k)).Contains(ux, uy)) continue;
        if (k == Signed(e.Rd(page + r.strip.word)))
          s.strip_aim = 0;  // the current tab: nothing to walk (a pending aim is replaced, review)
        else
          s.strip_aim = kStripArmed | (e.Scripted() ? kStripScripted : 0u) | (uint32_t(++s.serial & 0x3FFF) << 16) | uint32_t(k);
        return true;
      }
    }
  }
  if constexpr (requires { { e.ArrowBox(r, page, obj, true) } -> std::convertible_to<Box>; }) {
    const bool al = e.ArrowBox(r, page, obj, false).Contains(ux, uy), ar = !al && e.ArrowBox(r, page, obj, true).Contains(ux, uy);
    if (al || ar) {
      // S114 MOUSECORE3: a grid that turns its page on the column wrap: walk to that edge column, then the one press (ArrivalBits).
      if (const int n = r.col.cur ? AskCount(e, r, obj, true) : 0;
          r.cells.arrows_to_edge && r.edge_paging && n > 0 && !r.held_walk && !r.value.held) {
        s.drag = {};
        s.click_frame = e.Frame();
        s.want = Pack(Want{true, true, al ? 0 : n - 1, -1, e.Scripted(), al ? kValLeft : kValRight}, ++s.serial);
        return true;
      }
      ArmTab(s, e, al ? kTabLeft : kTabRight);
      return true;
    }
  }
  // S114 MOUSECORE: a whole-screen rule takes no cell (anywhere = the accept); S114 SELECTPICK: accept_elsewhere = a click on no cell.
  // S114 ARROWS: a value row's arrow glyph first (ArrowAt: that row, then one LEFT / RIGHT), else the cell under the point.
  uint8_t val = kValNone;
  Cell screen = r.whole_screen ? Cell{} : ArrowAt(e, r, obj, ux, uy, val);
  if (!screen.ok && !r.whole_screen) screen = CellAt(e, r, obj, ux, uy);
  const Cell c = Aim(e, r, obj, screen);
  if (!c.ok && (r.whole_screen || r.accept_elsewhere)) {  // the accept once, no walk (Next arrives at once on the -1 cell)
    s.drag = {};
    s.click_frame = e.Frame();
    s.want = Pack(Want{true, true, -1, -1, e.Scripted()}, ++s.serial);
    return true;
  }
  if (!c.ok) return false;
  s.drag = {};
  int target = 0;
  if (val == kValNone && IsValueRow(r, c.row)) {
    int lo = 0, hi = 0;
    const Box bar = ValueBox(e, r, page, screen, kValuePartBar);
    if (bar.Contains(ux, uy) && r.value.word && ValueRange(e, r, page, lo, hi)) {
      val = kValBar, target = ValueAtX(bar, ux, lo, hi);
      // a script's click holds no drag (it sends no release: the listener's left_held_ ignores it too)
      if (!e.Scripted()) s.drag = State::DragCell{true, obj, int(rp - s.table), screen.col, screen.row, c.col, c.row, target};
    } else if (StepsWhenSelected(r) && (!r.row.cur || AskCursor(e, r, obj, false) == c.row) &&
               (!r.col.cur || AskCursor(e, r, obj, true) == c.col)) {
      val = kValRight;  // S114 ARROWS review: no arrows drawn, the row already selected: one step (the touch rule's second tap)
    } else {
      val = kValSelect;  // S114 ARROWS (Jarrod): the row's text / band selects the row only; only its arrows change the value
    }
  }
  s.click_frame = e.Frame();
  const uint64_t serial = ++s.serial;
  if (val == kValBar) s.value_target = PackValue(target, serial);
  s.want = Pack(Want{true, true, c.col, c.row, e.Scripted(), val}, serial);
  return true;
}

// UI thread (S114 MOUSECORE): a move with the left button held. On the bar a click started on (same page, same rule), the value
// under the pointer becomes the bar walk's new target (x clamped to the bar's ends). False = no bar drag: the move is a move.
template <class Env>
inline bool Drag(State& s, Env& e, float ux, float) {
  if (!s.drag.on || !Up(s, e) || s.obj.load() != s.drag.obj || s.rule.load() != s.drag.rule) return false;
  const Rule& r = s.table[s.drag.rule];
  const uint32_t page = PageOf(r, s.drag.obj);
  int lo = 0, hi = 0;
  const Box bar = ValueBox(e, r, page, Cell{s.drag.col, s.drag.row, true}, kValuePartBar);
  if (!bar.set || !ValueRange(e, r, page, lo, hi)) return true;  // the bar is not drawn this frame: the drag stays the bar's
  const int target = ValueAtX(bar, ux, lo, hi);
  if (target == s.drag.last && Unpack(s.want.load()).valid) return true;  // the same value: the walk goes on as it is
  s.drag.last = target;
  s.click_frame = e.Frame();
  const uint64_t serial = ++s.serial;
  s.value_target = PackValue(target, serial);
  s.want = Pack(Want{true, true, s.drag.aim_col, s.drag.aim_row, e.Scripted(), kValBar}, serial);
  return true;
}
// UI thread: the left button was released (a drag ends).
inline void Release(State& s) { s.drag = {}; }

// UI thread (S114 MOUSECORE): the wheel on the page that has the input: when its row axis scrolls (Shown < Count) and the game moves
// it, `detents` notches are added to the pending UP (-) / DOWN (+) presses (one per fill, Step), and the hover's target is dropped
// (it would walk the cursor back under the pointer). S114 MOUSECORE2: a wheel_pages rule takes it whatever its rows (the notches
// are RIGHT / LEFT page turns); the notches and their source are one CountCell word. False = not this page's: the caller goes on.
template <class Env>
inline bool Wheel(State& s, Env& e, int detents) {
  if (!detents || !Up(s, e)) return false;
  const Rule* rp = InputRule(s);
  if (!rp) return false;
  const Rule& r = *rp;
  const uint32_t obj = s.obj.load();
  if (!r.wheel_pages && !r.wheel_strip &&  // S114 TABS2: a wheel_strip rule takes them too
      (!r.row.cur || AskShown(e, r, obj, false) >= AskCount(e, r, obj, false) || !Moves(e, obj, r.row)))
    return false;
  s.wheel.Add(detents, ArmSrcOf(e), -kWheelMax, kWheelMax);
  s.want = 0;
  return true;
}

// The bits a click presses when its walk arrives: the accept, a value arrow's one LEFT / RIGHT, or (S114 ARROWS) nothing: a select,
// or a Value::choice glyph whose answer the column (+36) already holds.
template <class Env>
inline uint32_t ArrivalBits(Env& e, const Rule& r, uint32_t obj, uint8_t val) {
  if (val == kValSelect) return 0;
  if (r.value.choice && (val == kValLeft || val == kValRight) && Signed(e.Rd(obj + kMCol)) == (val == kValLeft ? 0 : 1)) return 0;
  return val == kValLeft ? DirMask(e, r, obj, 3) : val == kValRight ? DirMask(e, r, obj, 1) : kAccept;
}

// Game thread: a bar click / drag whose walk is on its row: LEFT / RIGHT toward the target value, one per fill, until the value word
// equals it, or passed it (the press direction would turn), or stalls (kValueStall presses with the word unchanged), or the budget
// (the walk's + the range + slack, at most kValueMaxPresses) is spent. A press that left the word unchanged is not counted against
// the budget (kValueStall ends a run of them): the SLIDER overlay spends one pressed fill in eleven restarting its repeat counter,
// since from its 10th step it steps only from the held word (sub_833E9140 +C4..+F4, sub_833E7AE0 +C4..+100 / +32C), so a long walk
// takes about range x 1.1 presses (S114 PLACEBOX review).
template <class Env>
inline StepResult StepValue(State& s, Env& e, const Rule& r, uint32_t obj, uint64_t packed, const Want& w, int walk_budget) {
  StepResult out;
  const uint64_t vt = s.value_target.load();
  if (((vt >> 32) & 0xFFFF) != ((packed >> 32) & 0xFFFF)) return out;  // the UI thread is aiming again: the next fill walks that
  const uint32_t page = PageOf(r, obj);
  int v = 0, lo = 0, hi = 0;
  const bool ok = ValueNow(e, r, page, w.row, v) && ValueRange(e, r, page, lo, hi);
  const int target = int(int32_t(uint32_t(vt)));
  const int dir = !ok ? 0 : target > v ? 1 : target < v ? -1 : 0;
  if (s.val_dir) {
    s.val_stall = v == s.val_last ? s.val_stall + 1 : 0;
    if (s.val_stall && s.presses > 0) --s.presses;
  }
  int budget = walk_budget + (hi - lo) + kPressSlack;
  if (budget > kValueMaxPresses) budget = kValueMaxPresses;
  if (!dir || (s.val_dir && dir != s.val_dir) || s.val_stall >= kValueStall || s.presses >= budget) {
    uint64_t exp = packed;
    if (!s.want.compare_exchange_strong(exp, 0)) return out;  // the UI thread aimed again since the load
    s.presses = 0;
    out.done = true;
    return out;
  }
  s.val_dir = dir, s.val_last = v;
  ++s.presses;
  out.bits = DirMask(e, r, obj, dir > 0 ? 1 : 3);
  return out;
}

// Game thread (S114 MOUSECORE2): the same for a HELD value row (Value::held): LEFT / RIGHT held in the mixin's held word on
// consecutive fills (the page's own repeat counter steps the value: the CAS / Universe attribute pages on the 5th held fill, then
// faster, sub_833F43B8 / sub_828F7DE8; the CAB value page on every held fill that a press also reached, sub_8333EAD8: its rows set
// Rule::held_press), until the value word equals the target,
// or passed it, or stalls (kHeldStall fills unchanged), or the budget is spent. When the repeat's step (the largest change one fill
// made) is larger than what is left, one fill is released (the page's counter restarts at single steps: sub_828F7DE8 +A4..+A8 and
// sub_833F43B8 +A0..+A4 zero it on a fill with neither direction held). An arrow click's target is the value +- 1, fixed at its
// first fill (one unit: until the word changes).
template <class Env>
inline StepResult StepValueHeld(State& s, Env& e, const Rule& r, uint32_t obj, uint64_t packed, const Want& w, int walk_budget) {
  StepResult out;
  const uint32_t page = PageOf(r, obj);
  int v = 0, lo = 0, hi = 0;
  const bool now = ValueNow(e, r, page, w.row, v), range = ValueRange(e, r, page, lo, hi);
  int target = 0;
  bool ok = now;
  if (w.val == kValBar) {
    const uint64_t vt = s.value_target.load();
    if (((vt >> 32) & 0xFFFF) != ((packed >> 32) & 0xFFFF)) return out;  // the UI thread is aiming again: the next fill walks that
    target = int(int32_t(uint32_t(vt)));
    ok = ok && range;
  } else {
    if (s.val_arrow_for != packed) s.val_arrow_for = packed, s.val_arrow = v + (w.val == kValLeft ? -1 : 1);
    target = s.val_arrow;
    if (range) target = target < lo ? lo : target > hi ? hi : target;
  }
  const int dir = !ok ? 0 : target > v ? 1 : target < v ? -1 : 0;
  if (s.val_dir) {
    const int ch = v > s.val_last ? v - s.val_last : s.val_last - v;
    s.val_stall = ch ? 0 : s.val_stall + 1;
    if (ch > s.val_step) s.val_step = ch;
  }
  int budget = walk_budget + ((range ? hi - lo : 0) + 1) * kHeldRepeat + kHeldStall;
  if (budget > kHeldMaxFills) budget = kHeldMaxFills;
  if (!dir || (s.val_dir && dir != s.val_dir) || s.val_stall >= kHeldStall || s.presses >= budget) {
    uint64_t exp = packed;
    if (!s.want.compare_exchange_strong(exp, 0)) return out;  // the UI thread aimed again since the load
    s.presses = 0;
    out.done = true;
    return out;
  }
  s.val_dir = dir, s.val_last = v;
  ++s.presses;
  const int left = target > v ? target - v : v - target;
  // Less than the repeat's largest step left (2 in the CAS / Universe schedule, more if this page showed more) while the page's
  // counter runs: its next step may pass the target, so one fill is released (the counter restarts, and a restarted counter's
  // first step is 1 in every schedule read: the 5th held fill of sub_828F7DE8 / sub_833F43B8, every pressed fill of sub_8333EAD8 /
  // sub_83339D10). A run that began that close is held on to the end. Not only after a step was seen: the 2-steps begin unseen
  // at the 32nd held fill, and a re-aim (a drag, a second click) keeps the counter running.
  const int span = s.val_step > 2 ? s.val_step : 2;
  if (left < span && s.val_run > 0 && !s.val_run_short) {
    s.val_step = 0;
    return out;
  }
  if (s.val_run == 0) s.val_run_short = left < span;
  out.held = DirMask(e, r, obj, dir > 0 ? 1 : 3);
  if (r.held_press) out.bits = out.held;  // S114 CABHELD: the post-move that reads +60 runs only after a press moved an axis
  return out;
}

// S114 TABS2: the bits of a Strip press: kTabLeft / kTabRight = the page's own LEFT / RIGHT of its pad slot (DirMask; the IN-GAME
// MANUAL 9813 turns its page on the pad table's directions, sub_82895E58), any other value the press bits as they are.
template <class Env>
inline uint32_t StripBits(Env& e, const Rule& r, uint32_t obj, uint32_t b) {
  return b == kTabLeft ? DirMask(e, r, obj, 3) : b == kTabRight ? DirMask(e, r, obj, 1) : b;
}

// S114 TABSTRIP: game thread, a pending tab-strip click `a` (State::strip_aim): one press of the page's tab press per turn of its tab
// word, re-read each fill, until the word is the clicked tab (a page that skips an empty tab, 10095's sub_828E3378, needs fewer
// presses than k - cur); after a press it waits up to kStripWait fills for the word to turn (a page whose shown tab follows a
// rebuild: the Streak board's sub_8288BF50). True = this fill is the strip's (out.bits = its press, or nothing while it waits);
// false = the aim is done or dropped (the caller goes on to the wheel / the walk in the same fill).
template <class Env>
inline bool StepStrip(State& s, Env& e, const Rule& r, uint32_t obj, uint32_t a, StepResult& out) {
  const auto drop = [&] {
    uint32_t x = a;
    s.strip_aim.compare_exchange_strong(x, 0);
    s.strip_presses = 0, s.strip_wait = 0;
    return false;
  };
  if (!r.strip.next || !r.strip.word || (e.ScriptBusy() && !(a & kStripScripted))) return drop();
  if (a != s.strip_for) s.strip_for = a, s.strip_presses = 0, s.strip_wait = 0;
  const int k = int(a & 0xFFFF), cur = Signed(e.Rd(PageOf(r, obj) + r.strip.word));
  if (cur == k) return drop();
  if (s.strip_presses > 0 && cur == s.strip_last) {  // the last press has not turned the word yet
    if (++s.strip_wait > kStripWait) return drop();    // and never did: the page took no press
    return true;
  }
  if (s.strip_presses >= r.strip.count + kPressSlack) return drop();  // a tab the page skips (empty), or a count read wrong
  out.bits = StripBits(e, r, obj, r.strip.prev && k < cur ? r.strip.prev : r.strip.next);  // S114 TABS2: kTabLeft / kTabRight
  s.strip_last = cur, s.strip_wait = 0, ++s.strip_presses;
  return true;
}

// Game thread, at the fill of `obj` (after the game's own): the bits to press (0 = not this tick) and, for a held-word rule, the
// bits to hold (StepResult::held, S114 MOUSECORE2).
template <class Env>
inline StepResult StepOnce(State& s, Env& e, uint32_t obj) {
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
  // sub_823BD358 +24), or holds a direction on a held-word page (S114 MOUSECORE2: its held word, cleared at +40): the controller
  // wins and continues from the cursor, the mouse's asks are dropped (only the words read).
  if (e.Rd(obj + kMPressWord) != 0 || PlayerHolds(e, r, obj)) {
    uint64_t exp = packed;
    s.want.compare_exchange_strong(exp, 0);
    s.tabs.compare_exchange_strong(t, 0);
    uint32_t sa = s.strip_aim.load();
    s.strip_aim.compare_exchange_strong(sa, 0);  // only the aim read (an arm since stands, as want / tabs)
    s.wheel.ClearIf(s.wheel.Load());
    s.presses = 0;
    out.done = true;
    return out;
  }
  if (t && (!(t & kTabPending) || (busy && !(t & kTabsScripted)))) {  // only the source bit left, or an OS leftover in a script
    s.tabs.compare_exchange_strong(t, 0);
    t = 0;
  }
  if (t) {  // one press each, one per tick: LB, RB, then the page arrows (S114 MOUSECORE2: a held_walk page holds the arrow's)
    const uint32_t b = (t & kLb) ? kLb : (t & kRb) ? kRb : (t & kLt) ? kLt : (t & kRt) ? kRt : (t & kTabNext) ? kTabNext
                     : (t & kTabLeft) ? kTabLeft : kTabRight;
    const uint32_t left = s.tabs.fetch_and(~b) & ~b;
    // S114 TABSTRIP: kTabNext = the rule's own tab press (Strip::next: any press bits)
    const uint32_t bits = b == kTabLeft    ? DirMask(e, r, obj, 3)
                          : b == kTabRight ? DirMask(e, r, obj, 1)
                          : b == kTabNext  ? StripBits(e, r, obj, r.strip.next)  // S114 TABS2: a kTabLeft / kTabRight Strip::next
                                           : b;
    if (r.held_walk && (b == kTabLeft || b == kTabRight)) out.held = bits;
    if (!out.held || r.held_press) out.bits = bits;  // S114 CABHELD: pressed and held
    out.done = !(left & kTabPending) && !w.valid && !s.wheel.Load().n && !s.strip_aim.load();
    return out;
  }
  // S114 TABSTRIP: a pending tab-strip click, one press per turn of the page's tab word (StepStrip).
  if (const uint32_t a = s.strip_aim.load(); a && StepStrip(s, e, r, obj, a, out)) return out;
  // S114 MOUSECORE: the wheel's pending notches, one UP / DOWN per tick (S114 MOUSECORE2: RIGHT / LEFT on a wheel_pages rule, held
  // on a held_walk one); an OS leftover in a script, or a row axis the game no longer moves, drops them (only the word read).
  if (const mouse_ask::Count wl = s.wheel.Load(); wl.n) {
    if ((busy && !wl.scripted()) || (!r.wheel_pages && !r.wheel_strip && (!r.row.cur || !Moves(e, obj, r.row)))) {
      s.wheel.ClearIf(wl);
    } else if (const int n = s.wheel.SpendOne(); n) {
      // S114 TABS2: a wheel_strip rule presses its own tab presses (Strip::next down, Strip::prev up; StripBits)
      const uint32_t bits = r.wheel_strip ? StripBits(e, r, obj, n > 0 ? r.strip.next : r.strip.prev)
                                          : DirMask(e, r, obj, r.wheel_pages ? (n > 0 ? 1 : 3) : (n > 0 ? 2 : 0));
      if (r.held_walk) out.held = bits;
      if (!r.held_walk || r.held_press) out.bits = bits;  // S114 CABHELD: pressed and held
      out.done = !s.wheel.Load().n && !w.valid;
      return out;
    }
  }
  if (!w.valid) { s.presses = 0; out.done = true; return out; }
  if (busy && !w.scripted) {  // what the OS mouse armed before the script started (src\mouse_script_core.h StepHolds)
    uint64_t exp = packed;
    s.want.compare_exchange_strong(exp, 0);
    s.presses = 0;
    out.done = true;
    return out;
  }
  if (packed != s.last_want) s.presses = 0, s.last_want = packed, s.val_dir = 0, s.val_stall = 0, s.val_step = 0;  // a new aim
  if (w.click) s.click_frame = e.Frame();                          // a click being walked stays live
  bool arrived = false, unreachable = false;
  const uint32_t bits = Next(e, r, obj, w, arrived, unreachable);
  const int walk = (r.row.cur ? AskCount(e, r, obj, false) : 0) + (r.col.cur ? AskCount(e, r, obj, true) : 0);
  int budget = (r.edge_paging ? 2 * walk : walk) + kPressSlack;
  if (r.held_walk) budget *= kHeldRepeat;  // S114 MOUSECORE2: one held step may take several fills (the page's own repeat)
  if (arrived && w.click && r.value.held && ValuePress(w.val)) return StepValueHeld(s, e, r, obj, packed, w, budget);
  if (arrived && w.click && w.val == kValBar) return StepValue(s, e, r, obj, packed, w, budget);
  if (arrived || unreachable || s.presses >= budget) {
    uint64_t exp = packed;
    if (!s.want.compare_exchange_strong(exp, 0)) return out;  // the UI thread aimed again since the load: the next fill walks that
    out.bits = arrived && w.click ? ArrivalBits(e, r, obj, w.val) : 0;
    s.presses = 0;
    out.done = true;
    return out;
  }
  ++s.presses;
  if (r.held_walk) out.held = bits;
  if (!r.held_walk || r.held_press) out.bits = bits;  // S114 CABHELD: pressed and held
  return out;
}

// Game thread, at the fill of `obj`: StepOnce, and the count of consecutive fills whose step held bits (State::val_run, what a
// page's held repeat counts: it restarts on a fill with neither LEFT nor RIGHT held, sub_828F7DE8 +A4..+A8; a walk's UP / DOWN
// hold is counted too, which can only cost one released fill, never a step past the target).
template <class Env>
inline StepResult Step(State& s, Env& e, uint32_t obj) {
  const StepResult out = StepOnce(s, e, obj);
  s.val_run = out.held ? s.val_run + 1 : 0;
  return out;
}

// Game thread (S114 MOUSECORE2): the SDK's step hands its held bits to the same fill's OnFill (src\mouse_mixin_page.h StepFn /
// OnFill): NoteHeld keeps them for (obj, frame), TakeHeld returns them once, for that mixin in that frame only (a fill the mouse
// layer skipped leaves nothing for a later one).
inline void NoteHeld(State& s, uint32_t obj, uint32_t held, uint64_t frame) { s.held_obj = obj, s.held_bits = held, s.held_frame = frame; }
inline uint32_t TakeHeld(State& s, uint32_t obj, uint64_t frame) {
  const uint32_t h = s.held_obj == obj && s.held_frame == frame ? s.held_bits : 0;
  s.held_obj = 0, s.held_bits = 0;
  return h;
}

}  // namespace wwe2k14::mouse_mixin_page_rules
