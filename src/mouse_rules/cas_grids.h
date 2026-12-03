// cas_grids: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_CAS_GRIDS (docs\research\s114\MS_CAS_GRIDS.md): the Create a Superstar list pages the CAS listener (src\mouse_cas.h, list
// class 0x821BB3E8 only) leaves to the stepper, the superstar slot page, and the Create-a-Finisher 16-slot picker.
//   - The CAS list SUBCLASSES (the item page 0x821BBBA0, the template / preset page 0x821BB9B8, the code-built attire tab 0x821BE1B8)
//     share the list's row draw (vtable slot 44 -> sub_833DE120) and its hide pass (slot 46 sub_833DE228): row k's bar is layout
//     element [P+948] + k of the layout [P+656]; the cursor is the mixin's row (P+48 of P+52). So the cell element is read from the page.
//   - The finisher picker (page 0x82004318, layout [P+396]): slot k (k < 16) is element [P+424 + 4k] (its fill sub_82286230).
namespace wwe2k14::mouse_mixin_page_rules::cas_grids {

constexpr uint32_t kListBars = 948;          // [P+948] = the bar element of row 0 (sub_833DE228 +48)
constexpr uint32_t kPickerSlots = 424;       // [P+424 + 4k] = slot k's element (sub_82286230 +40..+74)
constexpr int kPickerSlotCount = 16;         // sub_82286230 +C8

// Row k of a CAS list page = its bar; a page whose bar base is not set yet (0, as the base ctor sub_833DE360 +9C leaves it) has none.
inline int ListBar(Reader rd, const Rule&, uint32_t page, int, int row) {
  const uint32_t base = page ? rd(page + kListBars) : 0;
  return base && row >= 0 ? int(base) + row : -1;
}
// Slot k of the finisher picker = the element its fill named; 0 = none.
inline int PickerSlot(Reader rd, const Rule&, uint32_t page, int, int row) {
  if (!page || row < 0 || row >= kPickerSlotCount) return -1;
  const uint32_t e = rd(page + kPickerSlots + 4u * uint32_t(row));
  return e ? int(e) : -1;
}

inline constexpr Adapter kListBarAdapter{.element = &ListBar};
inline constexpr Adapter kPickerAdapter{.element = &PickerSlot};

// The Superstar Threads CROWD SIGNS page (0x821BDC80): mixin row P+48 of 2, column P+64 of 4 (ctor sub_833D9DA0 +E8..+FC). Row 0 =
// the four sign slots, slot c highlighted on element 932 + c (table 0x821BDB50, its refresh sub_833D9268 +194..+258); row 1 = ACCEPT,
// element 936 (the same table's fifth word; highlighted when P+48 != 0, whatever the column).
constexpr int32_t kSignSlotFirst = 932, kSignAccept = 936, kSignSlots = 4;
inline int SignCell(Reader, const Rule&, uint32_t page, int col, int row) {
  if (!page || col < 0) return -1;
  if (row == 0) return col < kSignSlots ? kSignSlotFirst + col : -1;
  return row == 1 && col == 0 ? kSignAccept : -1;
}
// ACCEPT is one cell over every column: its target column is the cursor's own (no LEFT / RIGHT walk on row 1).
inline int SignTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  return row == 1 ? int(rd(obj + kMCol)) : col;
}
inline constexpr Adapter kSignAdapter{.target = &SignTarget, .element = &SignCell};

