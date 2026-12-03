// story_e: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
// S114 STORYEDIT1 (docs\research\s114\STORYEDIT1.md): Create-a-Story match editing, the 12267 match page (object vtable 0x8205B7C8,
// built by sub_82A6E5E8) and its list object 0x8205B668 at O + 592.
// - The page's own 8-row list on the mixin at O + 28 (row O + 48 of O + 52 = 8, set by its slot 4 sub_82A6D420), shown while the page
//   state [O + 408] is 0 (its update sub_82A6E778 hands the input to the sub-pages at O + 592 / O + 1120 in states 1 / 2). Its row draw
//   sub_82A6D610 lays row k on child base + k of the record [O + 288], which its slot-31 draw sub_82A6E000 writes each frame from the
//   story byte [sub_82A3F100() + 648]: 255 -> record 272 with base 10, else record 273 with base 11 (the row draw reads the same byte:
//   0x82A6D67C..0x82A6D688; the record: 0x82A6E018..0x82A6E028). So the base follows the record key.
// - The list object P (mixin at P + 28, its rows word stays 1): its cursor is NOT the mixin row but the scroller sub-object at P + 412
//   (cursor P + 416, scroll P + 420, shown P + 424, total P + 428; reset by sub_82A6D090), stepped by +-1 per UP / DOWN in the mixin's
//   post-move sub_82A6CCE0 (sub_82A1A420). Its draw sub_82A6CE48 lays row k (k < 13, k < min(shown, total), scroll + k < total) on
//   child 19 / 20 + k of record [P + 288] (272 / 273, written by its slot-31 draw sub_82A6DBD8 from the same byte) and highlights the
//   row k == [P + 416]. Input while [P + 408] == 0 (sub_82A6DCF8 state 0 turns the mixin on).
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "ppc_stack_run.h"  // the grid's tables, decoded from the player's image at run time (S114 PARTGRID review, rule 1)
#include "story_groups.h"   // Layout / RecordAt: the story record walk (sub_823BF640)

namespace wwe2k14::mouse_rules_story_e {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;
namespace sg = ::wwe2k14::mouse_rules_story_groups;
namespace ppc = ::wwe2k14::ppc_stack_run;

constexpr uint32_t kMatchState = 408;                         // the page state: 0 = this list has the input (both classes)
constexpr int32_t kMatchRecordA = 272, kMatchRecordB = 273;   // [page+288] (sub_82A6E000 / sub_82A6DBD8 +18..+28)
constexpr int32_t kMatchFirstA = 10, kMatchFirstB = 11;       // the page list's first child (sub_82A6D610 +6C..+7C)
constexpr int kMatchRows = 8;                                 // sub_82A6D610 loop k < 8 (+214); sub_82A6D420 rows = 8
constexpr int32_t kSubFirstA = 19, kSubFirstB = 20;           // the list object's first child (sub_82A6CE48 +C0..+D4)
constexpr uint32_t kSubCursor = 416, kSubScroll = 420, kSubShown = 424, kSubTotal = 428;  // the scroller at P+412 (sub_82A6D090)
constexpr int kSubRowsMax = 13;                               // sub_82A6CE48 loop k < 13 (+88)

// The element INDEX of child c of record node `node` of layout X (sub_82A1A2E8: (child pointer - element 0) / 192; the bound
// c < [node+76] is ours, as the core's GroupChildIndex); -1 = none.
inline int32_t RecordChild(mr::Reader rd, uint32_t X, uint32_t node, int32_t c) {
  if (!X || !node || c < 0 || c >= sg::S(rd(node + mr::kNodeChildCount))) return -1;
  const uint32_t kids = rd(node + mr::kNodeChildren), arr = rd(X + mr::kLayElems);
  if (!kids || !arr) return -1;
  const uint32_t p = kids + mr::kLayElemStride * uint32_t(c);
  if (p < arr || (p - arr) % mr::kLayElemStride) return -1;
  const uint32_t i = (p - arr) / mr::kLayElemStride;
  return i < rd(X + mr::kLayElemCount) ? int32_t(i) : -1;
}
// Child (firstA for record 272, firstB for 273) + row of record [page+288]; -1 = another key, no record, no layout.
inline int RecordRow(mr::Reader rd, uint32_t page, int row, int32_t firstA, int32_t firstB) {
  if (!page || row < 0) return -1;
  const int32_t key = sg::S(rd(page + sg::kRecordKey));
  const int32_t first = key == kMatchRecordA ? firstA : key == kMatchRecordB ? firstB : -1;
  if (first < 0) return -1;
  const uint32_t X = sg::Layout(rd, page);
  return RecordChild(rd, X, sg::RecordAt(rd, X, key), first + row);
}

// 12267 match page list: row k (k < 8) = child 10 / 11 + k of record [O+288].
inline int MatchListElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  return row < kMatchRows ? RecordRow(rd, page, row, kMatchFirstA, kMatchFirstB) : -1;
}
inline constexpr mr::Adapter kMatchList{.element = &MatchListElement};

