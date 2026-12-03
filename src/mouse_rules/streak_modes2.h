// S114 MODES2 (docs\research\s114\MODES2.md): The Streak opening page's four items. Pure: the host unit compiles it (included at the
// end of src\mouse_rules\streak.h, file scope).
#pragma once

namespace wwe2k14::mouse_rules_streak {

// The Streak setup's opening page (page vt 0x8203B5F0, ctor sub_82890548, mixin page + 44; state 0 of the setup sub_82855010): a
// movie behind a row of 4 items on the column axis (page + 80, count 4, no wrap). Its draw sub_8288FAF8 shows item c by layout KEYS
// of [page + 264] (a layout with the getter's id remap: the rule is kRemapKey): kMovieIdle[c] while c is not the cursor, else
// kMovieSel[c] (and a third key; the idle key is then hidden), so the element a pointer can hit depends on the cursor.
inline constexpr uint32_t kMovieIdle[4] = {0x10009, 0x1001B, 0x10073, 0x1007C};
inline constexpr uint32_t kMovieSel[4] = {0x10013, 0x10055, 0x1001C, 0x10069};
inline constexpr int kMovieItems = 4;
inline int MovieElement(mr::Reader rd, const mr::Rule&, uint32_t page, int col, int) {
  if (!page || col < 0 || col >= kMovieItems) return -1;
  const int cur = int(int32_t(rd(page + 80)));
  return int(col == cur ? kMovieSel[col] : kMovieIdle[col]);
}
inline constexpr mr::Adapter kMovieMenu{.element = &MovieElement};

}  // namespace wwe2k14::mouse_rules_streak
