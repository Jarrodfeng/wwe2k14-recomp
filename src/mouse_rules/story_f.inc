// story_f: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 STORYEDIT2 (docs\research\s114\STORYEDIT2.md): Create-a-Story SHOW PLANNER, story lists and Flow Editor lists. Page = the story
// object O (its OBJECT vtable), mixin at O + 28, boxes = the game's draws (adapters: story_f.h).
    // 12282 show carousel (object vtable 0x8205C990): the column cursor O+64 of 120 (wrap); label k = element 29 + k (k < [O+428])
    // shows entry cursor - 1 + k (sub_82A7F5E0 +3C..+15C): the current entry (label 1, element 30) is the one cell (a click = A), the
    // labels either side (29 / 31) are the arrows (one LEFT / RIGHT press each).
    // S114 CALENDAR2: a SIDE row (Rule::side). The planner ctor sub_82A812B0 builds this carousel inline (its mixin at planner + 524)
    // and the planner's state setter sub_82A80B28 turns both mixins on together, so both fill in one tick. In the main State the
    // carousel's later fill took the page from the calendar grid (no cell there) and wiped its aims. Side: the main State keeps the
    // planner (hover / click on the grid), this one keeps the carousel's clicks (label, arrows). Its hover pressed nothing anyway.
    {.name = "story_f_show_pick", .hook = Hook::MixinFill, .page_vt = 0x8205C990, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 30, .row_step = 0, .col_step = 1, .settled = true, .left_element = 29, .right_element = 31},
     .note = "rects: label 30 (the current entry), arrows 29 / 31 of [O+280], drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_f::kShowPick, .side = true},
    // 12282 planner grid, the calendar (object vtable 0x8205CAF8): weeks k < [O+52] on the mixin row O+48; shows c on the column O+64
    // (S114 STORYMISS: count 3, 4 on week 4, story_f.h GridCount; the update steps it on LEFT / RIGHT); cell (c, k) = child T[c][0] of
    // group 62 + k, T = the image table 0x83628AC0 (sub_82A7FE40 +28..+CC: the child it records as the highlight). The week walks first.
    // S114 STORYMISS review: the draw sub_82A82070 hides every child of group 62 + k (+C0..+D4) and the highlight shows child c for the
    // cursor's cell alone, so every other cell takes the box the layout places it in under the page record [O+288] = 259
    // (Cells::placed_record; sub_82A7FD28 +7C).
    {.name = "story_f_planner_grid", .hook = Hook::MixinFill, .page_vt = 0x8205CAF8, .page_off = 28, .row = kMixinRow,
     .col = Axis{.cur = kMCol}, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 0, .row_step = 0, .settled = true, .group = 62, .group_row_step = 1,
                    .group_kind = kGroupTable, .row_first = true, .placed_record = 288},
     .note = "rects: child T[c][0] of group 62 + k (Adapter::element), the PPV column on week 4 only; drawn for the cursor's cell, placed under record [O+288] for the rest",
     .adapter = &::wwe2k14::mouse_rules_story_f::kPlannerGrid},
    // 12248 / 12254 story lists (object vtables 0x8205A298 / 0x8205A6D0): built on the 12313 list 0x8205DDA8 (their ctors call its ctor
    // sub_82A901E0) and drawn by its draw sub_82A90738 (0x8205A6D0's slot 31 sub_82A55BD8 tail-calls it): story_paged_list's cells.
    {.name = "story_f_scene_paged", .hook = Hook::MixinFill, .page_vt = 0x8205A298, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 285, .settled = true},
     .note = "rects: cells 285 + j of [O+280], 18 a page, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_c::kPaged},
    {.name = "story_f_menu_paged", .hook = Hook::MixinFill, .page_vt = 0x8205A6D0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 285, .settled = true},
     .note = "rects: cells 285 + j of [O+280], 18 a page, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_c::kPaged},
    // 12234 Flow Editor lists: the inline row-list widget W = O + 416 draws ten rows, row k = element 57 + k of [W + 16] = [O + 432];
    // slot 31 hands the mixin row O+48 to W + 104, the row sub_8292BB10 highlights (+254..+2C0).
    {.name = "story_f_flow_list_a", .hook = Hook::MixinFill, .page_vt = 0x82059748, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 432, .first = 57, .settled = true},
     .note = "rects: elements 57 + k of [O+432], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_f::kFlowList},
    {.name = "story_f_flow_list_b", .hook = Hook::MixinFill, .page_vt = 0x820598B0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 432, .first = 57, .settled = true},
     .note = "rects: elements 57 + k of [O+432], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_f::kFlowList},
    {.name = "story_f_flow_list_c", .hook = Hook::MixinFill, .page_vt = 0x82059A20, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 432, .first = 57, .settled = true},
     .note = "rects: elements 57 + k of [O+432], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_f::kFlowList},
    {.name = "story_f_flow_list_d", .hook = Hook::MixinFill, .page_vt = 0x82059B90, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 432, .first = 57, .settled = true},
     .note = "rects: elements 57 + k of [O+432], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_f::kFlowList},
    // 12271 scene grid (object vtable 0x8205C1A0, S114 STORYSCENE): the scene board, rows O+48 (9), columns O+64 (8), the generic
    // move on both. The column walks directly, never over the wrap: columns 0 / 7 turn the calendar (the post-move sub_82A76A38).
    // Cell (c, r) = child 125 + r of the record of element 720 + c (story_f.h SceneGridGroup), drawn for the cursor's cell only,
    // placed under record [O+288] for the rest. Modes [O+432] 0 (the board) and 2 (a scene carried) only: the accept sub_82A76C20
    // reads the cell in those; mode 4 is the link pop-up (another page, 0x8205BD60, held at [O+7824]).
    {.name = "story_f_scene_grid", .hook = Hook::MixinFill, .page_vt = 0x8205C1A0, .page_off = 28, .row = kMixinRow,
     .col = Axis{.cur = kMCol, .count_off = kMCols, .on_off = kMColOn}, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 125, .row_step = 1, .col_step = 0, .settled = true, .group = 0,
                    .group_kind = kGroupRecord, .placed_record = 288},
     .note = "rects: child 125 + r of column c's record (element 720 + c); drawn for the cursor's cell, placed under record [O+288] for the rest",
     .gate_off = 432, .gate_states = (1ull << 0) | (1ull << 2), .adapter = &::wwe2k14::mouse_rules_story_f::kSceneGrid},
    // 12271 link pop-up (object vtable 0x8205BD60, S114 STORYSCENE): the grid's mode-4 link chooser, rows S+48 of S+52; it draws
    // nothing, the grid draws its rows as lines. Row j = the grid cell (row [[S+404] + 8 j], column [O+64] + 1): child 125 + that row
    // of the record of element 720 + [O+64] + 1 in the grid's layout (slot 9, [[0x839294B4] + 40] = the grid's O+280), placed under
    // record 267 (a constant: the pop-up holds no word for it). The cells stay put while the cursor moves: hover walks as a list.
    {.name = "story_f_scene_link", .hook = Hook::MixinFill, .page_vt = 0x8205BD60, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 40, .first = 125, .row_step = 1, .settled = true, .layout_global = 0x839294B4, .group = 0,
                    .group_kind = kGroupRecord, .placed_key = 267},
     .note = "rects: the grid cell each link goes to (child 125 + row of the next column's record), placed under record 267",
     .adapter = &::wwe2k14::mouse_rules_story_f::kLinkPopup},
