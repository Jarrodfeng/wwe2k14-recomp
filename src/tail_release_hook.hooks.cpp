// tail_release_hook.hooks.cpp: the strong definitions of tail_release_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of tail_release_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "tail_release_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=6
REX_EXTERN(__imp__sub_82C3BB38);
REX_HOOK_RAW(sub_82C3BB38) {
  rdr_adapter::tail::The().OnRelease();   // the window closes: a latch from here on is late (counted, never deferred)
  __imp__sub_82C3BB38(ctx, base);
  wwe2k14::frame_tick::FinishTailAtRelease();   // S103 P6: the finish the latch registered (reader.h TailFinishAt today), not a reader call
}