// 12267 list object (0x8205B668): the rows shown = min(shown, total, 13, total - scroll) (sub_82A6CE48 +60..+A0).
inline int SubListRows(mr::Reader rd, uint32_t page) {
  if (!page) return 0;
  const int32_t shown = sg::S(rd(page + kSubShown)), total = sg::S(rd(page + kSubTotal)), scroll = sg::S(rd(page + kSubScroll));
  int32_t n = shown < total ? shown : total;
  if (n > kSubRowsMax) n = kSubRowsMax;
  if (n > total - scroll) n = total - scroll;
  return n > 0 ? int(n) : 0;
}
inline int SubListCursor(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool col) {
  return col || obj < r.page_off ? 0 : int(sg::S(rd(obj - r.page_off + kSubCursor)));
}
inline int SubListCount(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool col) {
  return col || obj < r.page_off ? 0 : SubListRows(rd, obj - r.page_off);
}
inline int SubListElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  return row < SubListRows(rd, page) ? RecordRow(rd, page, row, kSubFirstA, kSubFirstB) : -1;
}
inline constexpr mr::Adapter kSubList{.cursor = &SubListCursor, .count = &SubListCount, .element = &SubListElement};

// ---- S114 PARTGRID (docs\research\s114\PARTGRID.md): the 12262 participant grid, object vtable 0x8205ACB8 (ctor sub_82A5E540), its mixin
// 0x8205ABE0 at O + 28 kept at 1 row x 1 column with wrap (ctor +190..+1AC), so every d-pad press reaches its post-move, slot 24 sub_82A5D2D8.
// - The cursor is the slot word [O + 1148] (0..7), stored only through sub_82A59E98; the page word [O + 1152] stays 0 outside the Rumble types
//   (sub_82A59E98 / sub_82A5D2D8 +2CC..+2FC store a page >= 1 only for 20..23). sub_82A5D2D8 moves it through a per-layout table that
//   sub_82A5A348 writes into its own stack frame on every call (`q stacktables sub_82A5A348`): 11 records of 212 bytes, picked by word +0 ==
//   the match type's grid key [[0x836F2C1C] + 88 t + 52] (sub_822BB808 + the loop +B30..+B54). A record: the key, the child of record
//   [O + 288] (274, sub_82A5B578 +64) holding the cells, the button child, the vs child, the vs hidden word; then 8 slots of {cell child,
//   side, up, down, left, right}: UP takes the slot's word +8, DOWN +12, LEFT +16, RIGHT +20 (sub_82A5D2D8 +11C..+238, +2C4, +334, +350;
//   the pad table 0x8200F510 row order up / right / down / left), stored only when it is 0..7. Slots 6 / 7 are [O + 400] / [O + 404]
//   (ctor +40 / +44: 6 / 7), the button.
// - The match type t (sub_82A5A348 +30..+60): the story record's u16 type T (story_groups ExpressionGroup's record chain, +0), mapped by
//   sub_82A5A040 (0..2 -> 0, 3 / 5 / 6 -> 3, 43..45 -> 43, 83 / 104 / 105 -> 83, the rest as they are) or, when the page state [O + 408]
//   is 0 and sub_822CF028(record + 700) holds, by sub_82A59F68 (the same sets -> 2, 6, 45, 105); a Rumble [O + 420] (20..23) is kept.
// - The cells (sub_82A61AF8 +BC..+110, sub_82A602D0 +6C..+1C0): R = the record of child H1 of record [O + 288]; slot k < 6 = the frame
//   (child 0) of whichever of the three sets (children 0..2, the element's hidden word +144 == 0) of the record of cell child e0 of R is
//   shown; slots 6 / 7 = the one button child H2 of R (sub_82A61AF8 +178, +2B0 highlight it for both), so a click there aims at the
//   nearer of the two (both accept the same way: sub_82A5FEF8 +54..+74).
// - Not served: the Rumble types 20..23 (one record, sub_82A5A348 +94..+190, and page turns in the post-move): no cells there.
constexpr uint32_t kGridCursor = 1148, kGridState = 408, kGridType = 420, kGridButtonA = 400, kGridButtonB = 404;
constexpr uint32_t kTypeTable = 0x836F2C1C, kTypeStride = 88, kTypeGridKey = 52;  // sub_822BB808; the key word sub_82A5A348 +B34
constexpr uint32_t kStoryRecType = 8, kStoryRecRules = 8 + 700;  // the record's u16 type and the bytes sub_822CF028 reads (+8: sub_83216400)
constexpr uint32_t kElemHidden = 144;  // an element's hidden word (1 = not drawn: sub_82A61AF8 +54..+F8, sub_82A602D0 +B0..+1C0)
constexpr int kGridSlots = 8, kGridCells = 6, kGridSets = 3, kGridTypes = 119;

