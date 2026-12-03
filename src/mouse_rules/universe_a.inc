// universe_a: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_UNIVERSE_A: the WWE Universe hub's tab list (PLAY MATCHES / CALENDAR / RIVALRIES / WWE.com / CUSTOMIZE). The hub H (vt
    // 0x8203EA80) takes the tabs through its own mixin at H+28 (vt 0x8203E9A8), one row with wrap on (sub_828AE9C0), so every UP / DOWN
    // is a moved row and the post-move sub_828AE8C8 steps the page word H+1200 (mixin + 1172): UP = the previous tab, DOWN = the next,
    // wrapping over five (only CUSTOMIZE while sub_82B62FF0 holds: a walk to another tab then spends its budget and accepts nothing).
    // Tab k's label is element 9, 10, 11, 12, 14 of the layout slot 17 (UM14), [[0x839294B4] + 72] (sub_828B0BA8 -> sub_82904F80).
    // The highlight bars are hidden except the current one: the label is the cell. A on a tab hands the input to that panel's mixin.
    {.name = "universe_hub_tabs", .hook = Hook::MixinFill, .page_vt = 0x8203EA80, .page_off = 28, .row = Axis{.cur = 1172, .fixed = 5,
     .wrap_fixed = true, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 72,
     .first = 9, .settled = true, .layout_global = 0x839294B4}, .note = "rects: tab labels 9..12, 14 of UM14 (adapter), drawn boxes",
     .adapter = &universe_a::kHubTabs},
    // The Universe settings page (vt 0x82041718, ctor sub_828C51A8; mixin at +28, 5 rows wrapping): rows 0..3 are ON / OFF toggles,
    // their boxes elements 34..37 of [page + 288] (layout slot 17); a LEFT or RIGHT on them flips the toggle (sub_828C4F78). S114
    // ARROWS: a click on the box selects the row; the arrows are 59 / 60, the children of the row's OPTIONS_corsor 38 + k, which the
    // page shows on the cursor row only (sub_828C47A0 +30..+94). Row 4 (the confirm row, A acts only there: sub_828C4EB8) has no cell.
    {.name = "universe_settings", .hook = Hook::MixinFill, .page_vt = 0x82041718, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 288, .first = 34, .settled = true},
     .note = "rects: ON / OFF boxes 34..37 of [page+288], drawn boxes; arrows 59 / 60 (cursor row)", .adapter = &universe_a::kSettings,
     .value = Value{.left = 59, .right = 60, .rows = 0xF}},
    // S114 UNIVA2: the Universe calendar (page vt 0x82041598, mixin at +28). The cursor is the day index page + 320, stepped by the
    // page's own post-move sub_828C3120 (UP -7, DOWN +7, LEFT -1, RIGHT +1; a 28-day boundary turns the month): row = the week of
    // the year (48), column = the weekday (7), both through the adapter (universe_a_pages.h). Day cell (w, d) = group 4 + w of the
    // USCH layout [page + 300], the day tile's child the game shows (sub_828C3730 / sub_828C22C0). The wheel steps a week (crossing
    // into the next / previous month as the pad does).
    {.name = "universe_calendar", .hook = Hook::MixinFill, .page_vt = 0x82041598, .page_off = 28, .row = Axis{.cur = 320 - 28, .fixed = 48},
     .col = Axis{.cur = 320 - 28, .fixed = 7}, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 300, .first = 0, .row_step = 0, .col_step = 1, .settled = true, .group = 4, .group_row_step = 1},
     .note = "rects: day tiles = children of USCH groups 4..7 (adapter), drawn boxes", .adapter = &universe_a::kCalendar},
    // S114 UNIVA2: the championship rankings' contender list (page vt 0x82042AE0, mixin at +28), state 2 of page + 3228 only. Mixin
    // row r = contender r + 1 (count +24 = contenders - 1, no wrap); the window page + 284 is the first shown, 10 rows; row k's rank
    // text 952 + k (or 1079 + k for the second element table, by the title's kind) of the UM14 layout [page + 308], its band beta
    // 942 + k (1069 + k) takes the whole row. A = the game's own contender pick (sub_828D07C0).
    {.name = "universe_rankings_contenders", .hook = Hook::MixinFill, .page_vt = 0x82042AE0, .page_off = 28, .row = kMixinRow,
     .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 308, .first = 952, .settled = true,
     .band_first = 942}, .note = "rects: rank text 952.. / 1079.. (adapter), bands 942.. / 1069.., drawn boxes", .gate_off = 3228,
     .gate_states = 1ull << 2, .adapter = &universe_a::kRankings},
    // S114 TABS2: the same page's title tabs, state 0 of page + 3228 (universe_a_pages.h RankingsTabElement): LB / RB labels 770 /
    // 771 of [page + 308] (sub_828B0D10 hides them with the dots when no title has a record); title k = the dot of its rank. Every
    // number goes through the element getter sub_823BF6B8 (sub_828B0D10 / sub_828B1570 / sub_828B0C88): kRemapKey (TABS2 review).
    {.name = "universe_rankings_tabs", .hook = Hook::MixinFill, .page_vt = 0x82042AE0, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 308, .lb_element = 770, .rb_element = 771, .settled = true,
     .remap = kRemapKey}, .note = "LB / RB = 770 / 771, title k = dot 772 + its rank of [page + 308] (adapter)", .gate_off = 3228,
     .gate_states = 1ull << 0, .adapter = &universe_a::kRankingsTabBar, .strip = Strip{.next = kRb, .prev = kLb,
     .word = universe_a::kRankingsTab, .count = universe_a::kRankingsTitles}},
