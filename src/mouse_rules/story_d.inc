// story_d: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_STORY_D (docs\research\s114\MS_STORY_D.md): Create-a-Story match editing part 2 and the scene editors. Page = the story
// object O (its OBJECT vtable), mixin at O + 28, layout [O + 280], boxes = the game's draws. The 12299 subtitle editor and the 12290
// list 0x8205D160 are src\mouse_story.h's own.
    // 12269 Moment match setup: 5 rows, row k = child 19 + k of record [O+288] (sub_82A6F140, sub_82A6FFB8 +65C..+6FC; S114 STORYREST).
    {.name = "story_d_moment_setup", .hook = Hook::MixinFill, .page_vt = 0x8205B928, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 19, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: child 19 + k of record [O+288] (Adapter::group), drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kMoment},
    // 12290 three-row list: row k = element 357 + 11 k (sub_82A857D8 +74..+80, recorded at +1B4).
    {.name = "story_d_branch_rows", .hook = Hook::MixinFill, .page_vt = 0x8205D0D0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 357, .row_step = 11, .settled = true},
     .note = "rects: elements 357 / 368 / 379 of [O+280], drawn boxes"},
    // 12291 facial expression picker (DEFAULT .. SORROW, ACCEPT): row k = child 19 + k of one of the groups 51..56 (sub_82A89850
    // +68..+98, +B0C; S114 STORYREST: the group = table{51..56}[byte - 1], the byte read through the game's own chain sub_82A3F100).
    {.name = "story_d_expression", .hook = Hook::MixinFill, .page_vt = 0x8205D508, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 19, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupTable},
     .note = "rects: child 19 + k of group 51..56 (Adapter::group), drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kExpression},
    // 12322 commentary-trigger list: row k = element [O+428] + k, k < [O+416] (sub_82A928F0 +1DC..+2BC).
    {.name = "story_d_trigger_list", .hook = Hook::MixinFill, .page_vt = 0x8205E1E0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: run-time base [O+428] + k, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_d::kTriggerList},
    // 12322 three-row menu: row k = element 2355 + k (sub_82A93E40 +2E0..+418).
    {.name = "story_d_trigger_menu", .hook = Hook::MixinFill, .page_vt = 0x8205E340, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 2355, .settled = true},
     .note = "rects: elements 2355 + k of [O+280], drawn boxes"},
    // 12322 three-trigger editor: 3 triggers x 3 lines + ACCEPT (sub_82A95D50 +908..+950, sub_82A96C18 +1A4).
    {.name = "story_d_trigger_slots", .hook = Hook::MixinFill, .page_vt = 0x8205E600, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: [O+2268+100 i+8 j], last row 2239, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_d::kTriggerSlots},
    // 12350 "CAST %d": rows 0..5 = [O+460+68 k] (sub_82A9A808 +3E4), the last row = [O+848] (sub_82A9AD40 +BC).
    {.name = "story_d_cast", .hook = Hook::MixinFill, .page_vt = 0x8205ED48, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: [O+460+68 k], last row [O+848], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_d::kCast},
    // 12355 speaker / cast slot panel: 2 x 7 grid, cell 7 row + col = child 0 of the cell's group (sub_82A9C600, sub_82A1BAC8).
    {.name = "story_d_speaker_grid", .hook = Hook::MixinFill, .page_vt = 0x8205EEB0, .page_off = 28, .row = kMixinRow, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .row_step = 0, .settled = true},
     .note = "rects: child 0 of group [O+7192+24 k], drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_d::kSpeaker},
    // 12290 chapter page (object vtable 0x8205CDE0; S114 STORYREST): columns c < 8 (and < [O+68]), cursor O+64; column c = child 2
    // of the record of child c + 1 of record [O+288] (sub_82A84760 +3EC, +4E0..+558, +A60..+A80).
    {.name = "story_d_chapter", .hook = Hook::MixinFill, .page_vt = 0x8205CDE0, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 2, .row_step = 0, .col_step = 0, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: child 2 of the record of child c + 1 of record [O+288] (Adapter::group), drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kChapter},
    // 12290 row page (object vtable 0x8205D3A0; S114 STORYREST): rows 0..5 = [O+1128], [O+1120], [O+1140 + 4 k] (k = 2..4),
    // element 120, tied to O+48 (sub_82A87C98 +C30..+DE8).
    {.name = "story_d_row_page", .hook = Hook::MixinFill, .page_vt = 0x8205D3A0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: [O+1128] / [O+1120] / [O+1140+4k] / 120, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_groups::kRowPage},