// The tables are READ FROM THE PLAYER'S IMAGE at first use (S114 PARTGRID review; rule 1: the game's table never sits in our source):
// ppc_stack_run.h decodes the li / stw run of sub_82A5A348 from its entry (r3 = the object) to its key lookup call `bl sub_822BB808`
// (+B30). The pick loop right after that call gives the shape, checked word by word first (GridShape): +B34 `lwz rX,52(r3)` (the type
// record's key word), +B38 `addi rP,r1,BASE` (the records' base), +B3C `lwz rK,0(rP)` (the key at word +0), +B4C `addi rP,rP,212`,
// +B50 `cmplwi cr6,rC,11`. Another shape, a run the decoder cannot read whole, or a record whose key / cells child / button child / cell
// words are not constants gives no tables, so the grid has no cells (fail closed). Words the game loads from the page ([O + 400] /
// [O + 404], the button slots) stay page fields, read when used, as the game reads them each time it builds the table.
constexpr uint32_t kGridFn = 0x82A5A348, kGridLookupCall = 0x82A5AE78, kGridLookup = 0x822BB808;
constexpr int kGridRecords = 11, kGridRecordWords = 53, kGridHead = 5, kGridSlotWords = 6;
constexpr uint32_t kGridStride = 4u * kGridRecordWords;  // 212 bytes
struct GridTable {
  ppc::Word w[kGridRecordWords];  // the key, the cells child H1, the button child H2, the vs child, the vs hidden word; 8 slots
  int32_t key() const { return w[0].v; }
  int32_t cells_child() const { return w[1].v; }
  int32_t button_child() const { return w[2].v; }
  // Slot k's word i: 0 cell child, 1 side, 2 up, 3 down, 4 left, 5 right.
  const ppc::Word& slot(int k, int i) const { return w[kGridHead + kGridSlotWords * k + i]; }
};
// The pick loop's shape (above): the records' base sp+N, or -1.
inline int32_t GridShape(mr::Reader rd) {
  const uint32_t call = rd(kGridLookupCall), key = rd(kGridLookupCall + 4), base = rd(kGridLookupCall + 8),
                 load = rd(kGridLookupCall + 12), step = rd(kGridLookupCall + 28), bound = rd(kGridLookupCall + 32);
  const uint32_t ptr = (base >> 21) & 31u;
  const bool ok = call == (0x48000001u | ((kGridLookup - kGridLookupCall) & 0x03FFFFFCu)) && (key >> 26) == 32 &&
                  ((key >> 16) & 31u) == 3 && (key & 0xFFFFu) == kTypeGridKey && (base >> 26) == 14 && ((base >> 16) & 31u) == 1 &&
                  (load >> 26) == 32 && ((load >> 16) & 31u) == ptr && (load & 0xFFFFu) == 0 &&
                  step == ((14u << 26) | (ptr << 21) | (ptr << 16) | kGridStride) && (bound >> 26) == 10 &&
                  (bound & 0xFFFFu) == uint32_t(kGridRecords);
  return ok ? int32_t(int16_t(uint16_t(base & 0xFFFFu))) : -1;
}
inline bool ReadGridTables(mr::Reader rd, GridTable* t) {
  const int32_t base = GridShape(rd);
  if (base < 0) return false;
  ppc::Word w[kGridRecords * kGridRecordWords];
  if (!ppc::Decode(rd, kGridFn, kGridLookupCall, base, kGridRecords * kGridRecordWords, w)) return false;
  for (int k = 0; k < kGridRecords; ++k) {
    for (int i = 0; i < kGridRecordWords; ++i) t[k].w[i] = w[k * kGridRecordWords + i];
    if (t[k].w[0].field || t[k].w[1].field || t[k].w[2].field) return false;
    for (int s = 0; s < kGridSlots; ++s)
      if (t[k].slot(s, 0).field) return false;
  }
  return true;
}
struct GridCache {
  std::mutex m;
  std::atomic<int> state{0};  // 0 = not read yet, 1 = read, 2 = the image does not hold the expected run (no cells)
  GridTable t[kGridRecords];
};
inline GridCache& GridCacheOf() {
  static GridCache c;
  return c;
}
// The 11 records, read once (the image's code does not change; either thread may be first); nullptr = not readable (fail closed).
inline const GridTable* GridTables(mr::Reader rd) {
  GridCache& c = GridCacheOf();
  int s = c.state.load(std::memory_order_acquire);
  if (s == 0) {
    std::lock_guard<std::mutex> lock(c.m);
    s = c.state.load(std::memory_order_relaxed);
    if (s == 0) {
      s = ReadGridTables(rd, c.t) ? 1 : 2;
      c.state.store(s, std::memory_order_release);
    }
  }
  return s == 1 ? c.t : nullptr;
}
// Host unit only (a new planted image): the next GridTables reads again.
inline void ForgetGridTables() { GridCacheOf().state.store(0, std::memory_order_release); }

