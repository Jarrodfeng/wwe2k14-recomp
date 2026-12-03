// universe_d: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 UNIVLISTS: the WWE Universe CHAMPIONSHIPS list, the title tab of the three-tab container, and the rivalry history list
// (docs\research\s114\UNIVLISTS.md).
namespace wwe2k14::mouse_mixin_page_rules::universe_d {

inline int S32(uint32_t w) { return int(int32_t(w)); }

// The CHAMPIONSHIPS tab (page vt 0x82044AC0, ctor sub_828ECB88; mixin at +28, vt 0x820449E8): the mixin row is the title index
// (its A sub_828ECB00 opens title [mixin + 248 + 16 x row]); the ctor sets the row count to the title count page + 1652, wrap and
// on. The window word page + 1660 is the first title shown, four rows (the post-move sub_828ECEA8 scrolls it and clamps it to
// 0 .. count - 4), so screen row k = title top + k. Row k's elements of the layout [page + 1656] (slot 21, USTA) come from the
// draw sub_828EBEE8's table, 51 / 50 / 35 / 36 + 24k: 35 + 24k the title plate, 50 + 24k the row's box (it holds the plate).
inline constexpr uint32_t kChampTop = 1660, kChampCount = 1652;  // page words
inline constexpr int kChampRows = 4, kChampPlate = 35, kChampRowStep = 24;
inline int ChampShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kChampRows; }
inline int ChampTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj - 28 + kChampTop)) + row;
}
// A screen row past the title count holds no title: no cell.
inline int ChampElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col != 0 || row < 0 || row >= kChampRows) return -1;
  if (S32(rd(page + kChampTop)) + row >= S32(rd(page + kChampCount))) return -1;
  return kChampPlate + kChampRowStep * row;
}
inline constexpr Adapter kChampionships{.shown = &ChampShown, .target = &ChampTarget, .element = &ChampElement};

// The rivalry history list (page vt 0x82044480, ctor sub_828E83E0 -> sub_828E8200; mixin at +28, vt 0x820443A8): the mixin row
// is the entry (rows = the entry count page + 284, no wrap, on). The page's list helper at page + 35424 (sub_8289AD50: item in
// window +0, window top +4, 9 shown +8, count +12, no wrap +16) is stepped one by one with the mixin row by the post-move
// sub_828E8118 (move bit 1 = -1, 2 = +1, sub_8289AD70), so screen row k = entry [page + 35428] + k. The draw sub_828E7DE8 writes
// entry top + k into the date text 500 + k and the event text 509 + k of the layout [page + 37048] (slot 19, URVL) and blanks
// the rows past the count; no per-row band exists (the grey bars 496..499 stripe every other row), so the date is the cell.
inline constexpr uint32_t kRivTop = 35424 + 4, kRivCount = 284;  // page words
inline constexpr int kRivRows = 9, kRivDate = 500;
inline int RivShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kRivRows; }
inline int RivTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj - 28 + kRivTop)) + row;
}
inline int RivElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col != 0 || row < 0 || row >= kRivRows) return -1;
  if (S32(rd(page + kRivTop)) + row >= S32(rd(page + kRivCount))) return -1;
  return kRivDate + row;
}
inline constexpr Adapter kRivalryHistory{.shown = &RivShown, .target = &RivTarget, .element = &RivElement};

// S114 ROWBOX (docs\research\s114\ROWBOX.md): two lists that draw ONE layout record per row at a place the page computes, so no
// element is a row's own; the row's record is drawn once per row and so is its background element, and the recorder keeps every
// draw. Adapter::draw names the draw that is the row's.
// The byte at guest address a, from the reader's big-endian word.
inline uint32_t GuestByte(Reader rd, uint32_t a) { return (rd(a & ~3u) >> (8u * (3u - (a & 3u)))) & 0xFFu; }