// S114 CASTHUMB (docs\research\s114\CASTHUMB.md): the Create a Superstar thumbnail CAROUSELS: the MENU SCREEN POSE page (0x821C0540,
// unit 26124), the logo picker (0x821C1810, 26150), the parts panel (0x821C08D8, 26130) and the body templates page (0x821BF0C8,
// 26082). Each draws FIVE fixed slots of the layout [P+656] (its group 42: slot k's sprite is element 779 + k; slots 0 and 4
// are faded out at rest) and slot k shows item cursor - 2 + k, wrapped by the count (the slot draws sub_833F5F90 /
// sub_8340A258 / sub_833F7E80, sub_833EB0D8): the selected item always sits in the middle slot. One UP / DOWN starts an 8-fill scroll
// (the mixin's slot 24: sub_833F6668 / sub_83408AC8 / sub_833FD358 / sub_833E9F38), none starts while one runs, and the cursor moves
// when it ends. So a press is a scroll, not a cell: a click on slot k walks to item cursor - 2 + k with the page's own presses, one
// per scroll, then presses A. The walk's decisions are here (host-tested); its pointer code is cas_grids_sdk.h (a family hook).
struct ThumbPage {
  uint32_t vt;      // the page's vtable
  uint32_t widget;  // page offset of its 5-slot list widget (class 0x821C377C: cursor +84, count +20); 0 = the mixin row is the cursor
  uint32_t busy;    // page word nonzero while a scroll runs (the step handler starts none then)
  uint32_t busy2;   // a second word that refuses a step (0 = none)
  uint32_t ready;   // page word that must be 0 before the accept (0 = none)
};
inline constexpr ThumbPage kThumbPages[] = {
    {0x821C0540, 960, 976, 0, 0},        // MENU SCREEN POSE: widget [P+960] (sub_833F6930 +16C), scroll P+976 (sub_833F6668 +24..+BC)
    {0x821C1810, 968, 992, 0, 0},        // logo picker: widget [P+968] (sub_83408B98 +170), scroll P+992 (sub_83408AC8 +1C..+B4)
    {0x821C08D8, 948, 1032, 1028, 984},  // parts panel: widget [P+948] (sub_833FADA0 +178), scroll P+1032, colour sub-mode P+1028, A
                                         //   refused while the part is being put on, P+984 (docs\research\s110\CASPICK.md rows 2, 4, 6)
    {0x821BF0C8, 0, 984, 0, 0},          // body templates: cursor / count = the mixin's P+48 / P+52 (sub_833EB0D8), scroll P+984
};
constexpr uint32_t kThumbMixin = 28;                                           // the pages' input mixin (row P+48 of P+52)
constexpr uint32_t kThumbLayout = 656, kThumbRecord = 448, kThumbGroup = 452;  // the layout, the record and group element drawn
constexpr uint32_t kThumbWCur = 84, kThumbWCount = 20;                         // widget: the middle slot's item, the item count
constexpr uint32_t kThumbPRow = 48, kThumbPRows = 52;                          // the page's mixin row and row count
constexpr int32_t kThumbSlotFirst = 779;  // slot k's sprite = element 779 + k (the five slots top to bottom; 781 the middle)
constexpr int kThumbCentre = 2, kThumbShownFirst = 1, kThumbShownLast = 3;  // slots 0 / 4 at alpha 0 at rest (sub_833F6D90 +62C..+650)
constexpr int kThumbMaxItems = 4096;
constexpr int kThumbWaitFills = 180;  // fills a walk waits on one scroll / one put-on before it gives up (a scroll takes 9)

inline const ThumbPage* ThumbPageOf(uint32_t vt) {
  for (const ThumbPage& p : kThumbPages)
    if (p.vt == vt) return &p;
  return nullptr;
}
inline int ThumbCount(Reader rd, const ThumbPage& p, uint32_t page) {
  const uint32_t w = !page ? 0 : p.widget ? rd(page + p.widget) : page;
  if (!w) return 0;
  const int n = int(int32_t(rd(p.widget ? w + kThumbWCount : page + kThumbPRows)));
  return n > 0 && n <= kThumbMaxItems ? n : 0;
}
inline int ThumbCursor(Reader rd, const ThumbPage& p, uint32_t page) {
  const uint32_t w = !page ? 0 : p.widget ? rd(page + p.widget) : page;
  return w ? int(int32_t(rd(p.widget ? w + kThumbWCur : page + kThumbPRow))) : -1;
}
// The item slot k shows: cursor - 2 + k, wrapped by the count (-1 = no items).
inline int ThumbTarget(int cur, int n, int slot) {
  if (n <= 0) return -1;
  const int t = (cur + slot - kThumbCentre) % n;
  return t < 0 ? t + n : t;
}
// DOWN (the next item) or UP toward t: the short way when the mixin wraps, else straight.
inline bool ThumbDown(int cur, int t, int n, bool wraps) {
  if (!wraps || n <= 0) return t > cur;
  const int down = ((t - cur) % n + n) % n;
  return down <= n - down;
}
// The scroll running now: +1 (a DOWN started it: the next item), -1 (UP), 0 (none). Each carousel's slot 24 stores 1 for DOWN and 2
// for UP in its scroll word (sub_833F6668 / sub_83408AC8 / sub_833FD358 via sub_833FC168 / sub_833E9F38) and the scroll moves the
// cursor one item that way: a widget page's cursor when the scroll ends (its commit calls widget vslot 5 / 6: sub_833F7870,
// sub_8340A188, sub_833FE7E8); the body templates page's cursor, the mixin row, at the press (the generic move sub_823BC968 runs
// before slot 24), while its slots are refilled only when the scroll ends (sub_833EB358 calls the slot fill sub_833EB0D8).
inline int ThumbScrollStep(Reader rd, const ThumbPage& p, uint32_t page) {
  const uint32_t s = page ? rd(page + p.busy) : 0;
  return s == 1 ? 1 : s == 2 ? -1 : 0;
}
// A click on slot k aims at the item the slot SHOWS: cursor - 2 + k of the cursor the slots were filled from (while a scroll runs
// the templates page's cursor is already one item past its slots). -1 = none.
inline int ThumbClickTarget(Reader rd, const ThumbPage& p, uint32_t page, int slot) {
  const int n = ThumbCount(rd, p, page), cur = ThumbCursor(rd, p, page);
  if (n <= 0 || cur < 0 || cur >= n) return -1;
  return ThumbTarget(cur, n, slot - (p.widget ? 0 : ThumbScrollStep(rd, p, page)));
}
// A wheel walk of `detents` notches (+ = the next item) counts from `base`, the target of a walk of ours still running, or (base -1)
// from the item the cursor LANDS on when the running scroll ends (a widget page's cursor moves only then). -1 = none.
inline int ThumbWheelTarget(Reader rd, const ThumbPage& p, uint32_t page, int base, int detents) {
  const int n = ThumbCount(rd, p, page), cur = ThumbCursor(rd, p, page);
  if (n <= 0 || cur < 0 || cur >= n) return -1;
  const int from = base >= 0 && base < n ? base : ThumbTarget(cur, n, kThumbCentre + (p.widget ? ThumbScrollStep(rd, p, page) : 0));
  return ThumbTarget(from, n, kThumbCentre + detents % n);
}

