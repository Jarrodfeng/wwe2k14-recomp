// sign_store.hooks.cpp: the strong definitions of sign_store.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of sign_store.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "sign_store.h"

//@ hook_units: mark replaces=1 wrap=0 lines=12
// WRAP: the game's task step runs unchanged; before it, its words are read; after it, a finished read of one of our occupants' pictures gets his own
// picture (stored, adopted or blank: sign_store_core.h Decide) and a write marks its block and stores a four-block write under his key.
REX_HOOK_RAW(sub_83413BF8) {
  namespace ss = wwe2k14::sign_store;
  const uint32_t task = ctx.r3.u32;
  ss::Words w;
  ss::Plan plan;
  if (ss::ReadWords(base, task, w)) plan = ss::Before(w);
  __imp__sub_83413BF8(ctx, base);
  if (plan.act == ss::Act::None) return;
  if (ss::Done(plan, wwe2k14::seats::U32(base, task + ss::kOffState))) ss::Apply(base, plan);
}
