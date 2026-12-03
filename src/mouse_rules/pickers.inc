// pickers: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 PICKERS (docs\research\s114\PICKERS.md). The move-set COPY list (11438 b, vt 0x82056588, setup sub_829E7F60, draw
    // sub_829E84F8): 11 rows, no wrap; row k = element 307 + k of [page+636]; every row drawn.
    {.name = "moveset_copy_rows", .hook = Hook::MixinFill, .page_vt = 0x82056588, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 307, .settled = true},
     .note = "rows 307 + k (11), drawn boxes"},
    // The move list's pop-up (26525, vt 0x821C3DE8, opened by the list's mixin slot 12 sub_83436E50; setup sub_834364C8, refresh
    // sub_83435618): a 3-page view, ONE of 999 / 1000 / 1001 shown, element 322 = page + 1 of 3; the mixin's column (3, wrap) is
    // the page. Its A does nothing (mixin slot 22 is an empty stub; slot 23 backs out): no cells; the wheel turns the page
    // (one RIGHT / LEFT per notch, the game's own step).
    {.name = "moveset_list_help", .hook = Hook::MixinFill, .page_vt = 0x821C3DE8, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636}, .note = "3-page help view: the wheel turns the page",
     .wheel_pages = true},
    // The Superstar Threads catalogue grid (26051, vt 0x821BD748, post-move sub_833D7170, cells sub_833D6D18): grid rows 1..2 x 6
    // columns, cell = element 966 + 6 (row - 1) + col of [page+656]; mixin row 0 is the page row (no cell). The game's presses only:
    // row first, never over the wrap (there the page turns), and a target is aimed only when it and every cell the walk crosses hold
    // a sign (pickers.h CatTarget): a RIGHT onto an empty cell would turn the page.
    {.name = "threads_catalogue_grid", .hook = Hook::MixinFill, .page_vt = 0x821BD748, .page_off = 28, .row = kMixinRow,
     .col = kMixinCol, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 656, .first = 966, .row_step = 6, .col_step = 1, .settled = true, .row_first = true},
     .note = "catalogue grid: cells 966 + 6 (row-1) + col, walks only over signs", .adapter = &::wwe2k14::mouse_rules_pickers::kCatalogue,
     .edge_paging = true},
    // The gallery navigator pages (pickers.h kNavPageVts): the CAW slot browser (11018) and the launcher's overlay (11023). They
    // register here so the stepper notes the page that has the input; no cells: the list is the navigator [page+288], walked by
    // the family hook in pickers_sdk.h (UP / DOWN presses until the index page+732 is the entry under the pointer, a click then A).
    {.name = "pickers_nav_caw", .hook = Hook::MixinFill, .page_vt = 0x8204ECF8, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "CAW slot browser: navigator list (pickers_sdk.h)"},
    {.name = "pickers_nav_overlay", .hook = Hook::MixinFill, .page_vt = 0x8204EF58, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "launcher overlay 11023: navigator list (pickers_sdk.h)"},
