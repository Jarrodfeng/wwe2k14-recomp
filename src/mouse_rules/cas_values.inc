// cas_values: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_CAS_VALUES / CASHELD: the CAS ATTRIBUTES page (ctor sub_833F4158): 15 rows (14 attributes + ACCEPT), wrap on; row k is
    // label 2197 + k of [page + 656] (the highlight sub_833F3C88) across its band 2151 + k (CASI group 202 beta|_01..15). Value rows
    // 0..13: byte page + 952 + k, stepped by the page only from the mixin's HELD word +60 (sub_833F43B8), clamped by the game to
    // 1 .. the class cap (sub_827D9E28 / sub_827D88A0: never above 100). S114 ARROWS: the arrows are 726 / 727, the two children of
    // the row's cursor set corsor_set2 2183 + k, which the highlight shows on the cursor row only (sub_833F3C88 +204..+23C, table
    // 0x821BFF7C): one pair the rows share. The gauges (group 7 + k: a click sets the value there) are the family hook's
    // (cas_values_gauge_sdk.h).
    {.name = "cas_attributes", .hook = Hook::MixinFill, .page_vt = 0x821C0098, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2197, .settled = true, .band_first = 2151},
     .note = "labels 2197 + k across bands 2151 + k of [page + 656], drawn boxes; values: held, arrows 726 / 727 (cursor row)",
     .value = Value{.word = 952, .size = 1, .word_step = 1, .min = 1, .max = 100, .left = 726, .right = 727, .rows = 0x3FFF, .held = true}},
    // The CAS HIT POINT RATIO page (ctor sub_833F3440): HEAD / BODY / ARMS / LEGS + ACCEPT, wrap on; row k is label 2281 + k
    // (sub_833F2C18) across its band 2270 + k (CASI group 203). Value rows 0..3: byte page + 948 + k (row table 0x821BFCA4 = 0..3),
    // held word only, clamped by the game to 15 .. 55 (sub_833F3690). S114 ARROWS: row k's arrows are 728 + 2k / 729 + 2k (tables
    // 0x821BFCE8 / 0x821BFCF8), shown on the cursor row only (sub_833F2C18 +1E8..+2C4).
    {.name = "cas_hp_ratio", .hook = Hook::MixinFill, .page_vt = 0x821BFDE8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2281, .settled = true, .band_first = 2270},
     .note = "labels 2281 + k across bands 2270 + k of [page + 656], drawn boxes; values: held, arrows 728 + 2k / 729 + 2k",
     .value = Value{.word = 948, .size = 1, .word_step = 1, .min = 15, .max = 55, .left = 728, .right = 729, .arrow_step = 2, .rows = 0xF, .held = true}},
    // S114 CASREST (docs\research\s114\CASREST.md; constants / adapter: cas_values_rest.h). ABILITIES (page sub_833F5780): one mixin,
    // two lists by the mode word +936 (sub_833F5350). Mode 0: six rows, label 2088 + k (row 5 = ACCEPT 2093) across band 2071 + k.
    {.name = "cas_abilities_list", .hook = Hook::MixinFill, .page_vt = 0x821C0228, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2088, .settled = true, .band_first = 2071},
     .note = "labels 2088 + k across bands 2071 + k of [page + 656], drawn boxes (mode 0)",
     .gate_off = ::wwe2k14::cas_values_rest::kAbilityMode, .gate_states = ::wwe2k14::cas_values_rest::kAbilityList},
    // Mode 1: the 2 x 5 picker, cell (c, r) = 2128 + 5 r + c (sub_833F55B8 sets 2 rows / 5 columns and record [page + 448] = 344).
    // Only the CURSOR cell is drawn (sub_833F5350 sets +144 on every dummy 2128 + k, sub_833F5250 clears it on [page + 944] alone):
    // the other cells take the box the layout places them in under record [page + 448] (S114 PLACEBOX, Cells::placed_record).
    {.name = "cas_abilities_grid", .hook = Hook::MixinFill, .page_vt = 0x821C0228, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 656, .first = 2128, .row_step = 5, .col_step = 1, .settled = true, .band_first = -1, .placed_record = 448},
     .note = "icons 2128 + 5 row + column of [page + 656]: the drawn box (cursor cell), else placed under record [page + 448] (mode 1)",
     .gate_off = ::wwe2k14::cas_values_rest::kAbilityMode, .gate_states = ::wwe2k14::cas_values_rest::kAbilityGrid},
    // The SLIDER overlay (ctor sub_833E9678): row k label 2027 + k across band 2018 + k (record 338; kind 28 draws record 337: gated off).
    // Values: slot 16 sub_833E9140 steps on the PRESS word (+56) LEFT / RIGHT; value k = signed word +1160 + 4k in [+1232] .. [+1228];
    // S114 ARROWS: the arrows are 724 / 725, the children of the row's cursor set corsor_set1 (cas_values_rest.h kSlider). S114
    // PLACEBOX: the gauge's track is the bar (a click / drag = the value there): row k's track = its fill [page + 980 + 4k] - 2
    // (cas_values_rest.h kSlider), placed under record [page + 448].
    {.name = "cas_slider_overlay", .hook = Hook::MixinFill, .page_vt = 0x821BEE28, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 656, .first = 2027, .row_step = 1, .col_step = 0, .settled = true, .band_first = 2018, .placed_record = 448},
     .note = "labels 2027 + k across bands 2018 + k of [page + 656], drawn boxes; values: press, gauge track (placed) and arrows 724 / 725",
     .gate_off = ::wwe2k14::cas_values_rest::kSliderKind, .gate_states = ::wwe2k14::cas_values_rest::kSliderKinds,
     .adapter = &::wwe2k14::cas_values_rest::kSlider,
     .value = Value{.word = 1160, .size = 4, .is_signed = true, .word_step = 4, .min_off = 1232, .max_off = 1228, .bar = 134, .left = ::wwe2k14::cas_values_rest::kSliderArrowL, .right = ::wwe2k14::cas_values_rest::kSliderArrowR, .rows = 0xFF}},
    // The EDIT LAYERS overlay (ctor sub_833E3B18): 3 rows, label 114 + k (sub_833E04B0) across band 97 + k (record 327).
    {.name = "cas_edit_layers", .hook = Hook::MixinFill, .page_vt = 0x821BEAE0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 114, .settled = true, .band_first = 97},
     .note = "labels 114 + k across bands 97 + k of [page + 656], drawn boxes"},
    // The part edit page S (sub_83406F28): row k = element [S + 1108] + k (the adapter); only while no stage runs (S+952 = 0).
    {.name = "cas_part_edit", .hook = Hook::MixinFill, .page_vt = 0x821C1580, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 0, .settled = true},
     .note = "labels [page + 1108] + k of [page + 656] (adapter), drawn boxes; stage 0 only",
     .gate_off = ::wwe2k14::cas_values_rest::kEditStage, .gate_states = ::wwe2k14::cas_values_rest::kEditIdle,
     .adapter = &::wwe2k14::cas_values_rest::kEditRows},
    // 26054's option pop-up (ctor sub_833DA780): 4 rows, label 2656 + k (sub_833DA300), one shared backing box (no row band).
    {.name = "cas_option_list4", .hook = Hook::MixinFill, .page_vt = 0x821BDE98, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2656, .settled = true},
     .note = "labels 2656 + k of [page + 656], drawn boxes"},
    // 26056's option pop-up (ctor sub_833DB4E8): its kind +936 picks 2662 + k (0) or 2667 + k (1) (sub_833DAF90).
    {.name = "cas_option_list3", .hook = Hook::MixinFill, .page_vt = 0x821BE028, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2662, .settled = true},
     .note = "labels 2662 + k of [page + 656], drawn boxes (kind 0)", .gate_off = ::wwe2k14::cas_values_rest::kOptionKind,
     .gate_states = ::wwe2k14::cas_values_rest::kOptionThree},
    {.name = "cas_option_list2", .hook = Hook::MixinFill, .page_vt = 0x821BE028, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 656, .first = 2667, .settled = true},
     .note = "labels 2667 + k of [page + 656], drawn boxes (kind 1)", .gate_off = ::wwe2k14::cas_values_rest::kOptionKind,
     .gate_states = ::wwe2k14::cas_values_rest::kOptionTwo},
