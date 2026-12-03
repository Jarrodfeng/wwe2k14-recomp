// wm30_streak: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_WM30 (docs\research\s114\MS_WM30.md). Every 30 Years page holds the shared input mixin at page + 44; its layout is
    // [page + 264].
    // 30 Years era cards (seq 31, ctor sub_82876938): ONE row of 9 cards on the column axis (cursor page + 80, count 9). The post-move
    // sub_82874FE8 animates element 602 + 12c for column c and skips card 5 while [page + 1244] == 0: then card 5 is no target
    // (adapter wm30::kEraCards).
    // S114 WM30LIST: card c's cell is its shadow 540 + c (`chap_shadow|_<era>`, layout slot 3 /MLYE/SNMI) placed under record 183:
    // the page draws only the cursor card's frame 585 + c, so a drawn-box cell left every other card (open or locked) untouchable.
    // The cursor card's cell is that frame (wm30::EraCardElement). The strip moves with the cursor (the setup sub_82875790 every
    // idle frame): click_only (a hover arms nothing; a click walks to the card it pointed at, then A).
    {.name = "wm30_era_cards", .hook = Hook::MixinFill, .page_vt = 0x82039A70, .page_off = 44, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 264, .first = wm30::kEraShadow, .row_step = 0, .col_step = 1, .settled = true, .placed_key = wm30::kEraRecord},
     .note = "rects: card shadows 540 + c of [page+264] placed under record 183", .adapter = &wm30::kEraCards, .click_only = true},
    // 30 Years match list (controller state 8, ctor sub_8284F7F8; S114 WM30LIST): the era's TIMELINE strip on the column axis
    // (page + 80 = the item cursor page + 63124, count = the era's items) and the item's 1..3 sub-matches on the row axis (page + 64
    // = page + 63128, no wrap: sub_8284DF40). The strip draw sub_8284FC00 shows 7 items: the cursor's as the select card, the others
    // in card groups 21..26 (adapter wm30::kMatchList). The items move under the cards as the cursor moves: click_only.
    {.name = "wm30_match_list", .hook = Hook::MixinFill, .page_vt = 0x820380D0, .page_off = 44, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = wm30::kMatchPhotoHd, .settled = true},
     .note = "rects: strip cards (lock plate 351 + 20g / photo 355|356 + 20g), the select card (base 481 or its sub-match marks)",
     .adapter = &wm30::kMatchList, .click_only = true},
    // 30 Years match select (ctor sub_8287CAA8): ONE row of N items on the column axis; sub_8287D420 sets the count page + 84 to the
    // items it found (page + 18900), no wrap. Item k is element 273 + 3k of [page + 264] (the highlight sub_8287BFE8).
    {.name = "wm30_match_select", .hook = Hook::MixinFill, .page_vt = 0x8203A020, .page_off = 44, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 273, .row_step = 0, .col_step = 3, .settled = true},
     .note = "rects: items 273 + 3k of [page+264], drawn boxes"},
    // 30 Years picture grid (ctor sub_82877F20): 5 columns x 4 rows, no wrap. The draw sub_82877240 puts cell i = 5 x row + column's
    // picture in element 722 + 11i (an empty cell draws 699 + i instead: no target). Only while page + 352 == 0: A opens the zoomed
    // picture (sub_82878658 sets it to 1 with one column and no rows), sub_82878790 returns to the grid.
    {.name = "wm30_picture_grid", .hook = Hook::MixinFill, .page_vt = 0x82039BF0, .page_off = 44, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 722, .row_step = 55, .col_step = 11, .settled = true},
     .note = "rects: pictures 722 + 11 x (5r + c) of [page+264], drawn boxes", .gate_off = 352, .gate_states = 1ull << 0},
    // 30 Years 3-choice page (unit 9757, ctor sub_82883288 on the rule-picker base sub_828808D0: 0 columns, 3 rows). Row k is
    // element 219 + k of [page + 264] (sub_82883580 colours it, highlighting the row equal to page + 64).
    {.name = "wm30_choice3", .hook = Hook::MixinFill, .page_vt = 0x8203A7F8, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 219, .settled = true},
     .note = "rects: rows 219 + k of [page+264], drawn boxes"},
    // S114 MODES2 (docs\research\s114\MODES2.md). 30 Years era video cards (ctor sub_82879DA0): the column walks the era's videos
    // through a 7-item window (sub_8287A0E8): 6 card groups and the select card (adapter wm30::kEraVideo); the wheel steps it.
    {.name = "wm30_era_video", .hook = Hook::MixinFill, .page_vt = 0x82039D70, .page_off = 44, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 357, .row_step = 0, .col_step = 20, .settled = true},
     .note = "rects: card videos 357 + 20g / lock plates, select card 479 / 473, drawn boxes", .adapter = &wm30::kEraVideo,
     .wheel_pages = true},
    // 30 Years rule picker 9754 (ctor sub_82881E60): each step's n options centred on label 87 (sub_82882430); the cursor's bar is
    // 23 below its label. RIGHT / LEFT are the page's next / back (sub_82882B50): no pointer axis.
    {.name = "wm30_rule_picker", .hook = Hook::MixinFill, .page_vt = 0x8203A688, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 87, .settled = true, .band_first = 64},
     .note = "rects: labels 87 - n/2 + k of [page+264], bar 23 below", .adapter = &wm30::kRulePicker},
    // 30 Years Moment contest 9762 (ctor sub_828852C0): three rows; row k's label 141 + 7k on its plate 138 + 7k (sub_828840C8).
    {.name = "wm30_moment", .hook = Hook::MixinFill, .page_vt = 0x8203A960, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .first = 141, .row_step = 7, .settled = true, .band_first = 138},
     .note = "rects: labels 141 + 7k on plates 138 + 7k of [page+264]"},
    // 30 Years in-game intro card 9362 (ctor sub_8280E7B8, mixin page + 136): A (sub_8280DB00) is READY; no directions.
    {.name = "wm30_intro_card", .hook = Hook::MixinFill, .page_vt = 0x820353E0, .page_off = 136, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A = READY", .whole_screen = true},
