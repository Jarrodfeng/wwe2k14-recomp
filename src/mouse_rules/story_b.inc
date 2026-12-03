// story_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_STORY_B (docs\research\s114\MS_STORY_B.md): Create-a-Story casting / match editing. Every class is a story object O (base
// ctor sub_82A1AA28) with its input mixin at O + 28 (row O + 48, column O + 64) and its layout at [O + 280]; the class's own draw
// (vtable slot 31) records the highlighted row's element (sub_82A1B948 r4), which is the element rule below. Hover presses the
// game's own UP / DOWN (LEFT / RIGHT for the tab strip), a click walks there and presses A; a row the game did not draw is no target.
    // 12254 list widgets (object vtables 0x8205A568 / 0x8205A9A0): row k = element 307 + k (k < 17) of [O + 280]; the list shows
    // the page [O + 64] of 17 items (item = page x 17 + row, items past the count are hidden: no target); LEFT / RIGHT turn the
    // page (the column word), so the column is no pointer axis (sub_82A56788 +4A4, sub_82A57010 +30C).
    {.name = "story_b_list17_a", .hook = Hook::MixinFill, .page_vt = 0x8205A568, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 307, .settled = true},
     .note = "rects: labels 307 + k of [O+280], drawn boxes"},
    {.name = "story_b_list17_b", .hook = Hook::MixinFill, .page_vt = 0x8205A9A0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 307, .settled = true},
     .note = "rects: labels 307 + k of [O+280], drawn boxes"},
    // 12248 scene content rows (object vtable 0x8205A140): row k = element 307 + k for the first three rows (sub_82A544F8 +170).
    {.name = "story_b_scene_rows", .hook = Hook::MixinFill, .page_vt = 0x8205A140, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 307, .settled = true},
     .note = "rects: labels 307 + k of [O+280], drawn boxes"},
    // 12256 navigation tab strip (object vtable 0x8205AB08): five columns, column k = element 17 + k (sub_82A595A8 +178), the
    // column word O + 64; every tab is drawn (only its colour follows the cursor).
    {.name = "story_b_gate_tabs", .hook = Hook::MixinFill, .page_vt = 0x8205AB08, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 17, .row_step = 0, .col_step = 1, .settled = true},
     .note = "rects: tabs 17 + k of [O+280], drawn boxes"},
    // 12265 MATCH CONDITIONS (object vtable 0x8205B240): 11 rows (the row word is drawn while <= 10); row k = child k + 18 of layout
    // record 276 (sub_82A69FC8 +188C through sub_82A1A2E8 / sub_82A66F10): the core's record form (S114 STORYREST). No value
    // cells: its post-move sub_82A67770 acts on LEFT / RIGHT by a page state (vtable slot 11), not per row.
    {.name = "story_b_conditions", .hook = Hook::MixinFill, .page_vt = 0x8205B240, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 18, .row_step = 1, .settled = true, .group = 276, .group_kind = kGroupRecord},
     .note = "rects: child 18 + k of record 276 of [O+280] (Cells::group), drawn boxes"},
    // 12246 casting editor (object vtable 0x82059FD8; S114 STORYREST): rows k < [O+52] = child 19 + k of group 43 + [O+496] of the
    // group table (sub_82A52768 +50..+100, the highlight sub_82A1BAC8 at +1140): the group comes from the page (story_groups.h).
    {.name = "story_b_casting", .hook = Hook::MixinFill, .page_vt = 0x82059FD8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 19, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupTable},
     .note = "rects: child 19 + k of group 43 + [O+496] (Adapter::group), drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kCasting},
