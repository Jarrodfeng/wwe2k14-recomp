// wm30_jump.hooks.cpp: the strong definitions of wm30_jump.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of wm30_jump.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "wm30_jump.h"

//@ hook_units: mark replaces=1 wrap=0 lines=56
// The selection read of the 30 Years start path: the jump (see the top of this file). S103 GTF: the jump is written HERE, before the
// start machine's own `lwz r4,4(r3)` (return 0x827AA340), so the game itself feeds the jumped era to BOTH era loads: the DSC tables
// sub_82A9DFB8([S+12]) and the caption table sub_82A9E7B8([S+20], r30 = era == 5 ? 0 : era). The earlier hook on sub_82A9DFB8 rewrote
// r4 only after r30 had been computed from the old era, so a cross-era jump kept the picked era's captions (docs/agents/s103/GTW.md).
// State 3's call of this getter (return 0x827AA3D0) is never touched. r3 after the call = B+2344, the selection object.
REX_HOOK_RAW(sub_82A9D890) {
  using namespace wwe2k14::wm30;
  const uint32_t lr = uint32_t(ctx.lr);  // read before the call: the callee does not set it, but the filter must not depend on that
  __imp__sub_82A9D890(ctx, base);
  if (!IsSelectionReadSite(lr)) return;
  const uint32_t sel = ctx.r3.u32;  // B + 2344
  // S101 goto: the live arming (one atomic word, taken once) wins over the boot setting; either one is used at the first start.
  const int64_t live = g_live_arm.exchange(kNotArmed);
  const bool boot = g_boot_pending.exchange(false);
  if (live == kNotArmed && !boot) return;
  const int n = live != kNotArmed ? ArmMatch(live) : REXCVAR_GET(wwe2k14_wm30);
  const int live_code = live != kNotArmed ? ArmCode(live) : 0;
  int era = 0, code = 0, record = 0;
  const uint32_t b = sel - kSelection;  // [S+4], the progress object: 0 when it is not built
  if (b && Lookup(n, era, code, record)) {
    if (live_code > 0) {  // S101 goto: moment K of match n (X01 / X02 / a raw SCEX code), only a code of this era's matches
      if (live_code > kMaxCode || !EraHasCode(era, live_code)) {
        REXLOG_WARN("[wwe2k14][wm30] moment code {} is not a code of any era {} match: refused, the picked match plays", live_code, era);
        return;
      }
      code = live_code;
    }
    REXLOG_INFO("[wwe2k14][wm30] jump to match {} (era {}, moment code {}, record {}) instead of era {} code {}", n, era, code, record,
                wwe2k14::scenario::U32(sel + 4), wwe2k14::scenario::U32(sel + 8));
    wwe2k14::gfx_menu::Put32(sel + 4, uint32_t(era));
    wwe2k14::gfx_menu::Put32(sel + 8, uint32_t(code));
    g_jumped_era.store(era);
  } else {
    REXLOG_WARN("[wwe2k14][wm30] match {} not found in the game's match index (0-45): the picked match plays", n);
  }
}

// S103 GTF live check (logging only): after the start machine's caption-table load, say which era the table is (once per jump).
REX_HOOK_RAW(sub_82A9E7B8) {
  using namespace wwe2k14::wm30;
  const uint32_t lr = uint32_t(ctx.lr);
  __imp__sub_82A9E7B8(ctx, base);
  if (lr != kCaptionLoadRet) return;
  const int wanted = g_jumped_era.exchange(-1);
  if (wanted < 0) return;
  const uint32_t s = wwe2k14::scenario::U32(kModeState);
  const uint32_t cap = s ? wwe2k14::scenario::U32(s + 20) : 0;
  REXLOG_INFO("[wwe2k14][wm30] caption table era {} (wanted {})", cap ? int(wwe2k14::scenario::U32(cap + kCaptionEraOff)) : -1, wanted);
}

// The era load of the 30 Years start path (lr 0x827AA360): only the fire verb's "a 30 Years start happened" flag (S101 lane 108).
REX_HOOK_RAW(sub_82A9DFB8) {
  using namespace wwe2k14::wm30;
  if (uint32_t(ctx.lr) == kStartPathRet) g_fire_started.store(true);  // `!wm30 fire BANK` may serve once the match is up
  __imp__sub_82A9DFB8(ctx, base);
}
