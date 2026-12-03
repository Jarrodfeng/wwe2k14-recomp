// cas_values: rows of the family hook table (src\mouse_creation.h kFamilyHooks): {"name", OnMove, OnClick, OnDrag, OnWheel, OnUp},
// S114 MS_CAS_VALUES: the CAS colour panel's sliders / palette through the Threads colour page code (src\mouse_rules\cas_values_sdk.h).
{"cas_values_colour_panel", &::wwe2k14::mouse_cas_values_sdk::ColourMove, &::wwe2k14::mouse_cas_values_sdk::ColourClick, nullptr, nullptr,
 &::wwe2k14::mouse_cas_values_sdk::ColourUp},
// S114 CASHELD: the ATTRIBUTES / HIT POINT RATIO gauges: a click / drag aims the core's held value walk (cas_values_gauge_sdk.h).
{"cas_values_gauges", nullptr, &::wwe2k14::mouse_cas_values_gauge::OnClick, &::wwe2k14::mouse_cas_values_gauge::OnDrag, nullptr,
 &::wwe2k14::mouse_cas_values_gauge::OnUp},
