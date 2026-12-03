// cas_misc: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 CASMISC (docs\research\s114\CASMISC.md): the two LETTERING pages of unit 26133 (cas_misc.h StyleCell / PartCell).
    {.name = "cas_lettering_style", .hook = Hook::MixinFill, .page_vt = 0x821C0AF8, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 948, .first = 0, .settled = true},
     .note = "CAS lettering style: 5-column items 1225+i, DELETE 1265, CONTINUE 1266", .adapter = &cas_misc::kStyleAdapter},
    {.name = "cas_lettering_parts", .hook = Hook::MixinFill, .page_vt = 0x821C0C88, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 940, .first = 0, .settled = true},
     .note = "CAS lettering parts: 5 columns, 7 rows from the top row, 1316+k (kind 53: 1414+k)", .adapter = &cas_misc::kPartAdapter},
// Unit 25943's page (0x821BB7C8) is a CAS list subclass: its slot 44 tails to the list row draw sub_833DE120 and slot 46 is the
// list's hide pass sub_833DE228, so row k = bar [P+948] + k (cas_grids.h ListBar, the item / preset / attire pages' rule).
    {.name = "cas_list_25943", .hook = Hook::MixinFill, .page_vt = 0x821BB7C8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS list page of unit 25943: bars [P+948]+k", .adapter = &cas_grids::kListBarAdapter},
// Unit 26175's 13-row pick page (0x821C1BB8): rows 13 (sub_8340DD40), row k's text 2417 + k coloured at the cursor (sub_8340C9F8);
// the column is the page of 13 (LEFT / RIGHT turn it: its post-move sub_8340DF70 refills): the wheel turns the page.
    {.name = "cas_pick13", .hook = Hook::MixinFill, .page_vt = 0x821C1BB8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2417, .row_step = 1, .settled = true},
     .note = "CAS 13-row pick page (unit 26175): texts 2417+k, LEFT / RIGHT page", .wheel_pages = true},
// Unit 25958's count page (0x821BBD90): ONE box (record 326 Edit_PointList, elements 2532..2534) whose count text follows the column
// (2 columns, wrap: ctor sub_833C6750; post-move sub_833C5570): no cell; the wheel steps the column (RIGHT / LEFT).
    {.name = "cas_points_columns", .hook = Hook::MixinFill, .page_vt = 0x821BBD90, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "CAS count page (unit 25958): the wheel steps the column",
     .wheel_pages = true},
// The logo placement tool (unit 26139, 0x821C1370): registers so the stepper notes that it has the input; no cells: its pointer code
// is the family hook (cas_misc_sdk.h: drag = move presses, wheel = size presses).
    {.name = "cas_logo_place", .hook = Hook::MixinFill, .page_vt = 0x821C1370, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656}, .note = "CAS logo placement tool (cas_misc_sdk.h)"},
// S114 CASPAGES2 (docs\research\s114\CASPAGES2.md): the LAYER list page (unit 26079, 0x821BEC70; cas_misc.h LayerCell / LayerTarget):
// 16 drawn rows from the top record, each meaning the cursor row that selects its record. Only in the page's mode 0 (P+960 = 0: its
// per-frame pass sub_833E64B8 runs the browse legends there); mode 7 turns held UP / DOWN into a layer move (mixin slot 37
// sub_833E0928), the other modes wait on a message box or apply.
    {.name = "cas_layer_list", .hook = Hook::MixinFill, .page_vt = 0x821BEC70, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS layer list (unit 26079): 16 rows from the top record, frames by kind", .gate_off = 960, .gate_states = 1,
     .adapter = &cas_misc::kLayerAdapter},
// Unit 26175's third page (0x821C1EE8; cas_misc.h Pick3Cell): row texts by its kind (answers + ACCEPT, or 16 items a page); the
// column is the page: the wheel turns it.
    {.name = "cas_pick_kinds", .hook = Hook::MixinFill, .page_vt = 0x821C1EE8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "CAS pick page by kind (unit 26175): row texts by kind, LEFT / RIGHT page", .adapter = &cas_misc::kPick3Adapter,
     .wheel_pages = true},
// Unit 26047's three-row colour page (0x821BCD48, built by sub_833D1890): rows 0..2 = texts 37..39 (sub_833D1818 sets them,
// sub_833D1670 tints the cursor row); cursor = the mixin's row of 3. With P+936 set its mixin slot 35 sub_833D1400 refuses the
// action on rows 1 / 2 (the game's own answer to the click's A).
    {.name = "cas_colour3_26047", .hook = Hook::MixinFill, .page_vt = 0x821BCD48, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 37, .row_step = 1, .settled = true},
     .note = "CAS three-row colour page (unit 26047): texts 37..39"},
