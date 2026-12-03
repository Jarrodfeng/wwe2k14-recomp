// finisher: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_FINISHER (docs\research\s114\MS_FINISHER.md, on S111 HOVERFIN); the facts and the adapter are src\mouse_rules\finisher.h.
    // Finisher EDIT list (seq 26 state 6): row page+48 (0..9), column page+64 = the page of ten (23 pages); item = column x 10 + row
    // (sub_82276930). Only the current page's ten rows are on screen, so the column is not a pointer axis (LEFT / RIGHT page it).
    // Row k is element 57 + k of the row-list widget's layout [[page+424]+16] (sub_8292C2B0; highlight sub_8292BB10 on the mixin row).
    {.name = "finisher_edit", .hook = Hook::MixinFill, .page_vt = wwe2k14::mouse_finisher::kEditVtable, .page_off = 28, .row = kMixinRow,
     .col = kNoAxis, .item_stride = 10, .pad_table = true, .cells = Cells{.layout_off = wwe2k14::mouse_finisher::kWidgetLayout,
     .first = wwe2k14::mouse_finisher::kEditRowFirst, .settled = true, .layout_via = wwe2k14::mouse_finisher::kEditWidget},
     .note = "rects: elements 57..66 of [[page+424]+16], drawn boxes"},
    // The EDIT list's accept menu (sub_82277408 builds it at [page+292], ctor sub_82276F30): its own mixin at +28, three rows, row k =
    // element 374 + k of its layout [menu+396] (sub_822764B8 / sub_822765C0).
    {.name = "finisher_edit_menu", .hook = Hook::MixinFill, .page_vt = wwe2k14::mouse_finisher::kMenuVtable, .page_off = 28,
     .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = wwe2k14::mouse_finisher::kMenuLayout, .first = wwe2k14::mouse_finisher::kMenuRowFirst, .settled = true},
     .note = "rects: elements 374..376 of [menu+396], drawn boxes"},
    // Finisher editor (state 10): the column is the step cursor (page+64) of page+68 = steps + 1 (sub_82278500). The timeline object
    // [0x836F2B78] draws column c as element 273 + c and the last column (the end cell) as 283, in its layout [T+116] (sub_822834C0 /
    // sub_822835A0 / sub_822836E0): the adapter picks the end cell.
    {.name = "finisher_editor", .hook = Hook::MixinFill, .page_vt = wwe2k14::mouse_finisher::kEditorVtable, .page_off = 28, .row = kNoAxis,
     .col = kMixinCol, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = wwe2k14::mouse_finisher::kTimelineLayout,
     .first = wwe2k14::mouse_finisher::kStepFirst, .row_step = 0, .col_step = 1, .settled = true,
     .layout_global = wwe2k14::mouse_finisher::kTimeline},
     .note = "rects: elements 273 + c, the last column 283, of [[0x836F2B78]+116], drawn boxes",
     .adapter = &wwe2k14::mouse_finisher::kEditorAdapter},
    // The editor's two-choice page (sub_8227A150 builds it at [page+292], ctor sub_82279930): 2 rows, row k = element 370 + k of
    // [page+396]; the highlight follows P+424, which each UP / DOWN flips (sub_82278980 / sub_82278A08): the adapter reads it.
    {.name = "finisher_choice", .hook = Hook::MixinFill, .page_vt = wwe2k14::mouse_finisher::kChoiceVtable, .page_off = 28,
     .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = wwe2k14::mouse_finisher::kChoiceLayout, .first = wwe2k14::mouse_finisher::kChoiceFirst, .settled = true},
     .note = "rects: elements 370 / 371 of [page+396], drawn boxes", .adapter = &wwe2k14::mouse_finisher::kChoiceAdapter},
    // S114 SMALLS: the editor's character list (vt 0x82004610, finisher.h kListVtable): the mixin row (the item) over page+52 items, 17
    // shown from the top page+536 (the adapter); visible row s = element 153 + s of [page+396] (CAFI); LB / RB indicators 111 / 112.
    {.name = "finisher_char_list", .hook = Hook::MixinFill, .page_vt = wwe2k14::mouse_finisher::kListVtable, .page_off = 28,
     .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = wwe2k14::mouse_finisher::kListLayout, .first = wwe2k14::mouse_finisher::kListRowFirst,
     .lb_element = wwe2k14::mouse_finisher::kListLb, .rb_element = wwe2k14::mouse_finisher::kListRb, .settled = true},
     .note = "rects: elements 153..169 of [page+396] (CAFI), drawn boxes; LB / RB 111 / 112",
     .adapter = &wwe2k14::mouse_finisher::kListAdapter},
