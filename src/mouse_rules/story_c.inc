// story_c: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
// S114 MS_STORY_C (docs\research\s114\MS_STORY_C.md): Create-a-Story widgets, page = the story object O (its OBJECT vtable), mixin at
// O + 28, layout [O + 280], boxes = the game's draws. The 12234 SYSTEM MENU is src\mouse_story.h's own.
    // 12234 option list: row k = element 109 + k for k < [O+400] (sub_82A488A0).
    {.name = "story_flow_options", .hook = Hook::MixinFill, .page_vt = 0x82059578, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 109, .settled = true},
     .note = "rects: labels 109 + k of [O+280], drawn boxes"},
    // 12307 End-of-Show logo: column k = element 22 + k, k < 8, cursor O+64 (sub_82A8F2B8).
    {.name = "story_end_logo", .hook = Hook::MixinFill, .page_vt = 0x8205DC18, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 22, .row_step = 0, .col_step = 1, .settled = true},
     .note = "rects: columns 22 + k of [O+280], drawn boxes"},
    // 12282 SHOW PLANNER EDIT / COPY / DELETE: column c = label 35 + c, 3 columns, cursor O+64 (sub_82A80408).
    {.name = "story_show_planner_ops", .hook = Hook::MixinFill, .page_vt = 0x8205CC78, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 35, .row_step = 0, .col_step = 1, .settled = true},
     .note = "rects: labels 35 + c of [O+280], drawn boxes"},
    // 12313 paged list: cell j = element 285 + j = item (O+48 / 18) x 18 + j (sub_82A90738).
    {.name = "story_paged_list", .hook = Hook::MixinFill, .page_vt = 0x8205DDA8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 285, .settled = true},
     .note = "rects: cells 285 + j of [O+280], 18 a page, drawn boxes", .adapter = &::wwe2k14::mouse_rules_story_c::kPaged},
    // S114 LODGE (docs\research\s114\LODGE.md): the paged lists' sub-list W (object vtable 0x8205DF10, mixin 0x8205DE38 at +28) that
    // slot 34 sub_82A91C30 of the 12313 / 12248 / 12254 lists builds for the chosen record (sub_82A55060 calls it on the 12248 list it
    // builds). sub_82A90B18 sets the mixin row = the entry on this page (O+48, count O+52, wrap, on) and the column = the page (O+64 of
    // O+68, wrap, on); the draw sub_82A910B8 lays entry r of the page on element 307 + r of [O+280] (r < O+424 per page, the rest hidden),
    // the cursor row at O+48. LEFT / RIGHT turn the page (post-move sub_82A90F18 shows the arrows 6 / 5); A = mixin slot 22.
    {.name = "story_paged_sublist", .hook = Hook::MixinFill, .page_vt = 0x8205DF10, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true, .cells = Cells{.layout_off = 280, .first = 307, .settled = true, .left_element = 5,
     .right_element = 6}, .note = "rects: entries 307 + r of [O+280], drawn boxes; page arrows 5 / 6 = LEFT / RIGHT"},
    // 12271 scene editor (S114 STORYREST): each page's cells are children of a record its draw reaches through element 1993 / 1980's
    // record (story_groups.h, the core's record form): the scene menu rows 0..4 = children 0..4 (sub_82A738F0), the scene list rows =
    // children 62 + k (sub_82A740E0), the five-row menu rows = children 8 + k (sub_82A7AD20). S114 STORYMISS: the pair (the moment
    // type page, SCENE / MATCH) column c = the tile picture, child 1 + c, joined with its label, child 5 + c (sub_82A7B0B0: column
    // [O+64] 0 colours children 1 / 3 and records child 5, column 1 children 2 / 4 and child 6; the labels alone were the cells, and
    // swapped, so a click on a tile found nothing).
    {.name = "story_scene_menu", .hook = Hook::MixinFill, .page_vt = 0x8205C038, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 0, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: children k of the record of child 24 of element 1993's record, drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kSceneMenu},
    {.name = "story_scene_list", .hook = Hook::MixinFill, .page_vt = 0x8205BBF8, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 62, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: children 62 + k of the record of child 23 of element 1993's record, drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kSceneList},
    {.name = "story_scene_rows", .hook = Hook::MixinFill, .page_vt = 0x8205C4E0, .page_off = 28, .row = kMixinRow, .col = kNoAxis,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 8, .row_step = 1, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: children 8 + k of the record of child 17 of element 1980's record, drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kSceneRows},
    {.name = "story_scene_pair", .hook = Hook::MixinFill, .page_vt = 0x8205C648, .page_off = 28, .row = kNoAxis, .col = kMixinCol,
     .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 1, .row_step = 0, .col_step = 1, .settled = true, .group = 0, .group_kind = kGroupRecord},
     .note = "rects: column c = picture child 1 + c joined with label child 5 + c of the record of child 16 of element 1980's record, drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_groups::kScenePair},
    // S114 STORYMISS: the 12271 moment list (holder 0x8205C7B8, its mixin 0x8205C6E0 at +28; the show's moments and ADD, left of the
    // show picture): the mixin row O+48 is the entry index (sub_82A7E868 +5C..+60 finds entry [O+48] of the table O+440), the scroller
    // at O+64504 shows entries top [O+64512] .. top + [O+64516] - 1 (sub_82A1A420), and the draw sub_82A79700 labels entry k at child
    // [O+67964] (a moment, type 1) / [O+67968] (types 2..4, ADD) of the record of its row element (story_c.h ListElement).
    {.name = "story_c_moment_list", .hook = Hook::MixinFill, .page_vt = 0x8205C7B8, .page_off = 28,
     .row = Axis{.cur = kMRow, .count_off = kMRows, .on_off = kMRowOn}, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{.layout_off = 280, .first = 0, .settled = true},
     .note = "rects: the label part of entry top + w's row element (Adapter::element), the scroller's window (Adapter::shown / target), drawn boxes",
     .adapter = &::wwe2k14::mouse_rules_story_c::kMomentList},
