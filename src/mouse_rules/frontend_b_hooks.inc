// frontend_b: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 PRESSSTART: the title's PRESS START: a click / tap anywhere = the game's START once (src\mouse_rules\frontend_b_sdk.h).
{"title_press_start", nullptr, &::wwe2k14::mouse_frontend_b_sdk::TitleClick, nullptr, nullptr,
 &::wwe2k14::mouse_frontend_b_sdk::TitleUp},
