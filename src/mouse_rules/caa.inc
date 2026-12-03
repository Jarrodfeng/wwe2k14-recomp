// caa: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_CAA: the Create-an-Arena top (CAR_TOP, record 215): STAGE / VENUE / CROWD / SCREEN 2 x 2 and the bottom row (its item
    // 4 whatever the column); the mixin's own row +20 / column +36 (sub_8338B9B0 reads them); frames 94 + 7 x (2 x row + col), the
    // bottom row text 90 (caa_rules::TopElement, sub_8338C778). A = slot 22 sub_8338B9B0 (opens the picker of the chosen category).
    {.name = "caa_top", .hook = Hook::MixinFill, .page_vt = caa_rules::kTopVtable, .page_off = caa_rules::kMixinOff, .row = kMixinRow,
     .col = kMixinCol, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = caa_rules::kLayoutOff,
     .first = caa_rules::kTopFirst, .row_step = 2 * caa_rules::kTopStep, .col_step = caa_rules::kTopStep, .settled = true},
     .note = "rects: frames 94 / 101 / 108 / 115 + text 90 of [page+32] (record 215), drawn boxes", .adapter = &caa_rules::kTopAdapter},
    // The picker's venue / crowd / screen categories (page + 360 = 1 / 2 / 3; category 0, the paged stage grid, is src\mouse_caa.h's):
    // tile = base + cols x row + col (caa_rules::PickElement, sub_8338AC00 / sub_8338B548), no paging there (sub_8338C640).
    {.name = "caa_picker_tiles", .hook = Hook::MixinFill, .page_vt = caa_rules::kPickVtable, .page_off = caa_rules::kMixinOff,
     .row = kMixinRow, .col = kMixinCol, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = caa_rules::kLayoutOff,
     .first = 211, .row_step = 4, .col_step = 1, .settled = true},
     .note = "rects: tiles 211.. / 278.. / 295.. of [page+32] (records 217 / 220 / 218) by category, drawn boxes",
     .gate_off = caa_rules::kCategoryOff, .gate_states = caa_rules::kPickRuleCategories, .adapter = &caa_rules::kPickAdapter},
    // The arena slot list (Edit_list, record 207; page vt 0x821B8810, mixin +140 vt 0x821B8738): 50 slots, 10 rows per page; the
    // page is the mixin's column word (LEFT / RIGHT turn it, sub_83387980), the row the mixin's row; slot = 10 x page + row
    // (sub_833885B0). Row k's label is element 43 + k (sub_833874D0 highlights 43 + row), its band beta 23 + k. The row holds in the
    // list states 2 / 4 of page + 32564 (state 3 is the 3-option pop-up beside the slot: not carried).
    {.name = "caa_slot_list", .hook = Hook::MixinFill, .page_vt = caa_rules::kSlotVtable, .page_off = caa_rules::kMixinOff,
     .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = caa_rules::kLayoutOff, .first = 43,
     .settled = true, .band_first = 23}, .note = "rects: bands 23..32 (labels 43..52) of [page+32], drawn boxes",
     .gate_off = caa_rules::kSlotStateOff, .gate_states = caa_rules::kSlotListStates},
