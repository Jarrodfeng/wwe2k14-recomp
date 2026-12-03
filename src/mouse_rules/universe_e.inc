// universe_e: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 UNIVEDIT (docs\research\s114\UNIVEDIT.md). The show grid (page vt 0x82041B08, ctor sub_828C8698): 4 rows x 3 columns, both
    // wrapping. Cell (r, c) = the plate 1155 + 18 r + 6 c of [page+300] (layout slot 22; the draw sub_828C7F78's table 0x8204193C).
    // The draw lights the cursor cell only while page+244 == 2.
    {.name = "universe_show_grid", .hook = Hook::MixinFill, .page_vt = 0x82041B08, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 300, .first = 1155, .row_step = 18, .col_step = 6, .settled = true},
     .note = "rects: show plates 1155 + 18 r + 6 c of [page+300]", .gate_off = 244, .gate_states = 1ull << 2},
    // EDIT TITLES (page vt 0x820418B8, ctor sub_828C6E50): the title list, 7 visible rows over L = page + 348. Visible row k = label
    // 1079 + 8 k, its plate 1073 + 8 k, of [page+340] (sub_828C7798 / sub_828C6D00, table 0x8204178C). The wheel scrolls it.
    {.name = "universe_edit_titles", .hook = Hook::MixinFill, .page_vt = 0x820418B8, .page_off = 28, .row = Axis{.cur = 320,
     .wrap_off = 336, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 340,
     .first = 1079, .row_step = 8, .settled = true, .band_first = 1073},
     .note = "rects: labels 1079 + 8 k (plates 1073 + 8 k) of [page+340]", .adapter = &::mouse_universe_e::kEditTitlesAdapter},
    // The hub's CUSTOMIZE menu (page vt 0x82040998, ctor sub_828BC6D0): 7 wrapping rows; row k's plate = word +20 of the entry
    // 0x83627918 + 24 k = 72 + 7 k of [page+328] (layout slot 17; draw sub_828BBBC0, lit only while page+244 == 2). While
    // sub_82B62FF0 holds, its slot 35 sub_828BBA08 refuses the accept on rows 0, 1, 3, 5 (the cursor still moves there).
    {.name = "universe_customize_menu", .hook = Hook::MixinFill, .page_vt = 0x82040998, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 328, .first = 72, .row_step = 7, .settled = true},
     .note = "rects: row plates 72 + 7 k of [page+328]", .gate_off = 244, .gate_states = 1ull << 2},
    // RELATIONSHIPS (page vt 0x82046458, slot 25 sub_828FD670): 3 wrapping rows; row k's plate = word +20 of the entry 0x83627EB0 + 24 k
    // = 370 + 22 k of [page+324] (layout slot 22; draw sub_828FD130, lit only while page+244 == 2).
    {.name = "universe_relationships", .hook = Hook::MixinFill, .page_vt = 0x82046458, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 324, .first = 370, .row_step = 22, .settled = true},
     .note = "rects: row plates 370 + 22 k of [page+324]", .gate_off = 244, .gate_states = 1ull << 2},
    // The roster main page (page vt 0x82042DB8, ctor sub_828D39E8): 5 rows x 2 columns (adapter: the draw sub_828D2050's cell table, lit
    // only while page+244 == 2); row 3's arrows 608 / 609 = one LEFT / RIGHT (its value, sub_828D2968 +E0..+154), shown while the
    // cursor is on row 3 only (sub_828D2658). S114 ARROWS: row 3 is a value row, so a click on its text selects it only.
    {.name = "universe_roster_main", .hook = Hook::MixinFill, .page_vt = 0x82042DB8, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 564, .first = 551, .settled = true, .row_first = true},
     .note = "rects: cells of the table in sub_828D2050 of [page+564]; arrows 608 / 609 (row 3)", .gate_off = 244, .gate_states = 1ull << 2,
     .adapter = &::mouse_universe_e::kRosterMainAdapter, .value = Value{.left = 608, .right = 609, .rows = 1ull << 3}},
    // The superstar panel grid (page vt 0x82045FA0, ctor sub_828F9B00): 4 rows x 3 columns, both wrapping; cell k = 3 r + c is group
    // 64 + k of [page+7024] (layout slot 22, sub_828FA350 +134), its plate child 1 = element 628 + 6 k.
    {.name = "universe_superstar_panel", .hook = Hook::MixinFill, .page_vt = 0x82045FA0, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 7024, .first = 628, .row_step = 18, .col_step = 6, .settled = true},
     .note = "rects: plates 628 + 18 r + 6 c of [page+7024]"},
    // The rivalry setup page (page vt 0x82044270): rows 0 / 1 = TYPE / DURATION plates 594 / 603 of [page+11000] (a click selects the
    // row: S114 ARROWS); their arrows 601 / 602 and 610 / 611 (sub_828E4F40 shows the cursor row's pair only) = one LEFT / RIGHT,
    // which moves the mixin column; S114 UNIVREST: row 2 = the participants panel 637, row 3 = the line 591 (the rows the tick
    // sub_828E63E0 lights), both a walk and A (no value rows).
    {.name = "universe_rivalry_setup", .hook = Hook::MixinFill, .page_vt = 0x82044270, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 11000, .first = 594, .row_step = 9, .settled = true},
     .note = "rects: plates 594 / 603, panel 637, line 591 of [page+11000]; arrows 601 / 602, 610 / 611",
     .adapter = &::mouse_universe_e::kRivalrySetupAdapter, .value = Value{.left = 601, .right = 602, .arrow_step = 9, .rows = 0x3}},
    // The rivalries base page (page vt 0x82040E08, slot 23 sub_828BE068: 2 wrapping rows, or 1 while page+912 == 0): row 0 = panel 50,
    // row 1 = panel 31 of [page+2736] (layout slot 19; sub_828BD748, lit only while page+244 == 2).
    {.name = "universe_rivalries_base", .hook = Hook::MixinFill, .page_vt = 0x82040E08, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 2736, .first = 50, .settled = true},
     .note = "rects: panels 50 / 31 of [page+2736]", .gate_off = 244, .gate_states = 1ull << 2,
     .adapter = &::mouse_universe_e::kRivalriesBaseAdapter},
    // The Universe logo grid (page vt 0x82044F10, ctor sub_828EFA70): 3 columns, a 5-row window over rows 1..; visible cell (v, c) =
    // plate 757 + 18 v + 6 c of [page+328] (layout slot 20; sub_828EEC80). The wheel scrolls it.
    {.name = "universe_logo_grid", .hook = Hook::MixinFill, .page_vt = 0x82044F10, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 328, .first = 757, .row_step = 18, .col_step = 6, .settled = true},
     .note = "rects: plates 757 + 18 v + 6 c of [page+328]", .adapter = &::mouse_universe_e::kLogoGridAdapter},
    // The show-selection panel (page vt 0x82044DB8, ctor sub_828EE720): 3 x 3; six show plates 1112 + 13 k and the accept 1105 across
    // row 2, of [page+364] (layout slot 20; sub_828ED9D0's table).
    {.name = "universe_show_panel", .hook = Hook::MixinFill, .page_vt = 0x82044DB8, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 364, .first = 1112, .settled = true, .row_first = true},
     .note = "rects: plates 1112 + 13 k, accept 1105 of [page+364]", .adapter = &::mouse_universe_e::kShowPanelAdapter},
    // S114 UNIVREST (docs\research\s114\UNIVREST.md). The Universe logo picker (page vt 0x82043968, unit 10087): the cursor is the grid
    // helper at obj + 272 (row obj + 292 of obj + 280, column obj + 288 of obj + 276 = 3, wrap obj + 296), which the post-move
    // sub_828DBD70 steps once per moved d-pad bit (the mixin's own 2 x 2 words are no cursor). Visible cell (v, c) = the logo 758 + 18 v +
    // 6 c (+ the mode) inside its plate 757 + 18 v + 6 c of [[page+292]+4] (layout slot 20). The row moves first: a LEFT / RIGHT on the
    // last row wraps within its items (sub_828D9180 / sub_828D9220). The band is the plate in every mode (universe_e.h PickerBand,
    // Adapter::band): the label's mode offset (+ 1 / + 2, the custom logos) is not the plate's.
    {.name = "universe_logo_picker", .hook = Hook::MixinFill, .page_vt = 0x82043968, .page_off = 28, .row = Axis{.cur = 292,
     .count_off = 280, .wrap_off = 296, .on_off = kMRowOn}, .col = Axis{.cur = 288, .count_off = 276, .wrap_off = 296, .on_off = kMColOn},
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 4, .first = 758, .row_step = 18, .col_step = 6, .settled = true, .layout_via = 292, .band_first = 757, .row_first = true},
     .note = "rects: logos 758 + 18 v + 6 c (+ mode) in plates 757 + 18 v + 6 c of [[page+292]+4]",
     .adapter = &::mouse_universe_e::kLogoPickerAdapter},
