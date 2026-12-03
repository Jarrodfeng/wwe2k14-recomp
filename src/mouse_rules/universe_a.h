// universe_a: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 MS_UNIVERSE_A: the WWE Universe hub's tab list and the Universe settings page (docs\research\s114\MS_UNIVERSE_A.md).
namespace wwe2k14::mouse_mixin_page_rules::universe_a {

// The hub's five tab labels, pages 0..4 (the table 0x8203E96C that sub_828ADBF0 colours each redraw): not one step apart.
inline constexpr int kHubTabLabel[5] = {9, 10, 11, 12, 14};
inline int HubTabElement(Reader, const Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 5 ? kHubTabLabel[row] : -1;
}
inline constexpr Adapter kHubTabs{.element = &HubTabElement};

// The settings page: rows 0..3 are the toggles, their ON / OFF boxes elements 34..37 (sub_828C4268); row 4 (the confirm row) has no
// element read here, and 34 + 4 = 38 is row 0's highlight bar (sub_828C47A0), so row 4 is no cell.
inline int SettingsElement(Reader, const Rule&, uint32_t, int col, int row) {
  return col == 0 && row >= 0 && row < 4 ? 34 + row : -1;
}
inline constexpr Adapter kSettings{.element = &SettingsElement};

}  // namespace wwe2k14::mouse_mixin_page_rules::universe_a

// S114 UNIVA2: the calendar's day grid and the rankings' contender list (their adapters: docs\research\s114\UNIVA2.md).
#include "universe_a_pages.h"
