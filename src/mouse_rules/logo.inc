// logo: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_LOGO (src\mouse_rules\logo.h holds the facts): CREATIONS > LOGO's slot grid, 2 x 5 a page. A walk never crosses the column
// wrap (edge_paging): the game turns the page there; the pointer aims at the page on screen.
{.name = "logo_grid", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_logo::kGridVtable,
 .page_off = ::wwe2k14::mouse_logo::kGridMixinOff, .row = kMixinRow, .col = kMixinCol, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_logo::kPaintLayout, .first = ::wwe2k14::mouse_logo::kGridFirst,
 .row_step = ::wwe2k14::mouse_logo::kGridRowStep, .col_step = ::wwe2k14::mouse_logo::kGridColStep, .settled = true,
 .layout_via = ::wwe2k14::mouse_logo::kGridPaintPage}, .note = "rects: frames 9..18 of [[grid+308]+44] (PTLI), drawn boxes",
 .edge_paging = true},
// S114 MOUSECORE3 (from PAINTMENUS): the Paint Tool's tools panel (4 x 3, row 3 = ACCEPT) and LT side menu (6 rows), elements of
// PTLI [[[0x839BFC8C] + 8] + 44] (src\mouse_rules\logo.h holds the facts).
{.name = "logo_tools_panel", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_logo::kToolsVtable,
 .page_off = ::wwe2k14::mouse_logo::kToolsMixinOff, .row = kMixinRow, .col = kMixinCol, .item_stride = 0, .pad_table = true,
 .cells = ::wwe2k14::mouse_logo::kToolsCells,
 .note = "rects: tools 150 + 3 row + col, ACCEPT 149 of PTLI [[[0x839BFC8C]+8]+44], drawn boxes",
 .adapter = &::wwe2k14::mouse_logo::kToolsAdapter},
{.name = "logo_side_menu", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_logo::kSideVtable, .page_off = 0, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = ::wwe2k14::mouse_logo::kSideCells,
 .note = "rects: rows 205 + k of PTLI [[[0x839BFC8C]+8]+44], drawn boxes"},
// S114 PAINTMENUS: SELECT CANVAS SIZE (128 / 256): two wrapping rows, the whole band takes the mouse.
{.name = "logo_canvas_size", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_logo::kSizeVtable,
 .page_off = ::wwe2k14::mouse_logo::kSizeMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_logo::kPaintLayout, .first = ::wwe2k14::mouse_logo::kSizeFirst, .settled = true,
 .layout_via = ::wwe2k14::mouse_logo::kSizePaintPage, .band_first = ::wwe2k14::mouse_logo::kSizeBandFirst},
 .note = "rects: labels 117 / 118, bands 115 / 116 of [[page+288]+44] (PTLI record 180), drawn boxes"},
// S114 PAINTMENUS: the text tool's font picker, 4 x 5.
{.name = "logo_font_picker", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_logo::kFontVtable,
 .page_off = ::wwe2k14::mouse_logo::kFontMixinOff, .row = kMixinRow, .col = kMixinCol, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_logo::kFontLayout, .first = ::wwe2k14::mouse_logo::kFontFirst,
 .row_step = ::wwe2k14::mouse_logo::kFontRowStep, .col_step = ::wwe2k14::mouse_logo::kFontColStep, .settled = true},
 .note = "rects: cells 288 + 5 row + col of [page+308] (PTLI), drawn boxes"},
