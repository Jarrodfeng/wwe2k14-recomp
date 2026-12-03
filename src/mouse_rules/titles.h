// titles: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_TITLES: the championship select panel (vt 0x820386B0, ctor sub_82862620, unit 9710; the panel IS the mixin: page_off 0).
// It lists the titles of the title table (sub_828640E8 builds the list: count +23104, 132-byte records from +400) through a window of
// 13 rows: the cursor title = window +25248 + row +20; the mixin's row count +24 = min(titles, 13) (sub_828640E8 +594). One UP / DOWN
// moves one title: the panel's post-move sub_82863E50 (vtable slot +96) scrolls the window at row 0 / row 12 when there are more than
// 13 titles and wraps past the ends; with fewer than 13 titles DOWN at the last row stays there (+114..+124) while UP at the top
// wraps (so the rule walks directly, never the short way over the wrap). Unit: tools\input_scripts\mouse_titles_unit.cpp.
namespace wwe2k14::mouse_mixin_page_rules::titles_rules {

inline constexpr uint32_t kSelectVt = 0x820386B0;
inline constexpr uint32_t kSelectScroll = 25248;  // the first title in the window (sub_82863E50 +58..+70 / +DC..+E4)
inline constexpr uint32_t kSelectTitles = 23104;  // the titles in the list (sub_828640E8 +94 / +4D8)
// (mr::Signed is declared after the family headers, so the adapters use their own signed read.)
inline int S32(uint32_t w) { return int(int32_t(w)); }

inline int SelectCursor(Reader rd, const Rule&, uint32_t obj, bool col) {
  return col ? 0 : S32(rd(obj + kSelectScroll)) + S32(rd(obj + kMRow));
}
inline int SelectCount(Reader rd, const Rule&, uint32_t obj, bool col) { return col ? 0 : S32(rd(obj + kSelectTitles)); }
inline int SelectShown(Reader rd, const Rule&, uint32_t obj, bool col) { return col ? 0 : S32(rd(obj + kMRows)); }
inline int SelectTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj + kSelectScroll)) + row;
}
inline constexpr Adapter kSelectAdapter{.cursor = &SelectCursor, .count = &SelectCount, .shown = &SelectShown, .target = &SelectTarget};

// S114 MS_TITLES: the Create a Championship title page's list widgets (unit 9867: the stock list, object vt 0x8203D8C0, ctor
// sub_8289FE20; the created list, object vt 0x8203D9F8, ctor sub_828A0140; built by the title page's state 3 sub_82896830). The
// widget's mixin sits at W+28; its row W+48 is the ABSOLUTE title, its rows W+52 every title of the model (the ctors +94..+A0 /
// +B0..+BC), wrap W+56 = 1 (the generic move wraps over the whole list). The draw (sub_8289FA40, this = W+248) shows 13 rows from the
// window word W+280: row k on screen = title W+280 + k, drawn as element 70 + k of the panel's layout ([W+272] = the title page's
// panel, whose +16 is the BESL layout [[0x839294B4] + 120]: sub_8289E9D0 +100..+108).
// Shown = the 13 screen rows the draw always lays out, not min(titles, 13): with fewer than 13 titles the post-move sub_8289FD58
// sets the window to titles - 13 (negative) on UP at the top row, so the titles then sit on screen rows -window .. 12. A screen row
// with no title is no target (its Target is negative or past the count; its label is not drawn).
inline constexpr uint32_t kListWindow = 280 - 28;  // the window word, from the mixin (obj = W + 28)
inline constexpr int kListScreenRows = 13;         // sub_8289FA40's row loop
inline int ListShown(Reader, const Rule&, uint32_t, bool col) { return col ? 0 : kListScreenRows; }
inline int ListTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  return col_axis ? col : S32(rd(obj + kListWindow)) + row;
}
inline constexpr Adapter kListAdapter{.shown = &ListShown, .target = &ListTarget};

}  // namespace wwe2k14::mouse_mixin_page_rules::titles_rules
