// streak: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_STREAK (docs\research\s114\MS_STREAK.md). The Victims (page vt 0x8203AF50): state [page+1456] 0 = the top list, 1 = the
// detail. The list's rows are layout KEYS remapped by the getter: the adapter returns the resolved index, so the row is kRemapIndex
// (S114 MOUSECORE2 Cells::remap; without it the core refuses the remapped layout and the rows had no box: batch-3 review).
{.name = "streak_victims_list", .hook = Hook::MixinFill, .page_vt = 0x8203AF50, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 0, .settled = true, .remap = kRemapIndex},
 .note = "8 rows from [page+1468]; name keys remapped",
 .gate_off = 1456, .gate_states = 1ull << 0, .adapter = &::wwe2k14::mouse_rules_streak::kVictimsList},
{.name = "streak_victims_detail", .hook = Hook::MixinFill, .page_vt = 0x8203AF50, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "the row scrolls the text: wheel only", .gate_off = 1456,
 .gate_states = 1ull << 1, .adapter = &::wwe2k14::mouse_rules_streak::kScrollOnly},
// The leaderboard (sub_8288E788): A is empty, the row is the scroll (sub_8288D380): wheel only.
{.name = "streak_leaderboard", .hook = Hook::MixinFill, .page_vt = 0x8203B150, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "the row scrolls the board: wheel only",
 .adapter = &::wwe2k14::mouse_rules_streak::kScrollOnly},
// A continues: the result screen (sub_828881D0) and the two small Streak menus (sub_8288EBC8 / sub_8288F048: A = PLAY).
{.name = "streak_result", .hook = Hook::MixinFill, .page_vt = 0x8203ADA0, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A continues", .whole_screen = true},
{.name = "streak_menu_a", .hook = Hook::MixinFill, .page_vt = 0x8203B2C0, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A = PLAY", .whole_screen = true},
{.name = "streak_menu_b", .hook = Hook::MixinFill, .page_vt = 0x8203B468, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A = PLAY", .whole_screen = true},
// The setup's opening page (sub_82890548): 4 items over the movie on the column axis, drawn by remapped keys that follow the cursor
// (sub_8288FAF8; adapter kMovieMenu, S114 MODES2).
{.name = "streak_movie", .hook = Hook::MixinFill, .page_vt = 0x8203B5F0, .page_off = 44, .row = kNoAxis, .col = kMixinCol,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 0, .row_step = 0, .col_step = 1, .settled = true, .remap = kRemapKey},
 .note = "4 items by layout keys (idle / the cursor's selected key)", .adapter = &::wwe2k14::mouse_rules_streak::kMovieMenu},
