// wwe2k14 - S105 A6S: drop the loader's RAM file-cache COPY (a 360 habit; fixes the Move-set screen deadlock on slow machines, A6).
// Hook: sub_82C54DE0 (r3 = cache object [0x839400AC], r4 = request; the only caller sub_82C3D490 @0x82C3D53C ignores r3). Guest loader code on
// the read-end thread: runs in both builds (not under REX_HOOK_RAW(sub_82C04DF0)). No Win32 calls (Android). Decision: loader_cache_skip_pred.h.
#pragma once

#include "loader_cache_skip_pred.h"
#ifndef WWE2K14_LCS_UNIT  // the unit (tools/tests/loader_cache_skip_test.cpp) stubs the SDK and runs this hook itself
#include "load_probe.h"  // SafeRead32
REX_EXTERN(sub_82C54580);  // the cache's move of a request's buffer into a cache record (r3 = cache object, r4 = request)
#endif

REXCVAR_DECLARE(bool, wwe2k14_loader_cache_copy);

// SKIP-ORIGINAL: the cache insert that would copy is skipped (CacheInsertSkips: answers 0, the game's "not cached"); the move path runs the original
REX_HOOK_RAW(sub_82C54DE0) {
  using namespace wwe2k14::loader_cache;
  using wwe2k14::load_probe::SafeRead32;
  uint32_t cache = 0, f140 = 0, f116 = 0;
  const uint32_t req = ctx.r4.u32, r3in = ctx.r3.u32;
  const bool sw = REXCVAR_GET(wwe2k14_loader_cache_copy);
  const bool ok = !sw && SafeRead32(0x839400ACu, &cache) && cache == r3in &&
                  wwe2k14::safe_pages::PlausibleGuestPtr(req, 144) && SafeRead32(req + 140, &f140) && SafeRead32(req + 116, &f116);
  if (!ok) {  // switch on, or any check failed: the game's own code, unchanged
    bool log = false;
    if (!sw) {  // a guard failed with the fix enabled: say so (the copy and the deadlock are back)
      const bool first = g_fallback.load(std::memory_order_relaxed) == 0;
      log = NoteFallback();
      if (first)
        REXLOG_WARN("[wwe2k14][load][cache] guard failed, running the game's own copy: r3={:08X} cacheword={:08X} req={:08X}", r3in, cache, req);
    }
    __imp__sub_82C54DE0(ctx, base);
    if (log)
      REXLOG_INFO("[wwe2k14][load][cache] census: copy requests skipped {} moved {} fallback {}", g_skipped.load(std::memory_order_relaxed),
                  g_moved.load(std::memory_order_relaxed), g_fallback.load(std::memory_order_relaxed));
    return;
  }
  bool log;
  if (!CacheInsertSkips(f140, f116)) {  // the MOVE path: the game's own code (no copy, no allocation)
    __imp__sub_82C54DE0(ctx, base);
    if (ctx.r3.u32 != 1) {  // the size gate refused (the loader heap is not bigger than the file): nothing moved
      // S113 LOADBIG: on the console the gate never met a loader-allocated buffer (the loader heap could not hold one that big); ours
      // came from an overflow heap (cpu_heap_overflow::Retry). Its owner is a cache record, as for every loader buffer: the game's own
      // move (sub_82C54580) makes it one. Any other refusal is left as the game left it.
      uint32_t buf = 0, word = 0;
      if (!(SafeRead32(req + 96, &buf) && buf > 4 && SafeRead32(buf - 4, &word) && MovesPastSizeGate(word))) return;
      ctx.r3.u64 = r3in;
      ctx.r4.u64 = req;
      sub_82C54580(ctx, base);
      ctx.r3.u64 = 1;  // the game's "moved" (its only caller discards r3)
    }
    log = NoteMove();
  } else {
    log = NoteSkip();
    ctx.r3.u64 = 0;  // the game's own "not cached" result; no other register needs restoring (the caller discards r3)
  }
  if (log)
    REXLOG_INFO("[wwe2k14][load][cache] census: copy requests skipped {} moved {} fallback {}", g_skipped.load(std::memory_order_relaxed),
                g_moved.load(std::memory_order_relaxed), g_fallback.load(std::memory_order_relaxed));
}

REXCVAR_DECLARE(bool, wwe2k14_loader_cache_hits);

// S110 CACHEHIT: drop the loader's cache NAME HIT (360 habit, docs\renderer\360_HABITS.md row 20; docs\research\s110\GUESTRENDER.md).
// The game: the worker (sub_82C37070 +218, the only caller) asks sub_82C54A00(cache, request) first; it matches the request's entry NAME
// (+50, e.g. /SSFB/0400) against every kept record (state 11, data != 0) and on a hit hands that record's bytes over and the request skips
// the open and the read (state 9). Why we drop it: a seat bind changes which file a name means at run time, so the hit returns the previous
// occupant's bytes; on a PC the OS file cache serves re-reads. A miss is the worker's normal path (+250 on): on a miss the function only
// enters and leaves the cache section (flag +28 1 -> 0) and returns 0, so answering 0 leaves nothing half-done. The inserts (moves above)
// stay: they give a loader-allocated buffer its owner. The count is of dropped LOOKUPS, not of real hits (the original is not run, so a
// hit cannot be told from a miss).
// SKIP-ORIGINAL: the loader cache NAME HIT is dropped: answers 0 "not in the cache" (the comment above); every other cache runs the original
REX_HOOK_RAW(sub_82C54A00) {
  using namespace wwe2k14::loader_cache;
  using wwe2k14::load_probe::SafeRead32;
  uint32_t cache = 0;
  if (!REXCVAR_GET(wwe2k14_loader_cache_hits) && SafeRead32(0x839400ACu, &cache) && cache == ctx.r3.u32) {
    ctx.r3.u64 = 0;  // "not in the cache"
    if (NoteHitDropped())
      REXLOG_INFO("[wwe2k14][load][cache] census: copy requests skipped {} moved {} fallback {} name lookups dropped {}",
                  g_skipped.load(std::memory_order_relaxed), g_moved.load(std::memory_order_relaxed),
                  g_fallback.load(std::memory_order_relaxed), g_hits_dropped.load(std::memory_order_relaxed));
    return;
  }
  __imp__sub_82C54A00(ctx, base);
}
