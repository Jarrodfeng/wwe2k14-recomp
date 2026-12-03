// universe_d: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 UNIVLISTS: the WWE Universe CHAMPIONSHIPS list (page vt 0x82044AC0, mixin at +28), the title tab of the three-tab
    // container (whose own mixin's A / post-move slots are empty stubs). Mixin row = the title (count page + 1652, wrap, on); four
    // rows shown from the window top page + 1660; row k's title plate 35 + 24k of the layout [page + 1656], its row box 50 + 24k
    // takes the whole row (universe_d.h). A = the game's own: the title's detail page (sub_828ECB00).
    {.name = "universe_championships", .hook = Hook::MixinFill, .page_vt = 0x82044AC0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 1656, .first = 35, .row_step = 24, .settled = true, .band_first = 50,
     .remap = kRemapKey},
     .note = "rects: title plates 35 + 24k (adapter), row boxes 50 + 24k, drawn boxes; keys (the draw's sub_8226ECA8 -> sub_823BF6B8)",
     .adapter = &universe_d::kChampionships},
    // S114 UNIVLISTS: the WWE Universe rivalry history list (page vt 0x82044480, mixin at +28). Mixin row = the entry (count page
    // + 284, no wrap, on); nine rows shown from the list helper's window top page + 35428; row k's date text 500 + k of the layout
    // [page + 37048] (universe_d.h). A does nothing here: its mixin's A slot is the empty stub and sub_828E8200 masks A off (bit
    // 0x10 of page + 80), so a hover moves the selection and the game redraws that entry's detail panel; a click is the same walk
    // (the A the core presses after it is dropped by the mask).
    {.name = "universe_rivalry_history", .hook = Hook::MixinFill, .page_vt = 0x82044480, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 37048, .first = 500, .settled = true, .remap = kRemapKey},
     .note = "rects: date texts 500 + k (adapter), drawn boxes, keys (the draw's sub_823BF6B8); A masked off",
     .adapter = &universe_d::kRivalryHistory},
    // S114 ROWBOX: the WWE Universe PLAY MATCHES card list (page vt 0x82040800, mixin at +28). Mixin row = the match (count W + 116,
    // no wrap, on); three rows shown from the window top W + 112, W = [page + 5900]; each match is its record drawn at a place the
    // card draw computes, so row k's box is the n-th draw of the card background 364 of the layout [W + 20] (universe_d.h CardDraw:
    // n = the matches drawn before it). A = the card's own (sub_828B93D0: play the match / its prompt).
    {.name = "universe_match_cards", .hook = Hook::MixinFill, .page_vt = 0x82040800, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 20, .first = 364, .row_step = 0, .settled = true, .layout_via = 5900,
     .remap = kRemapKey}, .note = "rects: card background 364 of match top + k, its n-th draw this frame (Adapter::draw), keys",
     .adapter = &universe_d::kMatchCards},
    // S114 ROWBOX: the WWE Universe calendar history list (page vt 0x82042638, mixin at +28). Mixin row = the entry (count page +
    // 11188); three rows from the window top page + 4180; row k = draw k of record 108's background 296 of the layout [page + 288].
    // A is the empty stub: a hover / click moves the selection and the game shows that entry's detail.
    {.name = "universe_calendar_history", .hook = Hook::MixinFill, .page_vt = 0x82042638, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 288, .first = 296, .row_step = 0, .settled = true,
     .remap = kRemapKey}, .note = "rects: news card background 296, draw k for screen row k (Adapter::draw), keys; A empty",
     .adapter = &universe_d::kCalendarHistory},
