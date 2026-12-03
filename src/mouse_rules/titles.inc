// titles: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_TITLES: the championship select panel (titles.h): a 13-row window over the title list, one title per UP / DOWN. Row k on
    // screen is the band 55 + k (beta|_01..13, the whole 480-wide row) and label 70 + k of the BESL layout [[0x839294B4] + 120]
    // (MnLayHD p15/7000 record 23 DrawBeltSelect, drawn by sub_82863FE0; rows drawn by sub_82863438). The wrap word +28 is not read
    // (wrap off: a direct walk), because the game does not wrap DOWN with fewer than 13 titles. LB 19 / RB 20 (font000|_lb / _rb of the
    // tab bar, shown in mode 3 only): both toggle +25300 there (sub_828646A0).
    {.name = "title_select", .hook = Hook::MixinFill, .page_vt = titles_rules::kSelectVt, .page_off = 0, .row = Axis{.cur = kMRow,
     .count_off = kMRows, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 120,
     .first = 70, .lb_element = 19, .rb_element = 20, .settled = true, .band_first = 55, .layout_global = 0x839294B4},
     .note = "rects: bands 55 + k (labels 70 + k) of [[0x839294B4] + 120], drawn boxes", .adapter = &titles_rules::kSelectAdapter},
    // S114 MS_TITLES: Create a Championship's title lists (titles.h): the stock and the created list widget, mixin at +28, the row is
    // the absolute title (the generic move and wrap), 13 rows on screen from the window W+280. Row k is the band 55 + k / label
    // 70 + k of the panel's layout [[W + 272] + 16] (BESL, DrawBeltSelect drawn by the panel's sub_8289EF10).
    {.name = "title_list_stock", .hook = Hook::MixinFill, .page_vt = 0x8203D8C0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 16, .first = 70, .settled = true, .layout_via = 272,
     .band_first = 55}, .note = "rects: bands 55 + k (labels 70 + k) of [[page + 272] + 16], drawn boxes",
     .adapter = &titles_rules::kListAdapter},
    {.name = "title_list_created", .hook = Hook::MixinFill, .page_vt = 0x8203D9F8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 16, .first = 70, .settled = true, .layout_via = 272,
     .band_first = 55}, .note = "rects: bands 55 + k (labels 70 + k) of [[page + 272] + 16], drawn boxes",
     .adapter = &titles_rules::kListAdapter},
    // S114 TABSTRIP (from TOURNEY): the title page 9819 itself (ctor sub_828962B8: page vt 0x8203C870, mixin vt 0x8203C798 at +28):
    // its LB / RB (mixin slots 14 / 17, sub_82896400) switch the active list widget; LB = element 19, RB = 20 of [[page+292]+16].
    // Its mixin fills beside the list widgets' (the rows above): a SIDE row.
    {.name = "title_page_tabs", .hook = Hook::MixinFill, .page_vt = 0x8203C870, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 16, .lb_element = 19, .rb_element = 20, .settled = true,
     .layout_via = 292}, .note = "LB / RB = elements 19 / 20 of [[page+292]+16]", .side = true},
