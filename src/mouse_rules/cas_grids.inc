// cas_grids: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_CAS_GRIDS (docs\research\s114\MS_CAS_GRIDS.md). The CAS list subclasses: row k = bar [P+948] + k (cas_grids.h ListBar).
    {.name = "cas_item_page", .hook = Hook::MixinFill, .page_vt = 0x821BBBA0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS item page (list subclass, 2-3 rows of its own): bars [P+948]+k", .adapter = &cas_grids::kListBarAdapter},
    {.name = "cas_preset_page", .hook = Hook::MixinFill, .page_vt = 0x821BB9B8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS template / preset page (code 1003, list subclass): bars [P+948]+k", .adapter = &cas_grids::kListBarAdapter},
    {.name = "cas_attire_tab", .hook = Hook::MixinFill, .page_vt = 0x821BE1B8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS attire tab (code-built list page): bars [P+948]+k", .adapter = &cas_grids::kListBarAdapter},
// The superstar slot page (10 rows a page, LEFT / RIGHT turn the page: not walked): row k = elements 2624 / 2634 / 2644 + k (sub_833B9990).
    {.name = "cas_superstar_slots", .hook = Hook::MixinFill, .page_vt = 0x821BB0B0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 656, .first = 2624, .row_step = 1, .settled = true, .band_first = 2634},
     .note = "CAS superstar slots: 10 rows, elements 2624+k (band 2634+k when it holds the row)"},
// The Create-a-Finisher 16-slot picker: slot k = element [P+424+4k] of the layout [P+396] (cas_grids.h PickerSlot); LEFT / RIGHT page.
    {.name = "finisher_slot_picker", .hook = Hook::MixinFill, .page_vt = 0x82004318, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 396, .first = 0, .settled = true},
     .note = "finisher 16-slot picker: slot elements [P+424+4k]", .adapter = &cas_grids::kPickerAdapter},
// Superstar Threads CROWD SIGNS: row 0 = four sign slots (932 + c), row 1 = ACCEPT (936) (cas_grids.h SignCell / SignTarget).
    {.name = "threads_crowd_signs", .hook = Hook::MixinFill, .page_vt = 0x821BDC80, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "Threads CROWD SIGNS: 4 sign slots 932+c, ACCEPT 936", .adapter = &cas_grids::kSignAdapter},
// S114 CASTHUMB (docs\research\s114\CASTHUMB.md): the thumbnail carousels register here so the stepper notes the page that has the
// input; they carry no cells (a press is a scroll, not a cell): their pointer code is cas_grids_sdk.h (cas_grids.h ThumbPage).
    {.name = "cas_thumb_pose", .hook = Hook::MixinFill, .page_vt = 0x821C0540, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "MENU SCREEN POSE carousel (cas_grids_sdk.h)"},
    {.name = "cas_thumb_logo", .hook = Hook::MixinFill, .page_vt = 0x821C1810, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "CAS logo picker carousel (cas_grids_sdk.h)"},
    {.name = "cas_thumb_parts", .hook = Hook::MixinFill, .page_vt = 0x821C08D8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "CAS parts panel carousel (cas_grids_sdk.h)"},
    {.name = "cas_thumb_templates", .hook = Hook::MixinFill, .page_vt = 0x821BF0C8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "CAS body templates carousel (cas_grids_sdk.h)"},
// The CHARACTER DATA page: row k = its question text 2335 + k (k < 12), row 12 = 2366, or 2348 while selected (cas_grids.h CharDataCell).
    {.name = "cas_character_data", .hook = Hook::MixinFill, .page_vt = 0x821BFBD8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS CHARACTER DATA: 13 question rows; rows 8 / 11: yes / no glyphs 2375 / 2376, 2377 / 2378 (choice)",
     .adapter = &cas_grids::kCharDataAdapter,
     .value = Value{.left = cas_grids::kCharChoiceA, .right = cas_grids::kCharChoiceA + 1,
                    .rows = (1ull << cas_grids::kCharChoiceRowA) | (1ull << cas_grids::kCharChoiceRowB), .choice = true}},
