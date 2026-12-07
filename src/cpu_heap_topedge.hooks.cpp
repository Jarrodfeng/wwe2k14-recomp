// cpu_heap_topedge.hooks.cpp: the strong definitions of cpu_heap_topedge.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of cpu_heap_topedge.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "cpu_heap_topedge.h"

//@ hook_units: mark replaces=1 wrap=0 lines=12
// sub_82C2F3E0 (r3 = 16-byte units, r4 = tag; called by sub_82C2F5A8): the heap's empty top cell is kept out of the search, under the
// heap's lock (src\cpu_heap_topedge_core.h). GAME BUG FIX GBF-4: departs from the game on purpose, always on (no switch).
REX_HOOK_RAW(sub_82C2F3E0) {
  namespace te = wwe2k14::cpu_heap_topedge;
  if (te::Before(ctx, base)) {
    te::After(ctx, base);
    ctx.r3.u64 = 0;
    return;  // SKIP-ORIGINAL: the heap's only free block is its empty top cell, which the corrected fit test fits nothing to
  }
  __imp__sub_82C2F3E0(ctx, base);
  te::After(ctx, base);
}
