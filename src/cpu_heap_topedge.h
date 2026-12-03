// wwe2k14 - S113 TOPEDGE (docs\research\s113\TOPEDGE.md): the hook of the game's top-down CYMem search sub_82C2F3E0. A GAME BUG FIX
// (GBF-4, docs\GAME_BUG_FIXES.md; Jarrod 2026-12-02: "Apply always as a game bug level fix"): it DEPARTS FROM THE GAME ON PURPOSE and
// applies always, with no switch (the game's unsigned fit test reads an empty free block on a heap's last cell as fitting any request and
// carves the new block inside the live block below). The logic and why are in src\cpu_heap_topedge_core.h. The hook enters the lock of the heap it reads (the one the original will search) before it reads the
// free list and leaves it after the original, as the original does around its own search: its one caller, sub_82C2F5A8, holds the
// lock of the heap IT read, which can be another heap for a thread outside the thread table (entry 0's heap word is shared by every
// such thread, sub_82C2D840 writes it; S113 TOPEDGE review). The critical sections are recursive, so in the common case this is a
// second entry of the lock the caller holds; the order is the original's own (the caller's lock, then this heap's).
//   - The heap's only free block is its empty top cell: the corrected search finds nothing, so the answer is 0 without the original
//     (whose only other work is entering and leaving the lock its caller holds); sub_82C2F5A8's 0 then reaches the overflow retry
//     (cpu_heap_overflow::Retry) as a full heap's does.
//   - The empty top cell is the free list's tail behind other free blocks: unlinked for the original's search (Hide), linked back
//     after it (Restore).
//   - Otherwise the original runs untouched.
#pragma once

#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "cpu_heap_overflow.h"  // the hooked sub_82C2D8C0 (the overflow heap inside a retry); cpu_heap_overflow_core.h's Desc
#include "cpu_heap_topedge_core.h"
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::Ld32 / St32 (guest big-endian words)

REX_EXTERN(__imp__sub_82C2F3E0);  // CYMem top-down search (r3 = 16-byte units, r4 = tag) -> r3 block or 0

namespace wwe2k14::cpu_heap_topedge {

// The heap whose top cell this thread unlinked for the original's search (0 = none) and its cell count.
inline thread_local uint32_t t_hidden_start = 0;
inline thread_local uint32_t t_hidden_cells = 0;
inline thread_local uint32_t t_lock = 0;  // the heap lock Before entered (0 = none), left by After
inline std::atomic<uint64_t> g_seen{0};  // bit k: heap k's empty top cell was met (its first time is logged)
inline std::atomic<uint64_t> g_met{0};   // top-down searches that met one

// Before the original. True = the answer is 0 (the empty top cell is the heap's only free block); false = run the original (the top
// cell unlinked first when it is the list's tail behind other free blocks). r3..r5 and lr are put back. The heap's lock is entered
// here (when the heap is a valid slot) and left by After, which every path runs.
inline bool Before(PPCContext& ctx, uint8_t* base) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  namespace mp = wwe2k14::native_mem_probe;
  t_hidden_start = 0, t_lock = 0;
  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, r5 = ctx.r5.u64, lr = ctx.lr;
  sub_82C2D8C0(ctx, base);  // the heap the original will search: the same call it makes first
  const uint32_t heap = ctx.r3.u32;
  const uint32_t table = mp::Ld32(base, cho::kHeapTablePtr);
  if (table && heap < cho::kHeapSlots) {
    ctx.r3.u64 = cho::Lock(heap), ctx.lr = lr;
    __imp__RtlEnterCriticalSection(ctx, base);
    t_lock = cho::Lock(heap);
  }
  ctx.r3.u64 = r3, ctx.r4.u64 = r4, ctx.r5.u64 = r5, ctx.lr = lr;
  if (!t_lock) return false;
  const uint32_t d = cho::Desc(table, heap), start = mp::Ld32(base, d), end = mp::Ld32(base, d + 4);
  if (!start || end <= start) return false;
  const uint32_t n = (end - start) >> 4;
  uint32_t pred = 0;
  if (!TopCellFree([&](uint32_t a) { return mp::Ld32(base, a); }, start, n, &pred)) return false;
  const uint64_t met = g_met.fetch_add(1, std::memory_order_relaxed) + 1;
  if (!(g_seen.fetch_or(1ull << heap, std::memory_order_relaxed) & (1ull << heap)))
    REXLOG_INFO("[wwe2k14][heapgrow] heap {}: its last cell is an empty free block, which the game's top-down search would fit to a "
                "{}-cell request and carve inside the block below; the search skips it ({}; {} met so far)",
                heap, ctx.r3.u32, pred ? "other free blocks searched" : "no other free block: 0", met);
  if (!pred) return true;
  Hide([&](uint32_t a, uint32_t v) { mp::St32(base, a, v); }, start, n, pred);
  t_hidden_start = start, t_hidden_cells = n;
  return false;
}

// After the original (or in place of it): the top cell Before unlinked is linked back as the free list's tail, then the lock Before
// entered is left. r3 (the original's answer) and lr are put back.
inline void After(PPCContext& ctx, uint8_t* base) {
  namespace mp = wwe2k14::native_mem_probe;
  if (t_hidden_start) {
    const uint32_t start = t_hidden_start, n = t_hidden_cells;
    t_hidden_start = 0;
    if (!Restore([&](uint32_t a) { return mp::Ld32(base, a); }, [&](uint32_t a, uint32_t v) { mp::St32(base, a, v); }, start, n))
      REXLOG_WARN("[wwe2k14][heapgrow] the heap at 0x{:08X}: its free list did not walk after the top-down search; its empty top "
                  "cell was left unlinked",
                  start);
  }
  if (!t_lock) return;
  const uint64_t r3 = ctx.r3.u64, lr = ctx.lr;
  ctx.r3.u64 = t_lock;
  t_lock = 0;
  __imp__RtlLeaveCriticalSection(ctx, base);
  ctx.r3.u64 = r3, ctx.lr = lr;
}

}  // namespace wwe2k14::cpu_heap_topedge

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
