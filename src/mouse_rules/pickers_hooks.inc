// pickers: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 PICKERS: the gallery navigator list of 11018 / 11023 (pickers_sdk.h): a hover walks the index to the entry, a click walks
// then presses A, the wheel steps the index.
{"pickers_nav", &::wwe2k14::mouse_pickers_sdk::NavMove, &::wwe2k14::mouse_pickers_sdk::NavClick, nullptr,
 &::wwe2k14::mouse_pickers_sdk::NavWheel, &::wwe2k14::mouse_pickers_sdk::NavUp},