// The story's current match record (the chain story_groups ExpressionGroup reads: sub_82A266C0, sub_82A27008, sub_82A271F0), before the +8
// of sub_83216400; 0 = none.
inline uint32_t StoryMatchRecord(mr::Reader rd) {
  const uint32_t root = rd(sg::kStoryRoot), s = root ? rd(root + sg::kStoryData) : 0;
  if (!s) return 0;
  const uint32_t link = sg::U16(rd, s + sg::kStoryLink);
  if (link == 0xFFFFu) return 0;
  return s + sg::kStoryRecs + sg::kStoryRecStride * sg::U16(rd, s + sg::kStoryLinks + sg::kStoryLinkStride * link);
}
inline bool IsRumble(int32_t t) { return t >= 20 && t <= 23; }  // sub_822BA578
// sub_82A5A040 (variant false) / sub_82A59F68 (variant true) below their Rumble test.
inline int32_t GridTypeOf(int32_t T, bool variant) {
  if (T >= 0 && T <= 2) return variant ? 2 : 0;
  if (T == 3 || T == 5 || T == 6) return variant ? 6 : 3;
  if (T >= 43 && T <= 45) return variant ? 45 : 43;
  if (T == 83 || T == 104 || T == 105) return variant ? 105 : 83;
  return T;
}
// sub_822CF028(p): true when p is 0, or its byte +0 is 0 and bytes +10, +6 and +17 are not 1.
inline bool RulesPlain(mr::Reader rd, uint32_t p) {
  return !p || (sg::U8(rd, p) == 0 && sg::U8(rd, p + 10) != 1 && sg::U8(rd, p + 6) != 1 && sg::U8(rd, p + 17) != 1);
}
// The grid table of page O as sub_82A5A348 picks it; nullptr = none (no record, a type outside 0..118, a Rumble type, no record of that key:
// the game's own table search fails too and its post-move then moves nothing).
inline const GridTable* GridOf(mr::Reader rd, uint32_t page) {
  const uint32_t rec = page ? StoryMatchRecord(rd) : 0;
  if (!rec) return nullptr;
  const int32_t T = int32_t(sg::U16(rd, rec + kStoryRecType)), held = sg::S(rd(page + kGridType));
  if (T < 0 || T >= kGridTypes) return nullptr;
  const bool variant = rd(page + kGridState) == 0 && RulesPlain(rd, rec + kStoryRecRules);
  const int32_t t = IsRumble(held) ? held : GridTypeOf(T, variant);
  const uint32_t types = rd(kTypeTable);
  if (IsRumble(t) || t < 0 || t >= kGridTypes || !types) return nullptr;
  const int32_t key = sg::S(rd(types + kTypeStride * uint32_t(t) + kTypeGridKey));
  const GridTable* all = GridTables(rd);
  for (int k = 0; all && k < kGridRecords; ++k)
    if (all[k].key() == key) return &all[k];
  return nullptr;
}
// A table word as the game stores it: a constant, or the page's word it loaded (the button slots [O + 400] / [O + 404]).
inline int SlotValue(mr::Reader rd, uint32_t page, const ppc::Word& w) { return w.field ? sg::S(rd(page + w.field)) : w.v; }
inline int GridCursor(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool col) {
  return col || obj < r.page_off ? 0 : sg::S(rd(obj - r.page_off + kGridCursor));
}
inline int GridCount(mr::Reader rd, const mr::Rule& r, uint32_t obj, bool col) {
  return col || obj < r.page_off || !GridOf(rd, obj - r.page_off) ? 0 : kGridSlots;
}
// Adapter::nav: dir 0 up, 1 right, 2 down, 3 left -> the slot word +8 / +20 / +12 / +16 (sub_82A5D2D8); -1 = not a slot 0..7.
inline int GridNav(mr::Reader rd, const mr::Rule& r, uint32_t obj, int row, int dir) {
  if (obj < r.page_off || row < 0 || row >= kGridSlots || dir < 0 || dir > 3) return -1;
  const uint32_t page = obj - r.page_off;
  const GridTable* g = GridOf(rd, page);
  if (!g) return -1;
  const int t = SlotValue(rd, page, g->slot(row, dir == 0 ? 2 : dir == 1 ? 5 : dir == 2 ? 3 : 4));
  return t >= 0 && t < kGridSlots ? t : -1;
}
// Presses from slot `from` to slot `to` through GridNav (breadth first), -1 = no path.
inline int GridSteps(mr::Reader rd, const mr::Rule& r, uint32_t obj, int from, int to) {
  if (from < 0 || from >= kGridSlots || to < 0 || to >= kGridSlots) return -1;
  int dist[kGridSlots], queue[kGridSlots], head = 0, tail = 0;
  for (int& d : dist) d = -1;
  dist[from] = 0, queue[tail++] = from;
  while (head < tail) {
    const int at = queue[head++];
    if (at == to) return dist[at];
    for (int d = 0; d < 4; ++d) {
      const int n = GridNav(rd, r, obj, at, d);
      if (n >= 0 && dist[n] < 0) dist[n] = dist[at] + 1, queue[tail++] = n;
    }
  }
  return -1;
}
inline bool IsButtonSlot(mr::Reader rd, uint32_t page, int row) {
  return row == sg::S(rd(page + kGridButtonA)) || row == sg::S(rd(page + kGridButtonB));
}
// Adapter::target: a button slot (6 / 7 share one element) aims at the nearer of the two; every other slot is itself.
inline int GridTarget(mr::Reader rd, const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  if (obj < r.page_off || !IsButtonSlot(rd, obj - r.page_off, row)) return row;
  const uint32_t page = obj - r.page_off;
  const int cur = GridCursor(rd, r, obj, false), a = sg::S(rd(page + kGridButtonA)), b = sg::S(rd(page + kGridButtonB));
  const int da = GridSteps(rd, r, obj, cur, a), db = GridSteps(rd, r, obj, cur, b);
  return da < 0 ? (db < 0 ? row : b) : db < 0 ? a : db < da ? b : a;
}
// The record node of child c of record node `node` (sub_82A1A2E8 + sub_82A1BB48 + sub_823BF640); 0 = none.
inline uint32_t ChildNode(mr::Reader rd, uint32_t X, uint32_t node, int32_t c) {
  const int32_t key = node ? sg::NodeKey(rd, X, sg::ChildRecord(rd, node, c)) : -1;
  return key >= 0 ? sg::RecordAt(rd, X, key) : 0;
}
// Adapter::element: slot k < 6 = the frame of its cell's shown set, a button slot = the button child; -1 = none (an empty slot of this layout).
inline int GridElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  const GridTable* g = row >= 0 && row < kGridSlots ? GridOf(rd, page) : nullptr;
  const uint32_t X = g ? sg::Layout(rd, page) : 0;
  const uint32_t top = X ? sg::RecordAt(rd, X, sg::S(rd(page + sg::kRecordKey))) : 0;
  const uint32_t R = ChildNode(rd, X, top, g ? g->cells_child() : -1);
  if (!R) return -1;
  if (IsButtonSlot(rd, page, row)) return RecordChild(rd, X, R, g->button_child());
  const int32_t c = g->slot(row, 0).v;
  const uint32_t cell = row < kGridCells && c >= 0 ? ChildNode(rd, X, R, c) : 0;
  for (int k = 0; cell && k < kGridSets; ++k) {
    const uint32_t p = sg::ElemPtr(rd, X, RecordChild(rd, X, cell, k));
    if (p && rd(p + kElemHidden) == 0) return RecordChild(rd, X, ChildNode(rd, X, cell, k), 0);
  }
  return -1;
}
inline constexpr mr::Adapter kPartGrid{
    .cursor = &GridCursor, .count = &GridCount, .target = &GridTarget, .element = &GridElement, .nav = &GridNav};

