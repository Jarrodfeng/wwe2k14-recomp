// table_act_log.hooks.cpp: the strong definitions of table_act_log.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of table_act_log.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "table_act_log.h"

//@ hook_units: mark replaces=1 wrap=0 lines=16
// sub_825E1960 (r3 = the object): the dev log's line before and after the original, for tables only, when --wwe2k14_table_act_log is on
// in a +dev build; otherwise the original and nothing else. The bus's `break what=table` is NOT emitted here: it comes from the latch
// writers (src/table_break.h, S110 TABLELATCH).
REX_HOOK_RAW(sub_825E1960) {
  static const bool dev = wwe2k14::IsDevBuild();  // the log is DEV ONLY
  if (!dev || !REXCVAR_GET(wwe2k14_table_act_log)) {
    __imp__sub_825E1960(ctx, base);
    return;
  }
  namespace tal = wwe2k14::table_act_log;
  const uint32_t w = ctx.r3.u32, lr = uint32_t(ctx.lr);
  const bool table = tal::IsTable(base, w);
  if (table) tal::Log(base, w, lr, true);
  __imp__sub_825E1960(ctx, base);
  if (table) tal::Log(base, w, lr, false);
}
