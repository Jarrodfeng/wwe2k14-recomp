// wwe2k14 - S114 MS_CAS_VALUES: the cas_values family's pointer code (SDK side; src\mouse_creation.h includes this file when it exists).
// The CAS colour panel: Create a Superstar keeps its colour page not at the editor host's page [H+948] but as the inner panel of the
// container at the host's overlay A [H+952] (mouse_colour_calls::CasColourPage). Its two classes (vtables 0x821C0E20 / 0x821C20A0) are
// built on the same colour-page base as the Superstar Threads colour page (ctor sub_833D5178), share its slider words (rows
// [page+1008] .. [page+1012], bars [page+1268+4k], min / max [page+1320+4k] / [page+1312+4k]) and its slider setter (vslot 48 =
// sub_833D1C20 in all three vtables), and mouse_editor::IsColourClass already names them. mouse_editor::OnMove / OnClick only ever
// ask for the Threads page (mouse_editor::ThreadsPage, sequence 77), so in CAS the panel's sliders and palette took no mouse. This hook
// hands the CAS panel to the same code: a hover on a slider selects its row, a click sets the value under the pointer (the game-thread
// set runs in mouse_editor::SliderStep, the press step armed on the page, which accepts any colour class), the palette cells walk
// the child mixin. The 2-D colour square stays mouse_colour's (it runs before the family hooks).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_cas_values_sdk {

// The CAS colour panel that has the screen, 0 when none (the editor host [seq+76] as mouse_cas::Host reads it).
inline uint32_t CasColourPanel() {
  const uint32_t h = mouse_cas::Host();
  return h ? mouse_colour_calls::CasColourPage(mouse_editor::Rd, h) : 0;
}
inline bool ColourUp() { return CasColourPanel() != 0; }
inline bool ColourMove(float ux, float uy) { return mouse_editor::OnPage(CasColourPanel(), ux, uy, false); }
inline bool ColourClick(float ux, float uy) { return mouse_editor::OnPage(CasColourPanel(), ux, uy, true); }

}  // namespace wwe2k14::mouse_cas_values_sdk

// S114 CASHELD: the ATTRIBUTES / HIT POINT RATIO gauges.
#include "cas_values_gauge_sdk.h"
