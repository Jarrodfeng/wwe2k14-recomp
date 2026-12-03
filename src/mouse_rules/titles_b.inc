// titles_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 TOURNEY (titles_b.h): the Tournament bracket. 9918 picks a first-round MATCH (each of its two entrants is a cell aiming it);
// only in the page state 6, where its move gate sub_828A9DC8 opens and A (sub_828AA490) ends the pick. 9923 picks an ENTRANT. The
// cells are the entrants' frames: group-form cells (the adapters' group = sub_828A5C48's group, element = the frame child) of the
// front-end layout [[0x839294B4] + 128].
{.name = "tourney_match_pick", .hook = Hook::MixinFill, .page_vt = titles_b_rules::kMatchPickVt, .page_off = 28, .row = kMixinRow,
 .col = kMixinCol, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = titles_b_rules::kBracketLayoutOff, .first = 0,
 .settled = true, .layout_global = titles_b_rules::kBracketLayoutHolder, .group = 0},
 .note = "rects: entrant frames (group sub_828A5C48, child by sub_828A6748 +F3C) of [[0x839294B4] + 128]",
 .gate_off = titles_b_rules::kMatchPickState, .gate_states = 1ull << 6, .adapter = &titles_b_rules::kMatchAdapter},
{.name = "tourney_seat_pick", .hook = Hook::MixinFill, .page_vt = titles_b_rules::kSeatPickVt, .page_off = 28, .row = kMixinRow,
 .col = kMixinCol, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = titles_b_rules::kBracketLayoutOff, .first = 0,
 .settled = true, .layout_global = titles_b_rules::kBracketLayoutHolder, .group = 0},
 .note = "rects: entrant frames (group sub_828A5C48, child by sub_828A6748 +F3C) of [[0x839294B4] + 128]",
 .adapter = &titles_b_rules::kSeatAdapter},
// S114 TOURNEY: the created-title row popup EDIT / COPY / DELETE (3 rows): text lines 24 + k of the title panel's layout
// [[page + 272] + 16] (their measured text boxes: src\ui_box_recorder.h records a text leaf's setter box).
{.name = "title_row_popup", .hook = Hook::MixinFill, .page_vt = titles_b_rules::kRowPopupVt, .page_off = 28, .row = kMixinRow,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 16, .first = 24, .settled = true, .layout_via = 272},
 .note = "rects: text lines 24 + k of [[page + 272] + 16]"},
// S114 TABS2 (docs\research\s114\TABS2.md): the IN-GAME MANUAL pages (no cursor; the IGML layout [page + 264], slot 27 by the base
// load sub_8289DF48). 9809 (page vt 0x8203C540, mixin at +44, record 19): its update sub_828955A0 turns page + 384 on LB (-1, 0 ->
// 13) / RB (+1, 13 -> 0) and closes on B; sub_82895330 lights page dot k = element 72 + k (14 dots); LB / RB labels 70 / 71. The
// wheel turns the page by LB / RB (wheel_strip). The dots go through the element getter sub_823BF6B8 (sub_8226ECA8), as do the
// icons of 9813 below (sub_823C2328): both rows are kRemapKey (TABS2 review).
{.name = "manual_pages_lb_rb", .hook = Hook::MixinFill, .page_vt = 0x8203C540, .page_off = 44, .row = kNoAxis, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .lb_element = 70, .rb_element = 71, .settled = true,
 .remap = kRemapKey}, .note = "LB / RB = 70 / 71, page dots 72 + k of [page + 264]", .strip = Strip{.next = kRb, .prev = kLb, .word = 384,
 .first = 72, .count = 14}, .wheel_strip = true},
// 9813 (page vt 0x8203C738, mixin at +44, record 18): its update sub_82895E58 turns page + 384 on the pad table's RIGHT (+1, 8 -> 0)
// / LEFT (-1, 0 -> 8) of the mixin's pad slot (0x8200F510 + 16 x [page + 56]; its mask sub_82895D70: LEFT / RIGHT, the stick's, B),
// not on LB / RB, and its record has no LB / RB glyph. sub_82895800 draws icon k = element 20 + k (9 icons), the lit frame 11 + k at
// the page. The strip presses the slot's RIGHT / LEFT (StripBits); the wheel one RIGHT / LEFT per notch (wheel_pages).
{.name = "manual_pages_left_right", .hook = Hook::MixinFill, .page_vt = 0x8203C738, .page_off = 44, .row = kNoAxis, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 264, .settled = true, .remap = kRemapKey},
 .note = "icons 20 + k of [page + 264]", .wheel_pages = true, .strip = Strip{.next = kTabRight, .prev = kTabLeft, .word = 384, .first = 20,
 .count = 9}},
