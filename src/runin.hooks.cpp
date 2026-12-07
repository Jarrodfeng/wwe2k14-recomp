// runin.hooks.cpp: the strong definitions of runin.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of runin.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "runin.h"

//@ hook_units: mark replaces=1 wrap=0 lines=19
// The game's run-in enable check (see the header). With --wwe2k14_runin only its settings byte G+32 is set, for one
// re-check: the game's own simple-match rules still decide (Session 83, GitHub #92: forcing the whole answer to 1 put a
// run-in manager into a 20-man Rumble, and every finisher / signature there froze both wrestlers for good).
// TWICE-ORIGINAL: the run-in check is re-run once with the setting forced on (the comment above says so); the first result stands when the setting is already on or the answer is nonzero
REX_HOOK_RAW(sub_825999F8) {
  const PPCContext entry = ctx;
  __imp__sub_825999F8(ctx, base);
  if (!REXCVAR_GET(wwe2k14_runin) || ctx.r3.u32 != 0 || base[wwe2k14::runin::kRuninSettingAddr] != 0) return;
  const uint64_t lr = ctx.lr;
  ctx = entry;
  base[wwe2k14::runin::kRuninSettingAddr] = 1;
  __imp__sub_825999F8(ctx, base);
  base[wwe2k14::runin::kRuninSettingAddr] = 0;
  ctx.lr = lr;
  if (!wwe2k14::runin::g_forced_logged.exchange(true))
    REXLOG_INFO("[wwe2k14][runin] enable check sub_825999F8 with the run-in setting on: {} (frame {}{})", ctx.r3.u32,
                wwe2k14::g_guest_frame.load(), ctx.r3.u32 ? "" : ", the game's rules exclude this match");
}


//@ hook_units: after=da39a3ee5e6b#22 replaces=0 wrap=0 lines=31
REX_HOOK_RAW(sub_8259B1E8) {  // trigger wrapper (wrestler, 0)
  if (!REXCVAR_GET(wwe2k14_runin_probe)) return __imp__sub_8259B1E8(ctx, base);
  const uint32_t lr = uint32_t(ctx.lr), ch = ctx.r3.u32, a1 = ctx.r4.u32;
  REXLOG_INFO("[wwe2k14][runin][probe] sub_8259B1E8(character {:08X} id {}, {}) from lr {:08X} frame {}", ch,
              wwe2k14::runin::CharId(base, ch), a1, lr, wwe2k14::g_guest_frame.load());
  __imp__sub_8259B1E8(ctx, base);
}
REX_HOOK_RAW(sub_8259A5A0) {  // trigger (manager, wrestler)
  if (!REXCVAR_GET(wwe2k14_runin_probe)) return __imp__sub_8259A5A0(ctx, base);
  const uint32_t lr = uint32_t(ctx.lr), mgr = ctx.r3.u32, ch = ctx.r4.u32;
  __imp__sub_8259A5A0(ctx, base);
  REXLOG_INFO("[wwe2k14][runin][probe] sub_8259A5A0(manager {:08X}, character {:08X} id {}) -> {:08X}, busy {:08X}, "
              "from lr {:08X} frame {}", mgr, ch, wwe2k14::runin::CharId(base, ch), ctx.r3.u32,
              mgr ? wwe2k14::runin::U32(base, mgr + 4084) : 0, lr, wwe2k14::g_guest_frame.load());
}
REX_HOOK_RAW(sub_8259A268) {  // the controller's other path (manager, wrestler, 101)
  if (!REXCVAR_GET(wwe2k14_runin_probe)) return __imp__sub_8259A268(ctx, base);
  const uint32_t lr = uint32_t(ctx.lr), mgr = ctx.r3.u32, ch = ctx.r4.u32, a2 = ctx.r5.u32;
  __imp__sub_8259A268(ctx, base);
  REXLOG_INFO("[wwe2k14][runin][probe] sub_8259A268(manager {:08X}, character {:08X} id {}, {}) -> {:08X} from lr "
              "{:08X} frame {}", mgr, ch, wwe2k14::runin::CharId(base, ch), a2, ctx.r3.u32, lr,
              wwe2k14::g_guest_frame.load());
}
REX_HOOK_RAW(sub_8259CA88) {  // entry setup (entry, record A (48 bytes), record B (48 bytes))
  if (REXCVAR_GET(wwe2k14_runin_probe)) {
    REXLOG_INFO("[wwe2k14][runin][probe] sub_8259CA88(entry {:08X}) from lr {:08X} frame {}: A [{}] B [{}]",
                ctx.r3.u32, uint32_t(ctx.lr), wwe2k14::g_guest_frame.load(),
                wwe2k14::runin::Words(base, ctx.r4.u32, 12), wwe2k14::runin::Words(base, ctx.r5.u32, 12));
  }
  __imp__sub_8259CA88(ctx, base);
}
