// logo: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 PAINTPICK: the Paint Tool's hue / saturation picker (src\mouse_rules\logo_sdk.h): a click / drag on the field sets both, the
// wheel steps the value; up while the paint colour object has the input.
{"logo_colour_picker", nullptr, &::wwe2k14::mouse_logo_pick::OnClick, &::wwe2k14::mouse_logo_pick::OnDrag,
 &::wwe2k14::mouse_logo_pick::OnWheel, &::wwe2k14::mouse_logo_pick::OnUp},