// ---- S114 PARTGRID: the participant's HEALTH pop-up (object vtable 0x8205AE18, mixin 0x8205AD40 at O + 28), built by sub_82A5E850 (its
// ctor sub_82A5E490 -> sub_82A5DE70) when the grid opens a slot: 4 rows (head, body, arms, legs: [O + 52] = 4, wrap) whose values are the
// bytes [O + 416 + k] (0..100, copied from the story record +12..+15). The mixin's COLUMN is the value: 101 columns, no wrap, on
// (sub_82A5DE70 +B0..+D8; sub_82A5DD48 re-arms it from the row's byte on UP / DOWN), so the shared move steps it by one per LEFT / RIGHT
// and the post-move sub_82A5DD48 writes it back to [O + 416 + row]. Its draw sub_82A5CE28 lays row k on the sets of record N = the record
// of element 3057 (health_Set, record 196 in layout slot 9): child 4 + k (drawn always) and child 8 + k (the cursor row's highlight,
// hidden otherwise), each with the track scrolltex|_C (child 1) and the gauge (child 3, x scale = value / 100). A row's cell and its
// value bar are the always-drawn set's track: child 1 of the record of child 4 + k of N.
constexpr int32_t kHealthSet = 3057;      // sub_82A5DF60 +34: sub_82A1BB48(O, 3057)
constexpr int32_t kHealthRowSet = 4;      // sub_82A5CE28 +A8: child r24 (4..7)
constexpr int32_t kHealthTrack = 1;       // the set's scrolltex|_C (q layout 9 --el 3057 --children)
constexpr int kHealthRows = 4;            // sub_82A5DE70 +8C, sub_82A5CE28 +3B8
constexpr uint32_t kHealthValue = 416;    // [O + 416 + k] (sub_82A5DE70 +28..+4C, sub_82A5DD48 +108)
inline int HealthElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (row < 0 || row >= kHealthRows) return -1;
  const uint32_t X = sg::Layout(rd, page), e = sg::ElemPtr(rd, X, kHealthSet);
  const int32_t key = e ? sg::NodeKey(rd, X, rd(e + sg::kElemRecord)) : -1;
  const uint32_t N = key >= 0 ? sg::RecordAt(rd, X, key) : 0;
  return RecordChild(rd, X, ChildNode(rd, X, N, kHealthRowSet + row), kHealthTrack);
}
// S114 ARROWS (merged in): value_element names a part (mr::kValuePartBar / Left / Right); the pop-up has the bar only.
inline int HealthValueElement(mr::Reader rd, const mr::Rule& r, uint32_t page, int col, int row, int part) {
  return part == mr::kValuePartBar ? HealthElement(rd, r, page, col, row) : -1;
}
inline constexpr mr::Adapter kHealth{.element = &HealthElement, .value_element = &HealthValueElement};

}  // namespace wwe2k14::mouse_rules_story_e
