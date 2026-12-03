// matchsetup: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 MS_MATCHSETUP: the Match Type picker (sub_828972E8: the page is its own mixin, at +0): row +20 / count +24 / wrap +28 /
    // on +32 (sub_82897A18); row k is element 133 + k of the layout held by the global [[0x839294B4] + 120] (sub_82897898 r4 = 1);
    // A goes deeper or picks (sub_82897D60), B goes up (sub_82897E18). The left column (121 + k) is the level above: not a cell.
    {.name = "match_type_picker", .hook = Hook::MixinFill, .page_vt = 0x8203CC80, .page_off = 0, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 120, .first = 133, .settled = true, .layout_global = 0x839294B4},
     .note = "labels 133 + k of [[0x839294B4] + 120], drawn boxes"},
    // S114 MS_MATCHSETUP_B: the Tournament setup screen (page 0x8203E918, mixin +28): six rows, count 6 / wrap on (sub_828AC2F0);
    // row k's label is element 982 + k of [page + 276] (sub_828AC1A8, table 0x8203E7E4). Rows 0..4 step their value with LEFT /
    // RIGHT (the mixin's slot 24 sub_828AC5E8 reads the press word; row 5 = Accept takes none); A on rows 0..4 accepts the whole
    // setup (page slot 6 sub_828AB7B0). So the cells are the always-drawn value texts 988 + k (table 0x8203E7FC) of rows 0..4 (a click
    // there selects the row: S114 ARROWS) and the Accept label 987 for row 5 (matchsetup.h TournamentSetupElement); a value row's label
    // is no cell. S114 ARROWS: the arrows are 968 / 969, the children of the cursor set corsorSet 993 + k that slot 24 shows on the
    // selected row only (sub_828AC5E8, table 0x8203E814): one pair the rows share.
    {.name = "tournament_setup", .hook = Hook::MixinFill, .page_vt = 0x8203E918, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 276, .first = 988, .settled = true},
     .note = "values 988 + k (rows 0..4), Accept label 987 (row 5) of [page + 276], drawn boxes; arrows 968 / 969",
     .adapter = &matchsetup::kTournamentSetup, .value = Value{.left = 968, .right = 969, .rows = 0x1F}},
    // The tournament's pick list (page 0x820406C8, mixin +28; built by the two-list page's slot 12 sub_828AA7E8): count = the list's
    // size + 1, wrap on (sub_828B6898); row k is element 1045 + k of [page + 276] (sub_828B67F8).
    {.name = "tournament_pick_list", .hook = Hook::MixinFill, .page_vt = 0x820406C8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 276, .first = 1045, .settled = true},
     .note = "labels 1045 + k of [page + 276], drawn boxes"},
    // The tournament results (page 0x8203E520, mixin +28; S111 HOVERTOURN): no cursor; A = EXIT (sub_828A9B70). A click anywhere =
    // A once; a hover aims nothing.
    {.name = "tournament_results", .hook = Hook::MixinFill, .page_vt = 0x8203E520, .page_off = 28, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "no cursor: a click anywhere = A (EXIT)", .whole_screen = true},
    // S114 SELECTPICK: the superstar select screen's option pop-ups after a pick (unit 9783; src\mouse_rules\matchsetup_popup.h). Each
    // pop-up's own mixin takes the input (its opener enables it; its slot 22 is the A), so each row's filled object is the pop-up
    // itself. Jarrod's rule: a click inside the options changes them, a click anywhere else is the pop-up's A (accept_elsewhere, or a
    // whole-screen row where no option is a cell yet).
    // The list pop-up (sub_82892E20: USER / COM, CHAMPION / CHALLENGER, ATTIRES / CROWD SIGNS, EASY / ADVANCED CREATION): row k = its
    // label, part 3 + k; a click on it walks there and presses A.
    {.name = "select_popup_list", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupListVt, .page_off = 0, .row = kMixinRow,
     .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = matchsetup::kPopupLayout, .first = matchsetup::kListFirstLabel, .row_step = 1, .settled = true, .remap = kRemapIndex},
     .note = "labels: parts 3 + k of the pop-up's element (matchsetup_popup.h ListPopupElement); off them = A",
     .adapter = &matchsetup::kListPopup, .accept_elsewhere = true},
    // YES / NO (sub_82892888): column k = part 6 + k; a click walks LEFT / RIGHT there and presses A.
    {.name = "select_popup_yesno", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupYesNoVt, .page_off = 0, .row = kNoAxis,
     .col = kMixinCol, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = matchsetup::kPopupLayout, .first = matchsetup::kYesNoFirstLabel, .row_step = 0, .col_step = 1, .settled = true, .remap = kRemapIndex},
     .note = "YES / NO: parts 6 / 7 of the pop-up's element (matchsetup_popup.h YesNoPopupElement); off them = A",
     .adapter = &matchsetup::kYesNoPopup, .accept_elsewhere = true},
    // The attire chooser (sub_82892C18): the value text on screen (part 6 at column 0, else part 7) is the cell (a click on it selects
    // only: S114 ARROWS); its arrows, parts 3 / 4, = one LEFT / RIGHT (the post-move sub_828917E8 sets the attire); no axis is walked,
    // a click elsewhere = A.
    {.name = "select_popup_attire", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupAttireVt, .page_off = 0, .row = kNoAxis,
     .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = matchsetup::kPopupLayout, .first = matchsetup::kAttireZeroText, .row_step = 0, .settled = true, .remap = kRemapIndex},
     .note = "attire value: part 6 / 7, arrows parts 3 / 4 (matchsetup_popup.h AttirePopupElement / AttireArrowElement); elsewhere = A",
     .adapter = &matchsetup::kAttirePopup, .value = Value{.left = matchsetup::kAttireArrowL, .right = matchsetup::kAttireArrowR, .rows = 1},
     .accept_elsewhere = true},
    // The pop-ups whose options are not cells yet (docs\research\s114\SELECTPICK.md Not settled): a click anywhere = their A.
    {.name = "select_popup_bcf8", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupBcf8Vt, .page_off = 0, .row = kNoAxis,
     .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "whole screen: A (sub_828919E0)",
     .whole_screen = true},
    // S114 MATCHSETUPREST: the finisher pop-up's LB / RB (attire) and LT / RT (finisher count) glyphs are one press each
    // (matchsetup_popup.h FinisherPopupTab); anywhere else = its A.
    {.name = "select_popup_bed8", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupBed8Vt, .page_off = 0, .row = kNoAxis,
     .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = matchsetup::kPopupLayout, .settled = true, .remap = kRemapIndex},
     .note = "glyphs: LB / RB / LT / RT = one press (matchsetup_popup.h FinisherPopupTab); elsewhere = A (sub_82893210)",
     .adapter = &matchsetup::kFinisherPopup, .whole_screen = true},
    {.name = "select_popup_child", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupChildVt, .page_off = 0, .row = kNoAxis,
     .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
     .note = "whole screen: A (sub_828907F0, the 0x8203BA40 pop-up's +236)", .whole_screen = true},
    {.name = "select_popup_child2", .hook = Hook::MixinFill, .page_vt = matchsetup::kPopupChild2Vt, .page_off = 0, .row = kNoAxis,
     .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
     .note = "whole screen: A (sub_828907A0, the 0x8203BA40 pop-up's +496)", .whole_screen = true},
    // S114 MATCHSETUPREST: the Match Up picture panel in state 2 (matchsetup.h MatchUpPictureElement); the post-move sub_828713F0
    // cycles the entries on LEFT / RIGHT; other states: no rule (the gate). S114 ARROWS: the panel's group (RRLM group 2, #22..#45)
    // holds no arrow glyph, so it is a value row with no control (StepsWhenSelected, S114 ARROWS review): the panel has no cursor to
    // select first, so a click on the picture is one RIGHT (the next entry); the pad's LEFT / RIGHT cycle it both ways.
    {.name = "matchup_picture", .hook = Hook::MixinFill, .page_vt = matchsetup::kMatchUpVt, .page_off = 44, .row = kNoAxis, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = matchsetup::kMatchUpLayout, .first = matchsetup::kMatchUpPicture, .row_step = 0, .settled = true, .layout_global = matchsetup::kMatchUpLayoutHolder},
     .note = "picture: the shown one of elements 22 / 23 / 24 of [[0x839294B4] + 64]; no arrows drawn: a click = RIGHT (state 2)",
     .gate_off = matchsetup::kMatchUpState, .gate_states = 1ull << 2, .adapter = &matchsetup::kMatchUp, .value = Value{.rows = 1}},
