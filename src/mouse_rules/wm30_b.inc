// wm30_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 WM30REST (docs\research\s114\WM30REST.md). 30 Years options page (ctor sub_82873780, built by the controller sub_8284D9E0
    // and by sub_82874E90): 12 rows (adapter wm30b::kOptions). A click on a row never presses A (Jarrod, S114 WM30REST review: the
    // mixin's A sub_8288EC58 = the page's yes report, which commits a changed row and closes: the pad's A); B (the right click) is the
    // page's no report. S114 ARROWS: row r's cell is its name 13 + r joined with its value (text 25 + r / gauge track 40 + r): a click
    // there selects the row; rows 0..6's arrows 65 + 2r / 66 + 2r = one LEFT / RIGHT; rows 7..11's track is a bar (value 0..10).
    {.name = "wm30_options", .hook = Hook::MixinFill, .page_vt = 0x820398F8, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 13, .settled = true, .remap = kRemapKey},
     .note = "names 13 + r joined with values 25 + r / tracks 40 + r of [page+264]; arrows rows 0..6, bars rows 7..11; no A by click",
     .adapter = &wm30b::kOptions,
     .value = Value{.word = wm30b::kOptionsWord, .size = 4, .word_step = 4, .min = 0, .max = wm30b::kOptionsVolumeMax,
                    .bar = wm30b::kOptionsTrack, .left = wm30b::kOptionsArrowL, .right = wm30b::kOptionsArrowR, .rows = 0xFFF}},
    // 30 Years Moment contest rules (ctor sub_82884DD0): the row is the scroll, A on at the last row: wheel scrolls, a click = A.
    {.name = "wm30_moment_rules", .hook = Hook::MixinFill, .page_vt = 0x8203AAC0, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "the row scrolls the rules: wheel; a click = A",
     .adapter = &wm30b::kScrollOnly, .whole_screen = true},
    // 30 Years notice pop-up (ctor sub_82865078; opened by the match select sub_8287E8D8 and the timeline sub_828394D8 while their
    // +376 is set): no rows, B masked off by its ctor; A (sub_82865178) closes it.
    {.name = "wm30_notice", .hook = Hook::MixinFill, .page_vt = 0x820389D8, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A closes the notice", .whole_screen = true},
