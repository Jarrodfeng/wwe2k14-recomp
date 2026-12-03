// universe_a pages (S114 UNIVA2): the WWE Universe calendar's day grid and the championship rankings' contender list, as seam
// adapters of the shared mouse core (pure: the host unit compiles it; included at the end of src\mouse_rules\universe_a.h, at file
// scope, after the core's types and constants). Design and evidence: docs\research\s114\UNIVA2.md.
#pragma once

namespace wwe2k14::mouse_mixin_page_rules::universe_a {

// (mr::Signed is declared after the family headers, so the adapters use their own signed read.)
inline int S32(uint32_t w) { return int(int32_t(w)); }
inline constexpr uint32_t kElemHidden = 144;  // an element's hide word: the layout draw skips an element whose word is set

// ---- The calendar (page vt 0x82041598, ctor sub_828C3A10; mixin at +28). Its cursor is no mixin axis: it is the day index
// page + 320 (mixin + 292), 0..335 = 12 months x 28 days. The page's post-move (mixin slot 24, sub_828C3120) steps it on the move
// bits: UP -7, DOWN +7, LEFT -1, RIGHT +1 (never below 0); crossing a 28-day boundary turns the month (sub_828C07E8 / sub_828C08C8,
// which may refuse: then the day stays). One numbering across the months: row = the week of the year (day / 7, 48 weeks), column =
// the weekday (day mod 7); the month on screen is day / 28, its week w = row (day / 28) x 4 + w. Day cell (w, d) is the record
// 0x820410A0 + 32 x (7w + d): group 4 + w of the layout [page + 300] (USCH), children d / 7 + d / 14 + d = the day tile in its three
// looks (sche_base03 / 02 / 01, one box); the cell is the look the game shows (hide word clear), else child d.
inline constexpr uint32_t kCalendarDay = 320 - 28;  // the day index, from the mixin
inline constexpr uint32_t kCalendarLayout = 300;    // the page's USCH layout (sub_828C3120 +2B0 reads it as mixin + 272)
inline constexpr int kCalendarDaysPerMonth = 28, kCalendarWeekdays = 7, kCalendarWeeksShown = 4, kCalendarMonths = 12;
inline constexpr int kCalendarFirstWeekGroup = 4;   // the table 0x820410A0: word +4 = 4 + week
inline constexpr int kCalendarLooks[3] = {0, 7, 14};  // word +8 = d, +12 = 7 + d, +20 = 14 + d

inline int CalendarDay(Reader rd, uint32_t obj) {
  const int day = S32(rd(obj + kCalendarDay));
  return day < 0 ? 0 : day;
}
inline int CalendarCursor(Reader rd, const Rule&, uint32_t obj, bool col) {
  const int day = CalendarDay(rd, obj);
  return col ? day % kCalendarWeekdays : day / kCalendarWeekdays;
}
inline int CalendarCount(Reader, const Rule&, uint32_t, bool col) {
  return col ? kCalendarWeekdays : kCalendarWeeksShown * kCalendarMonths;
}
inline int CalendarShown(Reader, const Rule&, uint32_t, bool col) { return col ? kCalendarWeekdays : kCalendarWeeksShown; }
inline int CalendarTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  return CalendarDay(rd, obj) / kCalendarDaysPerMonth * kCalendarWeeksShown + row;
}
// The CHILD number (the rule is group-form: group 4 + row) of the look of day (row, col) the game shows now.
inline int CalendarElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col < 0 || col >= kCalendarWeekdays || row < 0 || row >= kCalendarWeeksShown) return -1;
  const uint32_t X = page ? rd(page + kCalendarLayout) : 0;
  const uint32_t groups = X ? rd(X + kLayGroups) : 0;
  const int g = kCalendarFirstWeekGroup + row;
  if (groups && g < S32(rd(X + kLayGroupCount))) {
    const uint32_t grp = groups + kLayGroupStride * uint32_t(g);
    const int n = S32(rd(grp));
    const uint32_t first = rd(grp + 4);
    for (int look : kCalendarLooks) {
      const int c = look + col;
      if (first && c < n && rd(first + kLayElemStride * uint32_t(c) + kElemHidden) == 0) return c;
    }
  }
  return col;
}
inline constexpr Adapter kCalendar{.cursor = &CalendarCursor,
                                   .count = &CalendarCount,
                                   .shown = &CalendarShown,
                                   .target = &CalendarTarget,
                                   .element = &CalendarElement};

