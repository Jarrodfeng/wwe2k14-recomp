// universe_rebuild.hooks.cpp: the strong definitions of universe_rebuild.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of universe_rebuild.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "universe_rebuild.h"

//@ hook_units: mark replaces=1 wrap=0 lines=34
// The card builder's async job (worker thread). One log line per job that holds seats; the frame covers the whole original (table build, ranking lists,
// plan rows), so every read the job makes of the row-active test below sees the held seats as inactive.
REX_HOOK_RAW(sub_82B9BBF0) {
  namespace ur = wwe2k14::universe_rebuild;
  const uint32_t gen = ctx.r3.u32;
  std::set<int> seats;
  uint32_t day = 0;
  if (ur::Today(base, day)) {
    std::lock_guard lock(ur::g_mx);
    seats = ur::SeatsForJob(ur::g_held, day);
  }
  if (seats.empty()) {
    __imp__sub_82B9BBF0(ctx, base);
    return;
  }
  std::string list;
  for (int s : seats) list += " " + std::to_string(s);
  REXLOG_INFO("[wwe2k14][handover] universe: builder job (gen {:08X} mode {}, day {}): seats{} answer row-inactive", gen,
              wwe2k14::seats::U32(base, gen + ur::kModeOff), day, list);
  ur::JobFrame frame(std::move(seats));
  __imp__sub_82B9BBF0(ctx, base);
}

// The row-active test, called from very many places on every thread. DEPARTS FROM THE GAME ON PURPOSE (DECISIONS 2026-11-24 10:58: a leaver's Universe
// bookings are stripped, as close to the game's own logic as possible): inside a builder job's frame a held seat is answered inactive (r3 = 0), which is
// how the game sees a deleted Created Superstar, so its own card rebuild books somebody else. Outside a frame the only cost is the thread-local test.
// SKIP-ORIGINAL: inside a builder job a held seat answers row-inactive (r3 = 0), DEPARTS FROM THE GAME ON PURPOSE (the comment above); every other call runs the original
REX_HOOK_RAW(sub_822C1CF0) {
  if (wwe2k14::universe_rebuild::RowInactiveInJob(ctx.r3.u32)) {
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_822C1CF0(ctx, base);
}
