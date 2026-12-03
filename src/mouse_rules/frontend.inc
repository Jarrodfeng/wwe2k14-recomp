// S114 MS_FRONTEND: the front-end family's rows (src\mouse_rules\frontend.h holds the facts; docs\research\s114\MS_FRONTEND.md).
// The game's message box's YES / NO kinds 2 / 3: a row of buttons on the mixin's column words (+36 cursor = box +64, +40 count = box
// +68 = the button count, wrap +44, on +48: sub_8291FEF8); button k's label is element 146 + k of [box + 1960] (sub_82920A40). Gated on
// the box's kind +1800 so the list kinds 4 / 5 stay message_box_list's. A hover walks LEFT / RIGHT (the game's own move: its sound and
// highlight), a click walks and presses A; the box's job reads the answer from the cursor (sub_82920860), so the click answers the
// button clicked.
{.name = "message_box_yesno", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend::kBoxVtable,
 .page_off = ::wwe2k14::mouse_frontend::kBoxMixin, .row = kNoAxis, .col = kMixinCol, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_frontend::kBoxLayout, .first = ::wwe2k14::mouse_frontend::kYesNoLabelFirst, .row_step = 0,
 .col_step = 1, .settled = true}, .note = "rects: labels 146 + k of [box + 1960], drawn boxes",
 .gate_off = ::wwe2k14::mouse_frontend::kBoxKind, .gate_states = ::wwe2k14::mouse_frontend::kYesNoKinds},
// The on-screen keyboard's grid widget (its mixin is the widget): a host row only (no axis, no cell), so the stepper notes the fill
// and the family's pointer code (frontend_sdk.h) finds the widget; the keys are walked there (5 x 15 cells of 56 keys, wide keys).
{.name = "frontend_keyboard", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend::kKbdVtable, .page_off = 0, .row = kNoAxis,
 .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{}, .note = "host only: keys by src\\mouse_rules\\frontend_sdk.h"},
// The CONTROLS help page: a host row only; the wheel scrolls its text through the mixin's held word (frontend_sdk.h).
{.name = "frontend_controls_help", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend::kCtlVtable,
 .page_off = ::wwe2k14::mouse_frontend::kCtlMixin, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
 .note = "host only: the wheel scrolls the text (src\\mouse_rules\\frontend_sdk.h)"},
// S114 SMALLS: the same box's OK-only kinds 0 / 1 (text + OK, no cursor; the Shop's offline notices are kind 0 with B off): a left
// click anywhere is the box's A, as the pad's (frontend.h kOkKinds); a hover selects nothing. The legend's A / B keep their own click
// (mouse_menu.h LegendClick runs first), a right click stays the global back.
{.name = "message_box_ok", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend::kBoxVtable,
 .page_off = ::wwe2k14::mouse_frontend::kBoxMixin, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
 .note = "A anywhere: the OK-only box", .gate_off = ::wwe2k14::mouse_frontend::kBoxKind,
 .gate_states = ::wwe2k14::mouse_frontend::kOkKinds, .whole_screen = true},
