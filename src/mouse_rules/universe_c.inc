// universe_c: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_UNIVERSE_C: the Universe superstar ATTRIBUTE editor (page vt 0x82045B20, mixin at +28): row page+48, 14 gauge rows
    // counted fixed (the 15th row has no gauge), direct walk; row k's cell = the gauge centre, element 743 + 9k of [page+336]
    // (MnLayHD p12/7000 group 77 + k). The bars' click / drag is the family hook (universe_c_sdk.h): the page steps its values from
    // the HELD word (sub_828F7DE8), so the core's press-word value walk is not used.
    {.name = "universe_attributes", .hook = Hook::MixinFill, .page_vt = 0x82045B20, .page_off = 28, .row = Axis{.cur = kMRow, .fixed = 14,
     .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 336, .first = 743, .row_step = 9,
     .settled = true}, .note = "rects: gauge centres 743 + 9k, drawn boxes; bars: family hook"},
    // S114 MS_UNIVERSE_C: the ability SLOTS page (page vt 0x82045C90, mixin at +28, ctor sub_828F92B0): row page+48, 6 rows, wrap on;
    // the draw sub_828F9528 colours row k's labels 888 + k (left) / 894 + k (right) of [page+316] and shows slot frame 870 + k on the
    // selected row (MnLayHD p12/7000 group 91). A = the row's own accept (the picker below).
    {.name = "universe_ability_slots", .hook = Hook::MixinFill, .page_vt = 0x82045C90, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 316, .first = 888, .settled = true},
     .note = "rects: left labels 888 + k, drawn boxes"},
    // The ability PICKER (page vt 0x82045E00, mixin at +28, ctor sub_828F8B40): the column page+64 over [page+644] candidates, cell k =
    // icon 912 + k of [page+6032] (sub_828F8F00 loop; nine cells in the file: the adapter holds the count to them).
    {.name = "universe_ability_picker", .hook = Hook::MixinFill, .page_vt = 0x82045E00, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 6032, .first = 912, .row_step = 0, .col_step = 1, .settled = true},
     .note = "rects: icons 912 + k, drawn boxes", .adapter = &::wwe2k14::universe_c_rules::kPickerAdapter},
    // The ALLY / RIVAL SETTING editor (page vt 0x82046738, mixin at +28, ctor sub_828FFFA8): row page+48, 3 rows, wrap on; row k =
    // label 952 + k of [page+284] (sub_828FF1F8; MnLayHD p12/7000 group 95). Only while its mode word page+300 is 0 (the list: the
    // selected row lit, the others dimmed); in the other modes the selected row's value is being edited.
    {.name = "universe_ally_rival", .hook = Hook::MixinFill, .page_vt = 0x82046738, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 284, .first = 952, .settled = true},
     .note = "rects: rows 952..954, drawn boxes; mode 0 only", .gate_off = 300, .gate_states = 1ull},
    // S114 UNIVBC2: the detail page's tabs (page vt 0x82045840, ctor sub_828F6958): the column page+64 over 4, wrap, on; tab k =
    // element 316 + k of [page+272] (layout slot 21, sub_828F5B68); an empty tab is no target (adapter).
    {.name = "universe_detail_tabs", .hook = Hook::MixinFill, .page_vt = 0x82045840, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 272, .first = 316, .row_step = 0, .col_step = 1, .settled = true},
     .note = "rects: tabs 316..319 of [page+272]", .adapter = &::wwe2k14::universe_c_rules::kDetailTabsAdapter},
    // S114 UNIVBC2: the statistics rows (page vt 0x82046170, ctor sub_828FB788): 5 wrapping rows, row k's first element 1011 + k of
    // [page+276] (sub_828FA998).
    {.name = "universe_superstar_stats", .hook = Hook::MixinFill, .page_vt = 0x82046170, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 276, .first = 1011, .settled = true},
     .note = "rects: rows 1011 + k of [page+276]"},
