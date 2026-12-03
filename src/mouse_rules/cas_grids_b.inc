// cas_grids_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_CAS_GRIDS_B (docs\research\s114\MS_CAS_GRIDS_B.md). The template page (code 1008) is a CAS list subclass (slots 44 / 46 =
// the list's row draw / hide pass): row k = bar [P+948] + k, cas_grids' ListBar (needs cas_grids.h from MS_CAS_GRIDS).
    {.name = "cas_template_page", .hook = Hook::MixinFill, .page_vt = 0x821BB5E0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS template page (code 1008, list subclass): bars [P+948]+k", .adapter = &cas_grids::kListBarAdapter},
// The 3-column choice grid (unit 26175): 2 x 3 cells from 2467 or 4 x 3 from 2481 by its mode word P+6752 (cas_grids_b.h ChoiceCell).
    {.name = "cas_choice_grid", .hook = Hook::MixinFill, .page_vt = 0x821C1D50, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS choice grid (unit 26175): 3 columns, cells 2467+3r+c or 2481+3r+c", .adapter = &cas_grids_b::kChoiceAdapter},
// The CAS colour page's row list (unit 26136, page 0x821C1048): P+52 = [P+948] + 1 rows, row k = element 97 + k (its per-frame
// sub_83404590 shows 97 + k and colours 114 + k: the cursor row, the last row, the rest).
    {.name = "cas_colour_rows", .hook = Hook::MixinFill, .page_vt = 0x821C1048, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 97, .row_step = 1, .settled = true},
     .note = "CAS colour page rows: elements 97+k"},
