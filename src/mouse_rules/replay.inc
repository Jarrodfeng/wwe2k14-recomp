// replay: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_REPLAY (src\mouse_rules\replay.h holds the facts; docs\research\s114\MS_REPLAY.md).
// MY WWE > REPLAY: three option rows; a click walks to the row and presses A (the page's A acts on the row, a greyed one as the pad's).
{.name = "replay_main", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_replay::kMainVtable,
 .page_off = ::wwe2k14::mouse_replay::kMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_replay::kMainLayout, .first = ::wwe2k14::mouse_replay::kMainFirst, .settled = true},
 .note = "rects: labels 8..10 of [page+396], drawn boxes"},
// The reel / picture slot lists: ten rows of the page on screen; LEFT / RIGHT turn the page (the column word), so the column is no
// pointer axis (as finisher_edit, the same widget). item = page x 10 + row.
{.name = "replay_slots", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_replay::kSlotsVtable,
 .page_off = ::wwe2k14::mouse_replay::kMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = ::wwe2k14::mouse_replay::kSlotsPerPage,
 .pad_table = true, .cells = Cells{.layout_off = ::wwe2k14::mouse_replay::kWidgetLayout, .first = ::wwe2k14::mouse_replay::kSlotsFirst,
 .settled = true, .layout_via = ::wwe2k14::mouse_replay::kSlotsWidget}, .note = "rects: labels 57 + k of [[page+452]+16], drawn boxes"},
{.name = "replay_slots_save", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_replay::kSaveVtable,
 .page_off = ::wwe2k14::mouse_replay::kMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = ::wwe2k14::mouse_replay::kSlotsPerPage,
 .pad_table = true, .cells = Cells{.layout_off = ::wwe2k14::mouse_replay::kWidgetLayout, .first = ::wwe2k14::mouse_replay::kSlotsFirst,
 .settled = true, .layout_via = ::wwe2k14::mouse_replay::kSlotsWidget}, .note = "rects: labels 57 + k of [[page+452]+16], drawn boxes"},
{.name = "replay_slots_reel", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_replay::kReelVtable,
 .page_off = ::wwe2k14::mouse_replay::kMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = ::wwe2k14::mouse_replay::kSlotsPerPage,
 .pad_table = true, .cells = Cells{.layout_off = ::wwe2k14::mouse_replay::kWidgetLayout, .first = ::wwe2k14::mouse_replay::kSlotsFirst,
 .settled = true, .layout_via = ::wwe2k14::mouse_replay::kSlotsWidget}, .note = "rects: labels 57 + k of [[page+452]+16], drawn boxes"},
// The post-match bonus tally: a click anywhere = A once (continue).
{.name = "replay_bonus_tally", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_replay::kBonusVtable,
 .page_off = ::wwe2k14::mouse_replay::kMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true, .cells = Cells{},
 .note = "whole screen: A continues", .whole_screen = true},
