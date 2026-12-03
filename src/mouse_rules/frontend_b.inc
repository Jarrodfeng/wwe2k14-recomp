// frontend_b: rows of kRules (src\mouse_mixin_page_rules.h; S114 MOUSECORE format: one Rule per row, each ending with a comma).
    // S114 FRONTMISC (src\mouse_rules\frontend_b.h holds the facts; docs\research\s114\FRONTMISC.md): the highlight-reel pages with no
    // cell under the pointer: a click anywhere = the page's A once, as the pad's A (it ends the page; on the camera sub-page it is the
    // YES of "capture this Screenshot?"); the picture page's wheel steps the picture.
    {.name = "replay_picture_viewer", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kPictureViewerVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "whole screen: A (the base's shared A ends the viewer)", .whole_screen = true},
    {.name = "replay_picture_page", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kPicturePageVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kMixinOff, .row = kMixinRow, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "one picture shown: a click = A, the wheel steps the picture",
     .adapter = &::wwe2k14::mouse_frontend_b::kPictureAdapter, .whole_screen = true},
    {.name = "replay_save_page", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kSavePageVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "whole screen: A", .whole_screen = true},
    {.name = "replay_camera_sub", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kCameraSubVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "whole screen: A (the screenshot confirm's YES, sub_8229BF60)", .whole_screen = true},
    {.name = "replay_camera_leaf", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kCameraLeafVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "whole screen: A", .whole_screen = true},
    // S114 PRESSSTART (src\mouse_rules\frontend_b.h holds the facts; docs\research\s114\PRESSSTART.md): the title's input mixin at
    // title + 200, a host row only (no axis, no cell) gated on the PRESS START phase (+2576 == 2): the stepper notes the title's fill
    // while the phase takes START, and the family hook (frontend_b_sdk.h TitleClick) presses the game's own START on a click / tap.
    {.name = "title_press_start", .hook = Hook::MixinFill, .page_vt = ::wwe2k14::mouse_frontend_b::kTitleVt,
     .page_off = ::wwe2k14::mouse_frontend_b::kTitleMixinOff, .row = kNoAxis, .col = kNoAxis, .item_stride = 0, .pad_table = true,
     .cells = Cells{}, .note = "host only: a click / tap anywhere = START (src\\mouse_rules\\frontend_b_sdk.h)",
     .gate_off = ::wwe2k14::mouse_frontend_b::kTitlePhase, .gate_states = ::wwe2k14::mouse_frontend_b::kPressStartStates},
