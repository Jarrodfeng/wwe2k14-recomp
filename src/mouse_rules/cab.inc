// cab: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_CAB (docs\research\s114\MS_CAB.md): Create a Championship's menus. Each page's mixin is at +28 (cursor +48, rows +52, wrap
// +56); its rows are elements of the CABI layout [[0x839294B4] + 48] (sub_833467C0), drawn boxes.
// DESIGN main menu (sub_83337690 / sub_833453A8): 6 rows on a stock belt, 8 on a created one; elements by the adapter.
{.name = "cab_design", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kDesignPage, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 269, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 269 + k / 307 + k of the CABI layout",
 .adapter = &::wwe2k14::mouse_cab::kDesign},
// The title's info page (sub_83340910 / sub_83347940): rows 1064 + k, 7 rows. Rows 3-5 (the belt's three yes / no properties)
// flip on LEFT / RIGHT (sub_83337958) and do nothing on A (sub_8333CD90). S114 ARROWS: the page draws no arrow pair, only one cursor
// mark (Custom_corsor 1098 + the cursor row, sub_83347940 +37C..+424), so these value rows take no arrow click: a click on a row
// selects it, a click on the selected row flips it (one RIGHT: StepsWhenSelected, S114 ARROWS review); the pad's LEFT / RIGHT too.
{.name = "cab_info", .hook = Hook::MixinFill, .page_vt = 0x821B5078, .page_off = 28, .row = kMixinRow, .col = kNoAxis, .item_stride = 0,
 .pad_table = true, .cells = Cells{.layout_off = 48, .first = 1064, .settled = true, .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder},
 .note = "rects: 1064 + k of the CABI layout", .value = Value{.rows = (1ull << 3) | (1ull << 4) | (1ull << 5)}},
// RING ANNOUNCEMENT (sub_8333B3D0 / sub_83348008): six word rows and ACCEPT, elements by the adapter.
{.name = "cab_ring", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kRingPage, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 1125, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 1125 + k, ACCEPT 1131 of the CABI layout",
 .adapter = &::wwe2k14::mouse_cab::kRing},
// The two-row popup before the base pick (sub_83339728 / sub_83348580): rows 249 + k.
{.name = "cab_base_popup", .hook = Hook::MixinFill, .page_vt = 0x821B3F40, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 249, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 249 + k of the CABI layout"},
// The plate pick (sub_8333D3E0 / sub_83349388: FRONT / LEFT / RIGHT PLATE) and the layer actions (sub_8333ED10 / sub_8334A250:
// EDIT PARTS / MOVE LAYER / REMOVE PARTS): rows 376 + k, 3 rows.
{.name = "cab_plate_pick", .hook = Hook::MixinFill, .page_vt = 0x821B51B0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 376, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 376 + k of the CABI layout"},
{.name = "cab_layer_actions", .hook = Hook::MixinFill, .page_vt = 0x821B57C8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 376, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 376 + k of the CABI layout"},
// LOGOS category list (sub_8333D5F0 / sub_83346318, highlight 401 + cursor: sub_83349730) and a category's part list (sub_83341300,
// [page + 428] + 1 rows; rows 401 + k drawn for k < the count: sub_83349EE8): rows 401 + k.
{.name = "cab_logo_category", .hook = Hook::MixinFill, .page_vt = 0x821B52E8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 401, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 401 + k of the CABI layout"},
{.name = "cab_part_list", .hook = Hook::MixinFill, .page_vt = 0x821B5558, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 401, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 401 + k of the CABI layout"},
// S114 CABHELD (docs\research\s114\CABHELD.md): the pages that read the HELD word +60 in their mixin's slot 24 (the post-move, called
// only after a press moved an axis): held_press presses and holds each direction on one fill. Not carried yet: the title list
// (0x821B4E08: its row draw not found) and the part groups page (0x821B5420).
// The 3 x 3 base picker (sub_83339D10 / sub_83348850): cells 334 + 3 row + col; the wheel steps the column (a page turn at the edges).
{.name = "cab_base_picker", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kBasePickerPage, .page_off = 28,
 .row = ::wwe2k14::mouse_cab::kBasePickerRow, .col = ::wwe2k14::mouse_cab::kBasePickerCol, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = 48, .first = 334, .row_step = 3, .col_step = 1, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 334 + 3 row + col of the CABI layout", .held_walk = true,
 .wheel_pages = true, .held_press = true},
// The value page (sub_8333E3D8 / sub_83348E90): rows 115..119, 121, 122; row 4 steps the value page + 504 (0..255). S114 ARROWS: its
// arrows are 130 / 131, the children of corsor_set1 114, which the highlight shows while the cursor is on row 4 only (sub_83348E90
// +224..+254, +288..+294).
{.name = "cab_value", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kValuePage, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 115, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 115..119, 121, 122 of the CABI layout",
 .adapter = &::wwe2k14::mouse_cab::kValueRows,
 .value = Value{.word = ::wwe2k14::mouse_cab::kValueWord, .size = 4, .max = 255, .left = 130, .right = 131, .rows = 1ull << 4, .held = true},
 .held_press = true},
// EDIT LAYERS (sub_83343318 / sub_8334A768): 18 rows on screen over the menu's scroll top; the shared press move. A layer row is its
// frame layer_waku01 (child 0 of the layer box group 22 + j = element 464 + 5j); a header row draws no frame, so it is no cell.
{.name = "cab_edit_layers", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kEditLayersPage, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = ::wwe2k14::mouse_cab::kEditLayersFrame,
 .row_step = ::wwe2k14::mouse_cab::kEditLayersFrameStep, .settled = true, .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder},
 .note = "rects: layer frames 464 + 5 x on-screen row of the CABI layout (header rows: none)",
 .adapter = &::wwe2k14::mouse_cab::kEditLayers},
// MOVE LAYER (sub_83342300 / sub_8333DA48): no boxed cell; the wheel moves the layer, a click accepts.
{.name = "cab_move_layer", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kMoveLayerPage, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
 .note = "no cells: the wheel moves the layer, a click is the accept", .adapter = &::wwe2k14::mouse_cab::kMoveLayer, .whole_screen = true,
 .held_walk = true, .held_press = true},
// The announcer word picker (sub_8333B618 / sub_83348340): rows 1135 + k, 22 a page; the wheel turns the page.
{.name = "cab_announcer_words", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_cab::kAnnouncerPage, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 48, .first = 1135, .settled = true,
 .layout_global = ::wwe2k14::mouse_cab::kLayoutHolder}, .note = "rects: 1135 + k of the CABI layout", .held_walk = true,
 .wheel_pages = true, .held_press = true},
