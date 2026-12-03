// arena: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 ARENA (docs\research\s114\ARENA.md): the Create-an-Arena part placement preview (unit 25724, page vt 0x821B83A0, mixin +140 vt
// 0x821B82C8): 15 animated 3-D previews of the part, no cursor (nothing reads the mixin's row / column). A (mixin slot 22 sub_833815A8)
// sets page+360; the arena controller (sub_83378DF8) places the part and closes the preview once the previews are up; B is the global
// right click. So the screen is ONE cell: a click anywhere = its A.
{.name = "caa_part_placement", .hook = Hook::MixinFill, .page_vt = 0x821B83A0, .page_off = 140, .row = kMixinRow, .col = kNoAxis,
 .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "A places the part", .whole_screen = true},
// S114 TABSTRIP (docs\research\s114\TABSTRIP.md, from ARENA): the stage / venue picker's 5-tab bar (ctor sub_8338DBE8: page vt
// 0x821B8FB0, mixin vt 0x821B8ED8 at +140): the mixin column of 5, wrapping; its post-move sub_8338DB08 redraws the lit tab
// (sub_8338D958), so the column IS the tab; tab k = element 237 + k of [page+32]. The mixin's A is empty: a click is the walk.
{.name = "arena_tab_bar", .hook = Hook::MixinFill, .page_vt = 0x821B8FB0, .page_off = 140, .row = kNoAxis, .col = kMixinCol,
 .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 32, .first = 237, .row_step = 0, .col_step = 1, .settled = true},
 .note = "rects: tabs 237 + k of [page+32]"},
