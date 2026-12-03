// moveset: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_MOVESET. The move list (26525, vt 0x821C3C98, sub_83435B80 / sub_83434A70): row page+48 = the item, count page+52,
    // wrap page+56; 18 rows on screen (the window [page+1320] x 18: kListAdapter), elements [page+908] (= 930) + k. LB / RB step the
    // category (mixin slots +56 / +68 -> sub_834349D0); the LB indicator element is the page word [page+1352] (484 / 538 / 560 by the
    // tab count), RB = it + 1 (MOUSECORE2 Cells::lb_off; S114 review: one row instead of three gated on the tab count). edge_paging: the
    // short way over the wrap crosses the other 18-row page (the window flips there and back), so the walk goes direct (S114 review).
    {.name = "moveset_moves", .hook = Hook::MixinFill, .page_vt = 0x821C3C98, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 636, .first = 0, .rb_element = 1, .settled = true, .lb_off = 1352, .rb_off = 1352},
     .note = "rows [page+908] + k, window 18; LB / RB [page+1352] / + 1", .adapter = &::wwe2k14::mouse_moveset::kListAdapter,
     .edge_paging = true},
    // The move pick carousel (26528, vt 0x821C3F40, sub_83437A50 / sub_83437148): 5 rows centred on the cursor (row 2), elements
    // [page+904] (= 965) + k; LB / RB step the category; the LB indicator element is the page word [page+1240], RB = it + 1. The
    // carousel's wrap is real (row k shows item cursor - 2 + k mod count): the short way stays.
    {.name = "moveset_pick", .hook = Hook::MixinFill, .page_vt = 0x821C3F40, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 636, .first = 0, .rb_element = 1, .settled = true, .lb_off = 1240, .rb_off = 1240},
     .note = "carousel rows [page+904] + k; LB / RB [page+1240] / + 1", .adapter = &::wwe2k14::mouse_moveset::kPickAdapter},
    // The superstar picker grid (11438, vt 0x82056438, sub_829E8648 / sub_829E7618): row page+48 of the current page's page+52 rows,
    // elements [page+908] + k; the column page+64 is the page of [page+900] (only that page drawn: LEFT / RIGHT page it, no pointer axis).
    {.name = "moveset_picker_grid", .hook = Hook::MixinFill, .page_vt = 0x82056438, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 0, .settled = true}, .note = "rows [page+908] + k",
     .adapter = &::wwe2k14::mouse_moveset::kGridAdapter},
    // S114 MOVESETREST (docs\research\s114\MOVESETREST.md). The move-set TOP page (11433, vt 0x82056198, setup sub_829E60C8): 3 rows,
    // row page+48, count page+52 = [page+928] = 3, wrap on; row k = element [page+916] (= 15) + k of [page+636] (sub_829E5AF0;
    // sub_829E6280 marks 15 + cursor). All rows on screen.
    {.name = "moveset_top", .hook = Hook::MixinFill, .page_vt = 0x82056198, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 15, .settled = true},
     .note = "rows 15 + k (3), drawn boxes"},
    // A category's move slots (11426, vt 0x82055CB8, setup sub_829E11F8 / sub_829DFD80, colours sub_829E0660): row page+48, count
    // page+52 = [page+900] (2..9 by the category), wrap on; row k = element [page+904] + k (a run-time base; every row on screen).
    {.name = "moveset_category_slots", .hook = Hook::MixinFill, .page_vt = 0x82055CB8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 0, .settled = true}, .note = "rows [page+904] + k",
     .adapter = &::wwe2k14::mouse_moveset::kCatSlotsAdapter},
    // ABILITIES (11440, vt 0x820566D8, setup sub_829EA850, highlight sub_829E9C18): 2 rows x 5 columns, both wrap; cell (col, row) =
    // element 736 + 5 row + col of [page+636].
    {.name = "moveset_abilities", .hook = Hook::MixinFill, .page_vt = 0x820566D8, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 736, .row_step = 5, .col_step = 1, .settled = true},
     .note = "cells 736 + 5 row + col, drawn boxes"},
    // The ability view (11440 b, vt 0x82056828, sub_829EB488 / sub_829EB328) and the move detail (11416, vt 0x82055B68, sub_829DF600 /
    // sub_829DE5D0): one item drawn at a time (UP / DOWN change it): a click anywhere = A on it; the wheel steps the item.
    {.name = "moveset_ability_view", .hook = Hook::MixinFill, .page_vt = 0x82056828, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "one item shown: A takes it",
     .adapter = &::wwe2k14::mouse_moveset::kOneAdapter, .whole_screen = true},
    {.name = "moveset_move_detail", .hook = Hook::MixinFill, .page_vt = 0x82055B68, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "one item shown: A takes it",
     .adapter = &::wwe2k14::mouse_moveset::kOneAdapter, .whole_screen = true},
    // The data core's lists (11307): 0x82054B30 (sub_829CA7B8 / draw sub_829C8880) shows 4 rows, items 0..3 while the cursor is below
    // 4, else 4..7 (the window turns at that edge: edge_paging); 0x82054C80 (sub_829CB5B0) shows records 0..3. Row k's label is
    // element 429 + 8k of [page+636] (the page words +1576.. / +1288..: 429 / 437 / 445 / 453).
    {.name = "moveset_core_list", .hook = Hook::MixinFill, .page_vt = 0x82054B30, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 429, .row_step = 8, .settled = true},
     .note = "rows 429 + 8k (4 on screen: items 0..3 / 4..7)", .adapter = &::wwe2k14::mouse_moveset::kCoreListAdapter,
     .edge_paging = true},
    {.name = "moveset_core_four", .hook = Hook::MixinFill, .page_vt = 0x82054C80, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 429, .row_step = 8, .settled = true},
     .note = "rows 429 + 8k (4 on screen)", .adapter = &::wwe2k14::mouse_moveset::kCoreFourAdapter},
