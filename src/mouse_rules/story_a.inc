// story_a: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 SMALLS: Create-a-Story's cutscene choice overlay (story_a.h): the options are its rows (O+20 of O+24), gated on the choice mode
// O+224 == 1; option k = element 41 + k of [O+468]. A hover walks UP / DOWN, a click walks and presses A (the game's accept: +228).
// The draw sub_82A3B098 hands 41 + k to the getter sub_823BF6B8 on [O+468]: a key when the scene's layout carries the id remap, the
// index otherwise; kRemapKey resolves the numbers the same way (S114 SMALLS review).
{.name = "story_choice_overlay", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_story_a::kChoiceVtable, .page_off = 0,
 .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
 .cells = Cells{.layout_off = ::wwe2k14::mouse_story_a::kChoiceLayout, .first = ::wwe2k14::mouse_story_a::kChoiceFirst, .settled = true,
 .remap = kRemapKey}, .note = "rects: options 41 + k of [O+468], drawn boxes", .gate_off = ::wwe2k14::mouse_story_a::kChoiceMode,
 .gate_states = ::wwe2k14::mouse_story_a::kChoiceModes},
