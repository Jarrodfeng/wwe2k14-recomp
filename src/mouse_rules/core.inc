// core: the S111 rows of kRules (moved here by S114 MOUSECORE; format: src\mouse_mixin_page_rules.h, one Rule per row, each
// ending with a comma). Offsets are from the filled object (the mixin: page + 28 / 44).
    // (S114 MS_FINISHER: the two finisher rows moved to src\mouse_rules\finisher.inc.)
    // Moveset CATEGORIES (sub_829D6200): row page+48, 14 rows, wrap on. Row k is element 776 + k of the layout at page+636 [C, ROWRULE:
    // sub_829D6200 shows 776 + k for k < 14 through the getter wrapper sub_829D7BB8 (r3 = [page+636]) and stores 14 as the row count;
    // sub_829D4D38 colours [page+48] + 776]. All 14 rows are on screen (no scroll): each row's box is the game's own draw of it.
    // The row's band is element 759 + k (MnLayHD p23/7000 record 80 `beta|_01..14`: a 512 x 24 sprite at the label's own y, the
    // panel's full width, alpha 0.137, drawn behind the label; rows 10 / 11 are 4 px apart: `beta|_red`).
    {.name = "moveset_categories", .hook = Hook::MixinFill, .page_vt = 0x820556A0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 636, .first = 776, .settled = true, .band_first = 759},
     .note = "rects: bands 759..772 (labels 776..789), drawn boxes"},
    // Create-an-Arena category list (a tab's rows: STAGE DISPLAY / MINI-TRON / ... / EDIT LAYERS). Not a page of its own: the editor
    // host H (vt 0x821B7CF8, ctor sub_83374400) takes UP / DOWN through its OWN mixin at H+28 (vt 0x821B7C20: the shared tick /
    // dispatch / move / fill), row H+48. Its post-move sub_83375888 dispatches on the state H+264: in kArenaListStates it copies the row
    // to the list object L = [H+884] (L+156; vt 0x821B8870, sub_83389F70) and redraws it (sub_8338A308: rows k < 10 are elements
    // 333 + k of L's layout [L+32]). At most ten fixed rows, no scroll. In the other states the row is another list's. The row's
    // band is element 323 + k (MnLayHD p24/7000 record 124 `beta|_01..10`: a 380 x 24 sprite at the label's own y).
    {.name = "arena_categories", .hook = Hook::MixinFill, .page_vt = 0x821B7CF8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 32, .first = 333, .lb_element = 303, .rb_element = 304,
     .settled = true, .layout_via = 884, .band_first = 323}, .note = "rects: bands 323..332 (labels 333..342) of [[H+884]+32], drawn boxes",
     .gate_off = 264, .gate_states = kArenaListStates},
    // (S114 MS_ENTRANCE: the two entrance first-page rows moved to src\mouse_rules\entrance.inc; the editor's press path is
    // src\mouse_rules\entrance_sdk.h.)
    // S111 FIXSTORY: the game's message box [0x839294BC] (vtable 0x82047548, ctor sub_82920CF0) as a list, kinds 4 / 5: its mixin at
    // +28 (vtable 0x82047470, stored by the same ctor: dispatch sub_823BC8C0, move sub_823BC968, fill sub_823BD788, A = slot 22).
    // sub_8291FEF8 sets row +48 = 0, rows +52 = the row count +1804, wrap +56 = 1, rows on +60 = 1; every other kind (the YES / NO
    // kinds 2 / 3 included) leaves the rows 0, so it has no cell here. Row k's text is element 138 + k of the layout [box + 1960]
    // (sub_82920A40, kinds 4 / 5); its box is the game's draw of it (no band read: the label's own box). The Create-A-Story welcome
    // (SKIP TUTORIAL / TUTORIAL, sub_82A80B28 case 0) is one.
    // S114 (front-end lane, docs\research\s114\MS_FRONTEND.md): the row holds only for the list kinds 4 / 5 (the kind word box + 1800),
    // so a family row for the YES / NO kinds 2 / 3 of the same box is found.
    {.name = "message_box_list", .hook = Hook::MixinFill, .page_vt = 0x82047548, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 1960, .first = 138, .settled = true},
     .note = "rects: labels 138 + k of [box + 1960], drawn boxes", .gate_off = 1800, .gate_states = (1ull << 4) | (1ull << 5)},
