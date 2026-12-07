// slot_handover.hooks.cpp: the strong definitions of slot_handover.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of slot_handover.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "slot_handover.h"

//@ hook_units: mark replaces=1 wrap=0 lines=54
// ---------------------------------------------------------------------------------------------------------------- the hooks
REX_HOOK_RAW(sub_8290CBC0) {
  wwe2k14::slot_handover::EnterLoad(ctx, base);
  __imp__sub_8290CBC0(ctx, base);
  wwe2k14::slot_handover::LeaveLoad(ctx.r3.u32 == 0);
}

REX_HOOK_RAW(sub_829166C0) {
  if (ctx.r4.u32 == 0) {
    __imp__sub_829166C0(ctx, base);
    return;
  }
  wwe2k14::slot_handover::EnterLoad(ctx, base);
  __imp__sub_829166C0(ctx, base);
  wwe2k14::slot_handover::LeaveLoad(true);
}

REX_HOOK_RAW(sub_8290C9E8) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_8290C9E8(ctx, base);
  wwe2k14::slot_handover::OnSaveWritten(base, mgr);
}

// (S112 STATEKEYS3 review) the save worker's file write (r3 = the worker [0x839294AC], [r3 + 72] = its job: the dispatcher sub_82903D38 switches on it,
// value = index + 100). Jobs 101 / 102 are the main save's write sub_82903030, which calls this at +E8 after assembling the packed payload; a return of 1
// = written (0 = a write error, [r3 + 80] = 6 / 7 / 8). Only then do the returned attires the pack planned leave the state files.
REX_HOOK_RAW(sub_82901428) {
  const uint32_t worker = ctx.r3.u32;
  __imp__sub_82901428(ctx, base);
  if (ctx.r3.u32 != 1 || !wwe2k14::seats::Readable(worker + 72, 4)) return;
  const uint32_t job = wwe2k14::seats::U32(base, worker + 72);
  if (job == 101 || job == 102) wwe2k14::slot_handover::ApplyDrops();
}

// D1 + SEAT2: the Universe roster check's scope (moved here from src\seats.h), and its validity answer
REX_HOOK_RAW(sub_82B75228) {
  const uint32_t umode = ctx.r3.u32;
  ++wwe2k14::seats::g_roster_check;
  __imp__sub_82B75228(ctx, base);
  if (--wwe2k14::seats::g_roster_check == 0) {
    const std::set<int> gone = wwe2k14::slot_handover::AnsweredGone();
    wwe2k14::universe_strip::StripSpecialBookings(ctx, base, umode, gone);  // S110 UNISTRIP: bit-3 matches
    wwe2k14::universe_rebuild::NoteCheck(base, gone);                      // S110 UNIAVAIL: the builder's jobs of today see them inactive
    wwe2k14::slot_handover::AfterUniverseCheck();
  }
}

// SKIP-ORIGINAL: inside the Universe roster check a held seat answers valid (KeepHeldSeat), a handed-over seat answers gone (PendingGone) and a restored seat whose guest is not seated yet answers valid (RestoringValid), each with the answer set here; every other ask runs the original
REX_HOOK_RAW(sub_82B62720) {
  if (wwe2k14::seats::KeepHeldSeat(ctx)) return;
  if (wwe2k14::slot_handover::PendingGone(ctx)) return;
  if (wwe2k14::slot_handover::RestoringValid(ctx)) return;
  __imp__sub_82B62720(ctx, base);
}
