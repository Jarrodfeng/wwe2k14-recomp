// entrance: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 MS_ENTRANCE: the editor's active list (src\mouse_rules\entrance_sdk.h); live only once the sub_824097A0 hook calls its OnFill.
    {"entrance_editor", &wwe2k14::mouse_entrance::OnMove, &wwe2k14::mouse_entrance::OnClick, nullptr, nullptr,
     &wwe2k14::mouse_entrance::OnUp},
