// store_watch.hooks.cpp: the strong definitions of store_watch.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of store_watch.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if defined(WWE2K14_COVERAGE)
#include "store_watch.h"
#endif

//@ hook_units: mark replaces=2 wrap=2 lines=9
#if defined(WWE2K14_COVERAGE) && (!(!defined(WWE2K14_COVERAGE) && !defined(WWE2K14_STW_TEST)))
namespace wwe2k14::storewatch {
// Adds [addr, addr + width) to the watch set. No-op while recording is off. Called live from feed_seen.h's Note. Lock-free (STW4):
// the byte masks only grow, by atomic OR; a reader sees the bytes already set. (frc::S_LOCK_RANGES stays in the counter list so
// runs compare; nothing takes a ranges lock now, it reads 0.)
void Add(uint32_t addr, uint32_t width) {
  if (!Enabled() || width == 0 || addr == 0) return;
  if (uint64_t(addr) + width > 0x100000000ull) width = uint32_t(0x100000000ull - addr);
  MarkRange(addr, width);
}

}  // namespace wwe2k14::storewatch
#endif

//@ hook_units: after=da39a3ee5e6b#29 replaces=2 wrap=1 lines=29
#if defined(WWE2K14_COVERAGE) && (!(!defined(WWE2K14_COVERAGE) && !defined(WWE2K14_STW_TEST)))
// Slow path of a store to a watched page: kept only when it overlaps a watched range.
// S110 STW4: the range test is the lock-free byte test (the inline one, exact); the old 256-entry range-test cache and the range
// lock are gone (S_OUT_CACHE_HIT / S_OUT_NOOV_CACHED stay in the counter list, now always 0). Then Record: the thread's row set
// (no lock), else the global set under the rows mutex.
// The site word `last` is set to (lr << 32 | addr) once recorded: the same address with ANOTHER lr is not hidden by it.
extern "C" void wwe2k14_stw_hit(uint64_t* last, const char* func, uint32_t line, uint32_t addr, uint32_t width, uint32_t lr) {
  namespace sw = wwe2k14::storewatch;
  namespace frc = wwe2k14::frc;
  frc::Block& cb = frc::Reg();
  const uint32_t ro = width ? 0u : (uint32_t)frc::kRawOff;  // REX_RAW_ADDR is counted apart
  ++cb.n[frc::S_OUT + ro];
  if (!sw::Enabled()) {
    ++cb.n[frc::S_OUT_OFF + ro];
    return;
  }
  const uint64_t word = ((uint64_t)lr << 32) | addr;
  const uint32_t site = (uint32_t)(uintptr_t)last;
  if (!wwe2k14_stw_bytes(addr, width)) {
    ++cb.n[frc::S_OUT_NOOV + ro];
    return;
  }
  const sw::Rec rec = sw::Record(func, line, addr, width, lr);
  ++cb.n[frc::S_OUT_THREAD_SET + ro + (uint32_t)rec];
  __atomic_store_n(last, word, __ATOMIC_RELAXED);
  wwe2k14_stw_install(site, addr, lr);  // recorded (or found recorded, or lr-capped as before): later stores here return inline
}
// Guest TUs register their counter block through this (feedrec_counts.h).
extern "C" void wwe2k14_frc_register(void* block) { wwe2k14::frc::RegisterBlock(static_cast<wwe2k14::frc::Block*>(block)); }

#endif
