// menu_goto.hooks.cpp: the strong definitions of menu_goto.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of menu_goto.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "menu_goto.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
// The one hook: inert unless Tick armed a request of ours (one atomic load, then the game's own function; ServesOurCall for the rest).
// SKIP-ORIGINAL: a call we armed (Serve) is answered by our own call of the menu item; every other call runs the original (the comment above)
REX_HOOK_RAW(sub_828426D0) {
  if (wwe2k14::menu_goto::Serve(ctx, base)) return;
  __imp__sub_828426D0(ctx, base);
}