// One click / wheel walk (game thread).
struct ThumbWalk {
  uint32_t mixin = 0;
  int target = -1;
  bool accept = false;  // press A on arrival (a click; a wheel walk does not)
  int presses = 0, waited = 0;
};
// One fill of the walk on `mixin`, after the game's fill: the bits to press now (0 = wait); done = the walk is over. The player's own
// press wins; a target past the count (the list changed), a scroll or a put-on that does not end, or more presses than the count
// allows (the game refused them), end it with nothing pressed.
inline uint32_t ThumbStepBits(Reader rd, uint32_t mixin, ThumbWalk& w, bool& done) {
  done = true;
  const uint32_t page = mixin > kThumbMixin && mixin == w.mixin ? mixin - kThumbMixin : 0;
  const ThumbPage* p = page ? ThumbPageOf(rd(page)) : nullptr;
  if (!p || rd(mixin + kMPressWord) != 0) return 0;
  const int n = ThumbCount(rd, *p, page), cur = ThumbCursor(rd, *p, page);
  if (n <= 0 || cur < 0 || cur >= n || w.target < 0 || w.target >= n) return 0;
  const bool busy = rd(page + p->busy) != 0 || (p->busy2 && rd(page + p->busy2) != 0);
  if (busy || (cur == w.target && w.accept && p->ready && rd(page + p->ready) != 0)) {
    done = ++w.waited > kThumbWaitFills;
    return 0;
  }
  w.waited = 0;
  if (cur == w.target) return w.accept ? kAccept : 0;
  if (++w.presses > n + kPressSlack) return 0;
  done = false;
  const bool down = ThumbDown(cur, w.target, n, rd(mixin + kMRowWrap) != 0);
  const uint32_t slot = rd(mixin + kMPadSlot);  // the d-pad masks of the mixin's pad table row (DirMask's)
  return slot < kPadSlots ? rd(kPadTable + kPadRowBytes * slot + (down ? 8u : 0u)) : (down ? kDown : kUp);
}
// (The UI thread's aim for the walk is a mouse_ask word in cas_grids_sdk.h g_aim: S114 ARMSERIAL.)

// S114 CASTHUMB: the CHARACTER DATA page (0x821BFBD8, unit 26102): 13 rows, the cursor the mixin row P+48. Its per-frame pass (vtable
// slot 46, sub_833EED60) colours row k's question text, element [0x821BFA94 + 4k] = 2335 + k for k < 12; row 12 is drawn as 2366
// while another row is selected and as 2348 (entry 12 of the highlight table 0x821BFA60, hidden otherwise) while it is.
constexpr int32_t kCharLabelFirst = 2335, kCharLastIdle = 2366, kCharLastLit = 2348;
constexpr int kCharLastRow = 12;
inline int CharDataCell(Reader rd, const Rule&, uint32_t page, int, int row) {
  if (!page || row < 0 || row > kCharLastRow) return -1;
  if (row < kCharLastRow) return kCharLabelFirst + row;
  return int(int32_t(rd(page + kThumbPRow))) == kCharLastRow ? kCharLastLit : kCharLastIdle;
}
// S114 ARROWS (CASMISC): rows 8 and 11 are the page's yes / no rows: on them the mixin's post-move turns on a two-value column (count
// 2, wrap; the column = the stored answer mixin + 1844 / + 1848, stored back on LEFT / RIGHT: sub_833F0F50 +80..+198, +1A8..+2E0).
// Their glyphs check|_01 / _02 (2375 / 2376, row 8) and check|_03 / _04 (2377 / 2378, row 11), at x 668 / 820 beside the two
// answers (sub_833EED60 +CC..+144, +1D0..+21C), are the row's arrows; Value::choice: a click on the answer the column holds presses
// nothing.
constexpr int kCharChoiceRowA = 8, kCharChoiceRowB = 11;
constexpr int32_t kCharChoiceA = 2375, kCharChoiceB = 2377;
inline int CharDataArrow(Reader, const Rule&, uint32_t, int, int row, int part) {
  if (part == kValuePartBar || (row != kCharChoiceRowA && row != kCharChoiceRowB)) return -1;
  return (row == kCharChoiceRowA ? kCharChoiceA : kCharChoiceB) + (part == kValuePartRight ? 1 : 0);
}
inline constexpr Adapter kCharDataAdapter{.element = &CharDataCell, .value_element = &CharDataArrow};

}  // namespace wwe2k14::mouse_mixin_page_rules::cas_grids
