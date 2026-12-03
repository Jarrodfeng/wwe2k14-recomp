// cas_grids: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 CASTHUMB: the Create a Superstar thumbnail carousels (src\mouse_rules\cas_grids_sdk.h): a click walks, the wheel steps, a hover aims nothing.
{"cas_thumb_carousel", &::wwe2k14::mouse_cas_thumbs::OnMove, &::wwe2k14::mouse_cas_thumbs::OnClick, nullptr,
 &::wwe2k14::mouse_cas_thumbs::OnWheel, &::wwe2k14::mouse_cas_thumbs::Up},