// The PLAY MATCHES card list (page vt 0x82040800, mixin at +28, vt 0x82040728). The card object W = [page + 5900] (page ctor
// sub_828BA488 +EC) holds the layout W + 20 (slot 17 UM14, ctor sub_828B86E0 +8C), the selected match W + 108 (= the mixin row,
// post-move sub_828BAAD0), the window top W + 112 (kept within row - 2 .. row: three rows shown) and the count W + 116 (= the mixin's
// row count, sub_828B7438 +120 / +1B8). Its draw sub_828BB2D0 draws match i < W + 116 when the entry word W + 24 + 4i is set and the
// entry's byte +3 is not 0 (+194..+1A8), each as the match's record (sub_828BB1F8, ids 110..128), all of which show the card
// background #364 (sub_828B9950 +7AC; each id's table word +0 = 364). Matches above the window are drawn too (the scissor clips
// them), so screen row k (match top + k) is draw n of #364, n = the matches drawn before it.
inline constexpr uint32_t kCardObj = 5900, kCardTop = 112, kCardCount = 116, kCardEntries = 24;
inline constexpr int kCardRows = 3, kCardBg = 364, kCardEntriesMax = 10;  // sub_828B78C0 refills 10 entry words a frame
inline bool CardDrawn(Reader rd, uint32_t W, int i) {
  if (!W || i < 0 || i >= kCardEntriesMax || i >= S32(rd(W + kCardCount))) return false;
  const uint32_t entry = rd(W + kCardEntries + 4u * uint32_t(i));
  return entry && GuestByte(rd, entry + 3) != 0;
}
inline int CardShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kCardRows; }
inline int CardTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t W = obj >= 28 ? rd(obj - 28 + kCardObj) : 0;
  return W ? S32(rd(W + kCardTop)) + row : -1;
}
inline int CardElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col != 0 || row < 0 || row >= kCardRows) return -1;
  const uint32_t W = page ? rd(page + kCardObj) : 0;
  return W && CardDrawn(rd, W, S32(rd(W + kCardTop)) + row) ? kCardBg : -1;
}
inline int CardDraw(Reader rd, const Rule& r, uint32_t page, int col, int row) {
  if (CardElement(rd, r, page, col, row) < 0) return -1;
  const uint32_t W = rd(page + kCardObj);
  const int i = S32(rd(W + kCardTop)) + row;
  int n = 0;
  for (int j = 0; j < i; ++j) n += CardDrawn(rd, W, j) ? 1 : 0;
  return n;
}
inline constexpr Adapter kMatchCards{.shown = &CardShown, .target = &CardTarget, .element = &CardElement, .draw = &CardDraw};

// The calendar history list (page vt 0x82042638, mixin at +28, vt 0x82042560): the mixin row is the entry (post-move sub_828CDA80);
// the window top page + 4180 is kept within row - 2 .. row by sub_828CD250 (three rows); the count page + 11188 (sub_828CE0E8, also
// the mixin's row count). The row draw sub_828CD780 draws entries top .. min(top + 3, count) - 1 in order, ending at the first the
// view does not hold, each by sub_828CCAC8: record 108 (newscard_set) placed and drawn, so its background #296 (child 0) of the
// layout [page + 288] (slot 17) is drawn once per entry: screen row k is draw k of #296.
inline constexpr uint32_t kCalTop = 4180, kCalCount = 11188;
inline constexpr int kCalRows = 3, kCalBg = 296;
inline int CalShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kCalRows; }
inline int CalTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj - 28 + kCalTop)) + row;
}
inline int CalElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col != 0 || row < 0 || row >= kCalRows) return -1;
  return S32(rd(page + kCalTop)) + row < S32(rd(page + kCalCount)) ? kCalBg : -1;
}
inline int CalDraw(Reader rd, const Rule& r, uint32_t page, int col, int row) {
  return CalElement(rd, r, page, col, row) < 0 ? -1 : row;
}
inline constexpr Adapter kCalendarHistory{.shown = &CalShown, .target = &CalTarget, .element = &CalElement, .draw = &CalDraw};

}  // namespace wwe2k14::mouse_mixin_page_rules::universe_d
