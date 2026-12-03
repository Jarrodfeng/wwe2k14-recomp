// universe_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_UNIVERSE_B (docs\research\s114\MS_UNIVERSE_B.md). Layout slot 22 = sub_8289AD28 = sub_828B0BA8(22) =
    // [[0x839294B4] + 92] (slot 17 is +72, the hub tabs). Axis offsets are from the filled object (page + 28).
    // CUSTOMIZE superstar list (ctor sub_828C9818): a two-row wrapping mixin row (every press moves) whose post-move sub_828CAE10
    // steps the list helper L = page + 804 one item (16-row window over 70 items, wrap L+16). Visible row k is element 1321 + k,
    // its band 1305 + k (sub_828CA3F8); item = L+4 + k (adapter). The wheel scrolls it.
    {.name = "universe_roster_list", .hook = Hook::MixinFill, .page_vt = 0x82041DD0, .page_off = 28, .row = Axis{.cur = 776,
     .wrap_off = 792, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92,
     .first = 1321, .settled = true, .band_first = 1305, .layout_global = 0x839294B4},
     .note = "rects: rows 1321 + k (bands 1305 + k) of layout slot 22", .adapter = &::mouse_universe_b::kRosterListAdapter},
    // Superstar roster (ctor sub_828E34E8): the same two-row trick; post-move sub_828E2C98 steps L = page + 3796 (window 17 over
    // page+3784 items, wrap). Visible row k is element 82 + k, band 65 + k, of the page's layout page+276 (sub_828E27F0).
    // S114 TABSTRIP: the SUPERSTARS / CUSTOM SUPERSTARS switch is press bit 0x80 (mixin vt 0x82043E40 slot 13 sub_828E3798 ->
    // sub_828E3378: page+3792 turns mod 3, skipping a tab with no entries). The header is ONE label (61, its text follows the tab)
    // on the plates 59 / 60 (tabs 0, 1) or 62 / 63 (tab 2) (sub_828E27F0 +308..+3F0): a click on any drawn one = one 0x80.
    {.name = "universe_superstar_roster", .hook = Hook::MixinFill, .page_vt = 0x82043F18, .page_off = 28, .row = Axis{.cur = 3768,
     .wrap_off = 3784, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 276,
     .first = 82, .settled = true, .band_first = 65}, .note = "rects: rows 82 + k (bands 65 + k) of [page+276]; header 59..63 = 0x80",
     .adapter = &::mouse_universe_b::kSuperstarRosterAdapter, .strip = Strip{.next = 0x80, .ind_first = 59, .ind_count = 5}},
    // S114 TABSTRIP: the three-tab container 10050 (ctor sub_828D1C70: page vt 0x82042C30, mixin vt 0x82042B58 at +28, layout
    // slot 21 at page+296). LB / RB (mixin slots 14 / 17, sub_828D1B38 / sub_828D1BA8) turn page+316 over 3 and switch the shown
    // tab page; tab k = the dot 14 + k (lit by 17 + k: sub_828D1780), LB / RB labels 20 / 21. Its mixin fills beside the shown
    // page's: a SIDE row (the side State).
    {.name = "universe_container_tabs", .hook = Hook::MixinFill, .page_vt = 0x82042C30, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 296, .lb_element = 20, .rb_element = 21, .settled = true},
     .note = "tabs = dots 14..16, LB / RB labels 20 / 21 of [page+296]", .strip = Strip{.next = kRb, .prev = kLb, .word = 316, .first = 14,
     .count = 3}, .side = true},
    // Rivalries grid (refresh sub_828CC820): a clamping mixin row of page+15488 rows moving with L = page + 15492 (window 4, no
    // wrap; post-move sub_828CC5C0). Visible slot s's element is the first word of 0x83627BA8 + 112 s (sub_828CC230), of the
    // layout page+19376 (slot 19).
    {.name = "universe_rivalries_grid", .hook = Hook::MixinFill, .page_vt = 0x820424C0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 19376, .first = 0, .settled = true},
     .note = "rects: slot s = [0x83627BA8 + 112 s] of [page+19376]", .adapter = &::mouse_universe_b::kRivalryGridAdapter},
    // Rivalry list (refresh sub_828CB6F0): three wrapping rows; row k's element is the first word of 0x83627B30 + 40 k
    // (sub_828CB830 -> sub_828BE280), of the layout page+5800 (slot 19).
    {.name = "universe_rivalry_list", .hook = Hook::MixinFill, .page_vt = 0x820421F0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 5800, .first = 0, .settled = true},
     .note = "rects: row k = [0x83627B30 + 40 k] of [page+5800]", .adapter = &::mouse_universe_b::kRivalryListAdapter},
    // Per-superstar menu (ctor sub_828E38F8): six wrapping rows, row k = element 1429 + k (sub_828E3FC0).
    {.name = "universe_superstar_menu", .hook = Hook::MixinFill, .page_vt = 0x82044090, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92, .first = 1429, .settled = true, .layout_global = 0x839294B4},
     .note = "rects: rows 1429 + k of layout slot 22"},
    // Team entrance settings (ctor sub_828F3360): three wrapping rows, elements 1461 / 1470 / 1456 (sub_828F2D00's row table).
    {.name = "universe_team_entrance", .hook = Hook::MixinFill, .page_vt = 0x820453E8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92, .first = 1461, .settled = true, .layout_global = 0x839294B4},
     .note = "rects: rows 1461 / 1470 / 1456 of layout slot 22", .adapter = &::mouse_universe_b::kTeamEntranceAdapter},
    // Team member editor (ctor sub_828F3CB8): six wrapping rows, row k = element 1447 + k, band 1441 + k (sub_828F4328).
    {.name = "universe_team_members", .hook = Hook::MixinFill, .page_vt = 0x82045558, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92, .first = 1447, .settled = true, .band_first = 1441,
     .layout_global = 0x839294B4}, .note = "rects: rows 1447 + k (bands 1441 + k) of layout slot 22"},
    // S114 UNIVBC2 (docs\research\s114\UNIVBC2.md). CUSTOMIZE list, second class (ctor sub_828CA758): the two-row trick; post-move
    // sub_828CABD8 steps L = page + 276 (window 16 over [page+320], wrap L+16). Visible row k = element 1412 + k (sub_828CA9A0).
    {.name = "universe_roster_list_b", .hook = Hook::MixinFill, .page_vt = 0x82041F40, .page_off = 28, .row = Axis{.cur = 248,
     .wrap_off = 264, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 92,
     .first = 1412, .settled = true, .layout_global = 0x839294B4}, .note = "rects: rows 1412 + k of layout slot 22",
     .adapter = &::mouse_universe_b::kRosterListBAdapter},
    // ADD SUPERSTAR, mode 0 (page+2292 == 0): the four-row menu page+2296 (= obj+2268) the post-move sub_828E1328 steps mod 4;
    // rows 1229 / 1231 / 1232 / 1233 of [page+2864] (sub_828E1928).
    {.name = "universe_add_superstar_menu", .hook = Hook::MixinFill, .page_vt = 0x82043B08, .page_off = 28, .row = Axis{.cur = 2268,
     .fixed = 4, .wrap_fixed = true, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 2864, .first = 1229, .settled = true},
     .note = "rects: menu rows 1229 / 1231 / 1232 / 1233 of [page+2864]; mode 0", .gate_off = 2292, .gate_states = 1ull,
     .adapter = &::mouse_universe_b::kAddMenuAdapter},
    // ADD SUPERSTAR, mode 1: the list L = page + 2300 (window 15 over [page+2288]; the post-move wraps it by hand), visible row k =
    // element 1268 + k of [page+2864] (sub_828E1690). The wheel scrolls it.
    {.name = "universe_add_superstar_list", .hook = Hook::MixinFill, .page_vt = 0x82043B08, .page_off = 28, .row = Axis{.cur = 2272,
     .wrap_fixed = true, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 2864,
     .first = 1268, .settled = true}, .note = "rects: list rows 1268 + k of [page+2864]; mode 1", .gate_off = 2292, .gate_states = 2ull,
     .adapter = &::mouse_universe_b::kAddListAdapter},
    // Superstar SETTINGS (ctor sub_828F2470): 7 rows moved by the page's own table (slot 37 sub_828F1DA8; the mixin's on word +60 is
    // 0, so the axis is marked always on); row k's plate (adapter) of [page+280]; every row (row 3 beside row 2 too) walked through
    // that table (the adapter's nav, S114 NAVTABLE); row 5's arrows 260 / 261 (shown on row 5 only) = one LEFT / RIGHT = its toggle.
    // S114 ARROWS: row 5 is a value row (its arrows Value::left / right), so a click on its plate selects it only.
    {.name = "universe_superstar_settings", .hook = Hook::MixinFill, .page_vt = 0x82045228, .page_off = 28, .row = Axis{.cur = kMRow,
     .count_off = kMRows, .wrap_off = kMRowWrap}, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 6, .settled = true},
     .note = "rects: row plates 6 / 115 / 196 / 211 / 223 / 254 / 262 of [page+280]; rows walked by the table 0x820450E0",
     .adapter = &::mouse_universe_b::kSettingsAdapter, .value = Value{.left = 260, .right = 261, .rows = 1ull << 5}},
