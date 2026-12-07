// bake_skip_hook.hooks.cpp: the strong definitions of bake_skip_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of bake_skip_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "bake_skip_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=44
// SKIP-ORIGINAL: on an OURS frame no thumbnail is baked (S103 H: ours bakes from the record); the bake skip modes may also cut it; otherwise the original runs
REX_HOOK_RAW(sub_827FD698) {
  using namespace wwe2k14::bake_skip;
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::CardBake)) return;   // S103 H: the frame is OURS: no thumbnail is baked (the pictures persist; ours bakes from the record). The ledger is untouched. SCENE_SKIPS.md row 4
  const Mode mode = EffectiveMode();
  if (mode == Mode::Off) {
    __imp__sub_827FD698(ctx, base);
    return;
  }
  const uint32_t container = ctx.r3.u32;   // saved: the original reuses r3
  if (g_container.exchange(container) != container) g_ledger.Reset();   // a new thumbnail container (a new arena / manager): every type is baked again for the warm-up
  auto rd = [base](uint32_t a) { return Read32(base, a); };
  auto wr = [base](uint32_t a, uint32_t v) { Write32(base, a, v); };
  g_ledger.EnterPass(ThreadId());   // review (4): open BEFORE the plan edits the guest, close AFTER the restore
  const Plan plan = PlanPass(g_ledger, mode, container, rd, wr);
  __imp__sub_827FD698(ctx, base);
  EndPass(g_ledger, plan, rd, wr);
  g_ledger.LeavePass();
  MaybeLog(mode);
}

// Review B2: sub_827FD4C8(container, type, struct) registers a type's thumbnail (the constructor of a new match: NEW 64x64 pictures); the type has no bake until the next pass. r4 = type.
REX_HOOK_RAW(sub_827FD4C8) {
  const uint32_t type = ctx.r4.u32;   // saved: the original reuses r4
  __imp__sub_827FD4C8(ctx, base);
  if (wwe2k14::bake_skip::RawMode() > 0) wwe2k14::bake_skip::g_ledger.ForgetType(type);   // review (3): AFTER the registration
}

// Review S1: the two other readers of the thumbnail structs' +960 / +964 (pose writers for the bake models; 0x82715FB8 / 0x82715FF0 and 0x827A3B98 / 0x827A3BD0). COUNTING ONLY: they call the original unchanged;
// the census logs how often one ran while the bake pass was running (and on another thread). If any overlap shows, they need their own rule before kSkipBuilt flips.
REX_HOOK_RAW(sub_827155B0) {
  if (wwe2k14::bake_skip::RawMode() == 0) { __imp__sub_827155B0(ctx, base); return; }
  const uint64_t tid = wwe2k14::bake_skip::ThreadId();
  const uint64_t tok = wwe2k14::bake_skip::g_ledger.ReaderEnter(tid);   // counts EVERY call, not only those that take the +960 branch ([r26+244] == 0): an over-count, so a zero is conclusive
  __imp__sub_827155B0(ctx, base);
  wwe2k14::bake_skip::g_ledger.ReaderExit(tok, tid);
}
REX_HOOK_RAW(sub_827A3A00) {
  if (wwe2k14::bake_skip::RawMode() == 0) { __imp__sub_827A3A00(ctx, base); return; }
  const uint64_t tid = wwe2k14::bake_skip::ThreadId();
  const uint64_t tok = wwe2k14::bake_skip::g_ledger.ReaderEnter(tid);
  __imp__sub_827A3A00(ctx, base);
  wwe2k14::bake_skip::g_ledger.ReaderExit(tok, tid);
}
