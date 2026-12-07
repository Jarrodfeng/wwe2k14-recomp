// mouse_pause.hooks.cpp: the strong definitions of mouse_pause.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of mouse_pause.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "mouse_pause.h"

//@ hook_units: mark replaces=1 wrap=0 lines=9
REX_EXTERN(__imp__sub_824097A0);
// The in-match list widgets' per-pad fill (r3 = the widget, r4 = the pad object): the mouse's press of the pause menu.
REX_HOOK_RAW(sub_824097A0) {
  const uint32_t w = ctx.r3.u32, pad_object = ctx.r4.u32;
  __imp__sub_824097A0(ctx, base);
  wwe2k14::mouse_pause::OnFill(w, pad_object);
  wwe2k14::mouse_question::OnFill(w, pad_object);  // S111 MOUSECONFIRM: a question's widget (the pause's is refused there)
  wwe2k14::mouse_creation::OnInMatchFill(w, pad_object);  // S114 MOUSECORE2: the families' (the entrance editor's, once it lands)
}
