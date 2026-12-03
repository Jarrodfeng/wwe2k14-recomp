// pickers: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

#include <cstdint>

// S114 PICKERS (docs\research\s114\PICKERS.md). Offsets are from the MIXIN (obj = page + 28) unless named page.
namespace wwe2k14::mouse_rules_pickers {
namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// ---- The Superstar Threads catalogue grid (unit 26051, page vt 0x821BD748, mixin vt 0x821BD670; post-move sub_833D7170, cell draw
// sub_833D6D18). Mixin row 0 is the page row (LEFT / RIGHT turn the page there); rows 1..2 are the grid, 6 columns on a catalogue
// page: item = 12 x page + 6 x (row - 1) + col, its id the u16 [[M+924] + 2 item], empty when item >= the count [M+920] or the id is
// 0xFFFF. The page word is M+908; pages past ([M+920] - 1) / 12 are the fixed-sign pages (another geometry: refused here).
// The game's own presses move the cursor; the post-move turns the page on a RIGHT onto an empty cell (+3E0..+460) and on a column
// wrap (+1E8 / +374), and sends an UP / DOWN that lands on an empty cell to another row or to the page row (+650..+81C). So a target
// is aimed only when every cell the walk crosses (row first, then the column, never over the wrap) and the target itself hold a sign:
// then each press moves exactly one cell and no press turns the page. Anything else is refused (no walk, no press).
constexpr uint32_t kCatRow = 20, kCatCol = 36, kCatPage = 908, kCatCount = 920, kCatIds = 924;
constexpr int kCatCols = 6, kCatGridRows = 2, kCatPerPage = 12;
constexpr int kCatFirst = 966;  // the slot element table 0x821BD5D8 = 966..977 (q words): slot k = 966 + k

inline int CatLastPage(mr::Reader rd, uint32_t m) {
  const int n = int(int32_t(rd(m + kCatCount)));
  return n <= 0 ? -1 : (n - 1) / kCatPerPage;
}
// Whether grid cell (col, row), row 1..2, of the page on screen holds a sign.
inline bool CatFilled(mr::Reader rd, uint32_t m, int col, int row) {
  if (row < 1 || row > kCatGridRows || col < 0 || col >= kCatCols) return false;
  const int page = int(int32_t(rd(m + kCatPage))), n = int(int32_t(rd(m + kCatCount)));
  const int item = kCatPerPage * page + kCatCols * (row - 1) + col;
  if (page < 0 || item < 0 || item >= n) return false;
  const uint32_t ids = rd(m + kCatIds);
  if (!ids) return false;
  const uint32_t a = ids + 2u * uint32_t(item), w = rd(a & ~3u);
  const uint32_t id = (a & 2u) ? (w & 0xFFFFu) : (w >> 16);
  return id != 0xFFFFu;
}
inline int CatTarget(mr::Reader rd, const mr::Rule&, uint32_t m, int col, int row, bool col_axis) {
  const int page = int(int32_t(rd(m + kCatPage)));
  if (page < 0 || page > CatLastPage(rd, m) || !CatFilled(rd, m, col, row)) return -1;
  const int r0 = int(int32_t(rd(m + kCatRow))), c0 = int(int32_t(rd(m + kCatCol)));
  if (r0 < 0 || r0 > kCatGridRows || c0 < 0 || c0 >= kCatCols) return -1;
  // The row leg, in column c0: every row it lands on (row 0 is never landed on: targets are rows 1..2).
  for (int r = r0; r != row;) {
    r += row > r ? 1 : -1;
    if (!CatFilled(rd, m, c0, r)) return -1;
  }
  // The column leg, in the target row.
  for (int c = c0; c != col;) {
    c += col > c ? 1 : -1;
    if (!CatFilled(rd, m, c, row)) return -1;
  }
  return col_axis ? col : row;
}
inline int CatElement(mr::Reader, const mr::Rule&, uint32_t, int col, int row) {
  if (row < 1 || row > kCatGridRows || col < 0 || col >= kCatCols) return -1;
  return kCatFirst + kCatCols * (row - 1) + col;
}
inline constexpr mr::Adapter kCatalogue{.target = &CatTarget, .element = &CatElement};

// ---- The gallery navigator list (S114 PICKERS review fix): the CAW slot browser (unit 11018, page vt 0x8204ECF8, mixin 0x8204EC20)
// and the launcher's overlay (unit 11023, page vt 0x8204EF58, mixin 0x8204EE80). Both pages' setup runs the gallery base
// sub_829B7510, which builds the navigator W = [page+288] (ctor sub_82987B30, vtable 0x8204C9D0). W's entries are 24 bytes at
// [W+20], count [W+24], layout [W+16]; entry k's word +0 is its kind (an entry of kind >= 3 is skipped by the steps) and +4 its
// element (the draw sub_82987140 colours it, the highlight on the index). The index is page+732 (slot 11 reads it, slot 21 writes
// it). The page's move (sub_8294D470 -> slot 91 sub_8294D5A0) steps W by the mixin's moved bits: UP -> W slot 1 -> slot 5
// sub_82986E58 (back, wrapping), DOWN -> W slot 2 -> slot 6 sub_82986E98 (on, wrapping); LEFT / RIGHT go to empty stubs in W
// (11018 steps its attire word on them instead). The page's A (mixin slot 22 sub_829B7618) acts on the index (index 1 asks the
// delete question, text 51146). The pointer code is pickers_sdk.h (a family hook): it walks the index with UP / DOWN presses.
constexpr uint32_t kNavPageVts[2] = {0x8204ECF8u, 0x8204EF58u};
constexpr uint32_t kNavWidget = 288, kNavIndex = 732;  // page offsets
constexpr uint32_t kNavEntries = 20, kNavCount = 24, kNavLayout = 16, kNavStride = 24, kNavElement = 4;  // W offsets
constexpr int kNavMax = 64, kNavSkipKind = 3;
inline bool NavPage(uint32_t page_vt) { return page_vt == kNavPageVts[0] || page_vt == kNavPageVts[1]; }

// sub_82986E58: the entry before `cur`, wrapping, skipping kinds >= 3; `cur` itself after a whole lap.
inline int NavPrev(const int* kind, int n, int cur) {
  if (n <= 0) return cur;
  int r = cur;
  for (int i = 0; i <= n; ++i) {
    if (r <= 0) r = n;
    r -= 1;
    if (r == cur || kind[r] < kNavSkipKind) return r;
  }
  return cur;
}
// sub_82986E98: the entry after `cur`, wrapping, skipping kinds >= 3; `cur` itself after a whole lap.
inline int NavNext(const int* kind, int n, int cur) {
  if (n <= 0) return cur;
  int r = cur;
  for (int i = 0; i <= n; ++i) {
    r = r + 1 < n ? r + 1 : 0;
    if (r == cur || kind[r] < kNavSkipKind) return r;
  }
  return cur;
}
// The press toward `target`: 0 = UP, 2 = DOWN (the fewer presses; DOWN on a tie), -1 = there already or never reached.
inline int NavDir(const int* kind, int n, int cur, int target) {
  if (n <= 0 || target < 0 || target >= n || cur == target || kind[target] >= kNavSkipKind) return -1;
  int down = -1, up = -1;
  for (int i = 1, r = cur; i <= n; ++i)
    if ((r = NavNext(kind, n, r)) == target) { down = i; break; }
  for (int i = 1, r = cur; i <= n; ++i)
    if ((r = NavPrev(kind, n, r)) == target) { up = i; break; }
  if (down < 0 && up < 0) return -1;
  if (up < 0 || (down >= 0 && down <= up)) return 2;
  return 0;
}
// The entry `steps` presses from `cur` (+ = DOWN), as the game would step it.
inline int NavAfter(const int* kind, int n, int cur, int steps) {
  int r = cur;
  for (int i = 0; i < (steps < 0 ? -steps : steps) && i < kNavMax; ++i) r = steps > 0 ? NavNext(kind, n, r) : NavPrev(kind, n, r);
  return r;
}

}  // namespace wwe2k14::mouse_rules_pickers
