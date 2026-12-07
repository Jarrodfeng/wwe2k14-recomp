// letter_ui.hooks.cpp: the strong definitions of letter_ui.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of letter_ui.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "letter_ui.h"

//@ hook_units: mark replaces=1 wrap=0 lines=21
// ---------------------------------------------------------------------------------------------------------------- the hooks
REX_HOOK_RAW(sub_82860CF0) {  // the panel's per-frame tick (r3 = the panel; LETTERUI.md claim 5)
  const uint32_t panel = ctx.r3.u32;
  __imp__sub_82860CF0(ctx, base);
  wwe2k14::letter_ui::OnTick(ctx, base, panel);
}

REX_HOOK_RAW(sub_823C54C8) {  // the element draw (r3 = ctx, r4 = element, r5 = group); the strip is drawn right after the panel's anchor element
  namespace lu = wwe2k14::letter_ui;
  const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32, r5 = ctx.r5.u32;
  int entered = -1, prev = -1;
  for (int i = 0; i < lu::kSlots; ++i)  // a panel's bar GROUP element: its children (shared by the panels of one side) are drawn for that panel
    if (lu::g_bar[i].load(std::memory_order_relaxed) == r4 && r4 != 0) entered = i;
  if (entered >= 0) prev = lu::g_cur_panel, lu::g_cur_panel = entered;
  __imp__sub_823C54C8(ctx, base);
  if (entered >= 0) {
    lu::g_cur_panel = prev;
    return;
  }
  if (lu::g_cur_panel >= 0) lu::OnDraw(ctx, base, r3, r4, r5, lu::g_cur_panel);
}
