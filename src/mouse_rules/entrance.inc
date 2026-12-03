// entrance: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_ENTRANCE (docs\research\s114\MS_ENTRANCE.md). The editor's pages (class 0x821B5D30) are no rows: their in-match widget
// is pressed at its own fill by src\mouse_rules\entrance_sdk.h (family hook row entrance_editor).
    // First list page (ctor sub_8226B048): the mixin at page+44, row page+64 of page+68 items (4: SUPERSTARS / DLC / CREATED
    // SUPERSTARS / CREATED ENTRANCES), wrap on. Its list object at page+272 draws shown row k as label element 12 + k of the list's
    // layout [page+276] (sub_8226C380 / sub_8226E3F0 / sub_8226D9C8); 4 shown rows = 4 items, so no scroll.
    {.name = "entrance_first_a", .hook = Hook::MixinFill, .page_vt = 0x82003250, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 276, .first = 12, .settled = true},
     .note = "rects: labels 12..15 of [page+276], drawn boxes"},
    // Created-entrance slots (ctor sub_8226A8C8): row page+64 of 70, wrap on. Rects [U]: the slots are drawn through the LSD object
    // registered by sub_829288E8 ([0x839294C4]), not by a list of this page (page+288 is a 3-slot object, vtable 0x82003514).
    {.name = "entrance_first_b", .hook = Hook::MixinFill, .page_vt = 0x82003388, .page_off = 44, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "rects unsettled"},
    // ENTRANCE VIDEO list (unit 12294, story-base object O, vtable 0x8205D670, its mixin at O+28): row O+48 (0..18) of O+52, the
    // column O+64 = the page of 19 (item = column x 19 + row). The draw sub_82A8AC20 shows row k as element 328 + k of [O+280]
    // (hidden past the count) and highlights the row equal to O+48 (sub_82A1B948). Only the current page is on screen: the column
    // is no pointer axis.
    {.name = "entrance_video_list", .hook = Hook::MixinFill, .page_vt = 0x8205D670, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 19, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 328, .settled = true},
     .note = "rects: elements 328..346 of [O+280], drawn boxes"},