// ---- The championship rankings (page vt 0x82042AE0, ctor sub_828D1298; mixin at +28), state 2 (page + 3228): the contender
// list. The mixin row r (count +24 = contenders - 1, no wrap: sub_828CFBC8) is contender r + 1 (sub_828D07C0 +13C / +1A0); the
// window word page + 284 (mixin + 256) is the first contender shown, 10 rows (sub_828CF7A0 +A4), so screen row k = mixin row
// top - 1 + k (the post-move sub_828D0360 scrolls at row + 2 == top / row + 1 == top + 10 and clamps top to 1 .. count - 10).
// Row k is drawn from one of two element tables by the title's kind (sub_828CF7A0: sub_822CFBE8(title [page + 21232]) picks
// 0x82042930 over 0x82042858): its rank text (shown only for a contender) is 952 + k / 1079 + k of the UM14 layout [page + 308],
// the row band beta 942 + k / 1069 + k (both 10 below the text).
inline constexpr uint32_t kRankingsTop = 284 - 28;  // the window's first contender, from the mixin
inline constexpr uint32_t kRankingsTitle = 21232;   // the title shown (page)
inline constexpr int kRankingsRows = 10;
inline constexpr int kRankingsRankText = 952, kRankingsRankTextKind = 1079;
// sub_822CFBE8: title 255 = 0; else bit 30 of word +180 of the 676-byte title record [0x8376F3C0] + 0x112824 + 4 + 676 x title
// (sub_82255D08 / sub_827D9400 / sub_82255548).
inline constexpr uint32_t kSaveBlock = 0x8376F3C0, kTitleRecords = 0x112824 + 4, kTitleStride = 676, kTitleWord = 180,
                          kTitleKindBit = 0x40000000u;
inline bool RankingsSecondTable(Reader rd, uint32_t page) {
  const uint32_t t = page ? rd(page + kRankingsTitle) : 255u;
  const uint32_t base = t < 255u ? rd(kSaveBlock) : 0u;
  return base && (rd(base + kTitleRecords + kTitleStride * t + kTitleWord) & kTitleKindBit) != 0;
}
inline int RankingsShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kRankingsRows; }
inline int RankingsTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj + kRankingsTop)) - 1 + row;
}
inline int RankingsElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (col != 0 || row < 0 || row >= kRankingsRows) return -1;
  return (RankingsSecondTable(rd, page) ? kRankingsRankTextKind : kRankingsRankText) + row;
}
inline constexpr Adapter kRankings{.shown = &RankingsShown, .target = &RankingsTarget, .element = &RankingsElement};

// ---- S114 TABS2: the rankings' title tabs (state 0 of page + 3228). LB / RB (mixin slots 14 / 17, sub_828D10F0 / sub_828D1110 ->
// sub_828D1020) step the tab page + 21276 over the 6 titles, wrapping, skipping a title whose id [page + 21248 + 4k] is 255
// (sub_828D1130 writes id k into slot k for a title with a record). The bar (sub_828CFAC8 -> sub_828B1570 / sub_828B0C88, table
// 0x82042830) shows one dot per non-empty title, elements 772.. of the UM14 layout [page + 308] spread around the centre, and lights
// the dot at the tab's RANK among the non-empty titles: title k's dot is 772 + that rank; an empty title has none.
inline constexpr uint32_t kRankingsTab = 21276, kRankingsTitleIds = 21248, kNoTitle = 255;
inline constexpr int kRankingsTitles = 6, kRankingsDotFirst = 772;
inline int RankingsTabElement(Reader rd, const Rule&, uint32_t page, int k) {
  const auto id = [&](int j) { return rd(page + kRankingsTitleIds + 4u * uint32_t(j)); };
  if (!page || k < 0 || k >= kRankingsTitles || id(k) == kNoTitle) return -1;
  int rank = 0;
  for (int j = 0; j < k; ++j) rank += id(j) != kNoTitle;
  return kRankingsDotFirst + rank;
}
inline constexpr Adapter kRankingsTabBar{.strip = &RankingsTabElement};

}  // namespace wwe2k14::mouse_mixin_page_rules::universe_a
