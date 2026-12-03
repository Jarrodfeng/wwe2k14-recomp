// story_e: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 STORYEDIT1 (docs\research\s114\STORYEDIT1.md): Create-a-Story match editing.
    // 12267 match page (object vtable 0x8205B7C8, mixin 0x8205B6F0 at +28): 8 rows (sub_82A6D420), row k = child 10 / 11 + k of
    // record [O+288] = 272 / 273 (sub_82A6D610 +6C..+1D0, sub_82A6E000 +18..+28); held only in page state [O+408] == 0 (sub_82A6E778).
    {.name = "story_e_match_list", .hook = Hook::MixinFill, .page_vt = 0x8205B7C8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: child 10 / 11 + k of record [O+288] (Adapter::element), drawn boxes",
     .gate_off = ::wwe2k14::mouse_rules_story_e::kMatchState, .gate_states = 1ull, .adapter = &::wwe2k14::mouse_rules_story_e::kMatchList},
    // 12267 list object (vtable 0x8205B668 at O+592, mixin 0x8205B590 at +28): the cursor is the scroller word P+416, not the mixin
    // row (sub_82A6CCE0 -> sub_82A1A420); row k = child 19 / 20 + k of record [P+288] (sub_82A6CE48 +D4, +184); no wrap assumed (a
    // direct walk); held only while [P+408] == 0 (sub_82A6DCF8).
    {.name = "story_e_match_sublist", .hook = Hook::MixinFill, .page_vt = 0x8205B668, .page_off = 28, .row = Axis{.cur = kMRow,
     .fixed = 13}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: child 19 / 20 + k of record [P+288] (Adapter::element), cursor [P+416] (Adapter::cursor), drawn boxes",
     .gate_off = ::wwe2k14::mouse_rules_story_e::kMatchState, .gate_states = 1ull, .adapter = &::wwe2k14::mouse_rules_story_e::kSubList},
    // S114 PARTGRID: 12262 participant grid (object vtable 0x8205ACB8, mixin 0x8205ABE0 at +28, kept 1 x 1 so every press reaches the
    // post-move sub_82A5D2D8): the cursor is the slot word [O+1148], moved through the per-layout table sub_82A5A348 builds on its stack
    // (story_e.h GridTables: read from the player's image at run time, Adapter::nav); slot k < 6 = its cell's frame, slots 6 / 7 = the
    // one button element (Adapter::element).
    // No gate: the post-move reads no state word. The Rumble types (20..23) have no cells here (GridOf).
    {.name = "story_e_part_grid", .hook = Hook::MixinFill, .page_vt = 0x8205ACB8, .page_off = 28, .row = Axis{.cur = kMRow, .fixed = 8},
     .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: the cell frame / button element (Adapter::element), cursor [O+1148] (Adapter::cursor), the game's move table (Adapter::nav)",
     .adapter = &::wwe2k14::mouse_rules_story_e::kPartGrid},
    // S114 PARTGRID: the participant's health pop-up (object vtable 0x8205AE18, mixin 0x8205AD40 at +28): 4 rows on the mixin row; the
    // value is the byte [O+416+k] (0..100), stepped one per LEFT / RIGHT through the mixin's column (sub_82A5DE70 / sub_82A5DD48); the
    // cell and the bar are row k's track (Adapter::element / value_element: story_e.h HealthElement).
    {.name = "story_e_health", .hook = Hook::MixinFill, .page_vt = 0x8205AE18, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: the track of set 4 + k of health_Set (Adapter::element), value bytes [O+416+k] 0..100 (Value bar)",
     .adapter = &::wwe2k14::mouse_rules_story_e::kHealth,
     .value = Value{.word = 416, .size = 1, .word_step = 1, .min = 0, .max = 100, .bar = 0, .rows = 0xF}},
