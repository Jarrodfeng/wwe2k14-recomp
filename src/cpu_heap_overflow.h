// wwe2k14 - S113 CPUGROW (docs\research\s113\CPUGROW.md): the hooks, the switch and the log lines of src\cpu_heap_overflow_core.h
// (the game's heap structure and why this form are there). A CYMem allocation that finds its heap full is asked once more, by the
// game's own allocator, in an overflow heap (ids 56..63) laid over guest virtual memory; the block is then the game's in every way
// (its free, its size, its tag byte), and a re-cut of its heap frees it with the heap's own blocks.
//   sub_82C2D8C0 (the current thread's heap id): answers the overflow heap while this thread is inside a retry (t_heap_override),
//     the original otherwise.
//   sub_82C2DCD8 / sub_82C2F5A8 (hooked in src\heap_alloc_log.h, which calls Retry after the original) and sub_82C2F718 (here):
//     a 0 from an elastic heap is asked again in each overflow heap in turn, a new one laid when all are full (up to 8).
//   sub_82C2EA70 / sub_82C2F000 (the re-cuts) name the heaps they reset (t_release_first / t_release_last); sub_82C2DC88, the
//     re-cut's first call, enters all 64 heap locks (56..63 among them) and keeps them to the re-cut's end: right after it, under
//     those locks, the overflow blocks of the heaps being reset are freed (no other thread can allocate or free in any heap then).
// --wwe2k14_mem_unbound (default on); off: every hook runs the original only (the console's fixed heaps, a full heap returns 0).
// Overflow blocks are CPU data in guest VIRTUAL memory: no GPU fetch can reach them (the game's GPU data goes to the physical
// windows, sub_8225FB30 bit 31 -> sub_8225F650; docs\research\s110\MEMPLAN.md section 1).
#pragma once

#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "cpu_heap_overflow_core.h"
#include "native_mem_probe.h"  // wwe2k14::native_mem_probe::Ld32 / St32 (guest big-endian words)

REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);

REX_EXTERN(__imp__sub_82C2D8C0);  // the current thread's heap id (word 8 of its entry in the table at 0x8392F670)
REX_EXTERN(__imp__sub_82C2F718);  // CYMem aligned allocate (r3 bytes, r4 alignment, r5 tag) -> r3 block or 0
REX_EXTERN(__imp__sub_82C2EA70);  // CYMem re-cut from heap r3 (resets heaps r3..54)
REX_EXTERN(__imp__sub_82C2F000);  // CYMem re-cut of heaps r3..r4 (22..43); hands over to sub_82C2EA70 when r4 is heap 55
REX_EXTERN(__imp__sub_82C2DC88);  // the re-cuts' first call: enters the 64 heap locks from 0x8392F8B0 (left at the re-cut's end)
REX_EXTERN(sub_82C2E808);         // CYMem free (r3 = the block): the heap from [block-4] & 255
REX_EXTERN(__imp__RtlEnterCriticalSection);
REX_EXTERN(__imp__RtlLeaveCriticalSection);

namespace wwe2k14::cpu_heap_overflow {

// The overflow heap this thread's allocation is being asked in, -1 outside a retry (read by the sub_82C2D8C0 hook).
inline thread_local int32_t t_heap_override = -1;
// > 0 while sub_82C2F718's first try runs: its inner sub_82C2F5A8 must not retry on its own, because sub_82C2E208 after it
// re-reads the current heap and would fix the block up in the wrong heap; sub_82C2F718 as a whole is retried instead.
inline thread_local uint32_t t_inner = 0;

struct InnerTry {
  InnerTry() { ++t_inner; }
  ~InnerTry() { --t_inner; }
  InnerTry(const InnerTry&) = delete;
  InnerTry& operator=(const InnerTry&) = delete;
};

// The heaps the re-cut running on this thread resets (-1 outside one, or with the switch off): set by the sub_82C2EA70 /
// sub_82C2F000 hooks for the length of the original, read by the sub_82C2DC88 hook. The previous values are put back, so the
// sub_82C2F000 -> sub_82C2EA70 hand-over (r4 = 55, where the outer hook sets nothing) keeps the inner range only.
inline thread_local int32_t t_release_first = -1;
inline thread_local int32_t t_release_last = -1;

struct ReleaseRange {
  int32_t first_was = t_release_first, last_was = t_release_last;
  ReleaseRange(bool on, uint32_t first, uint32_t last) {
    if (on) t_release_first = int32_t(first), t_release_last = int32_t(last);
  }
  ~ReleaseRange() { t_release_first = first_was, t_release_last = last_was; }
  ReleaseRange(const ReleaseRange&) = delete;
  ReleaseRange& operator=(const ReleaseRange&) = delete;
};

// One allocation as the game asked it: the argument registers and its size in bytes (for the chunk size and the log).
struct Ask {
  uint64_t r3 = 0, r4 = 0, r5 = 0;
  uint32_t bytes = 0;
  uint32_t units = 0;  // sub_82C2F718 only: the cells it asks (AlignedUnits); 0 = the loader's never-fit test is off (S113 LOADBIG)
};

inline std::mutex g_grow_mutex;               // laying a new chunk
inline std::atomic<uint32_t> g_chunks{0};     // chunks laid (ids kFirstChunk .. kFirstChunk + g_chunks - 1)
inline std::atomic<bool> g_no_room{false};    // the 8 slots are used or a standard chunk was refused: no more chunks laid
inline std::atomic<bool> g_too_big_logged{false};  // a request no chunk can hold was logged once
inline std::atomic<uint64_t> g_seen_heaps{0};  // bit k: heap k has overflowed (its first time is logged)
inline std::atomic<uint64_t> g_served{0};      // overflow blocks handed out
inline std::atomic<uint64_t> g_released{0};    // overflow blocks freed by re-cuts

inline uint32_t LoaderHeap(uint8_t* base) {
  const uint32_t obj = wwe2k14::native_mem_probe::Ld32(base, kLoaderObject);
  return obj ? wwe2k14::native_mem_probe::Ld32(base, obj + 76) : kLoaderHeap;
}

// Heap `heap`'s size in 16-byte cells, from its descriptor's first and end words (as sub_82C2F5A8 measures it); 0 when unreadable.
inline uint32_t HeapCells(uint8_t* base, uint32_t heap) {
  namespace mp = wwe2k14::native_mem_probe;
  const uint32_t table = mp::Ld32(base, kHeapTablePtr);
  if (!table) return 0;
  const uint32_t d = Desc(table, heap), start = mp::Ld32(base, d), end = mp::Ld32(base, d + 4);
  return end > start ? (end - start) >> 4 : 0;
}

// Lays chunk number `n` (heap id kFirstChunk + n) for a request of `ask` bytes. Caller holds g_grow_mutex. True when laid.
inline bool LayNew(uint8_t* base, uint32_t n, uint32_t ask) {
  namespace mp = wwe2k14::native_mem_probe;
  const uint32_t bytes = ChunkBytes(ask);
  const uint32_t table = mp::Ld32(base, kHeapTablePtr);
  if (!bytes || !table) return false;
  auto* memory = REX_KERNEL_MEMORY();
  uint32_t address = 0;
  // The 64 KB-page virtual heap (where the game's own virtual allocations live), from the top; the 4 KB-page one if that is full.
  for (const uint32_t page : {0x10000u, 0x1000u}) {
    rex::memory::BaseHeap* heap = memory->LookupHeapByType(false, page);
    if (heap && heap->Alloc(bytes, kChunkAlign, rex::memory::kMemoryAllocationReserve | rex::memory::kMemoryAllocationCommit,
                            rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite, true, &address) &&
        address)
      break;
    address = 0;
  }
  const uint32_t id = kFirstChunk + n;
  if (!address) {
    REXLOG_WARN("[wwe2k14][heapgrow] no overflow room: {} MB of guest virtual memory for overflow heap {} could not be allocated; "
                "this request returns 0, as on the console",
                bytes >> 20, id);
    return false;
  }
  LayChunk([&](uint32_t a, uint32_t v) { mp::St32(base, a, v); }, table, id, address, bytes);
  REXLOG_INFO("[wwe2k14][heapgrow] overflow heap {}: {} MB of guest virtual memory at 0x{:08X}", id, bytes >> 20, address);
  return true;
}

// After the game's allocator `original` returned (r3 = the block or 0): a 0 from an elastic heap is asked again in the overflow
// heaps. Leaves r3 = the block, or 0 when there is no room; lr as the hook got it.
inline void Retry(PPCContext& ctx, uint8_t* base, PPCFunc* original, const Ask& ask) {
  namespace mp = wwe2k14::native_mem_probe;
  if (ctx.r3.u32 != 0 || ask.bytes == 0 || t_heap_override >= 0 || t_inner > 0) return;
  const uint64_t lr = ctx.lr;
  __imp__sub_82C2D8C0(ctx, base);
  const uint32_t heap = ctx.r3.u32;
  ctx.r3.u64 = 0;
  ctx.lr = lr;
  // S113 LOADBIG (docs\research\s113\LOADBIG.md): the loader's cache heap stays bounded (sub_82C54BB0 evicts and asks again), except
  // a read buffer it can NEVER place, bigger than the whole heap: there the game's loop evicts and asks forever (a hang at load). That
  // one ask is served here, unstamped: the game frees it itself (src\loader_cache_skip.h hands it to a cache record, whose eviction
  // or reuse frees it by its heap byte).
  const uint32_t loader = LoaderHeap(base);
  const bool never_fits = IsLoaderHeap(heap, loader) && ask.units && NeverFits(ask.units, HeapCells(base, heap));
  if (!Retried(heap, loader) && !never_fits) return;
  if (NextStep(0, ask.bytes) == Grow::kTooBig) {  // no chunk can hold it (over ~1 GB): the console's 0, nothing spent
    if (!g_too_big_logged.exchange(true))
      REXLOG_WARN("[wwe2k14][heapgrow] heap {}: a request of {} bytes is larger than any overflow heap can be: it returns 0, as on "
                  "the console (logged once)",
                  heap, ask.bytes);
    return;
  }
  const int owner = never_fits ? -1 : OwnerOf(heap);
  uint32_t tried = 0;
  for (;;) {
    const uint32_t have = g_chunks.load(std::memory_order_acquire);
    for (; tried < have; ++tried) {
      const uint32_t id = kFirstChunk + tried;
      ctx.r3.u64 = ask.r3;
      ctx.r4.u64 = ask.r4;
      ctx.r5.u64 = ask.r5;
      ctx.lr = lr;
      t_heap_override = int32_t(id);
      original(ctx, base);
      t_heap_override = -1;
      ctx.lr = lr;
      const uint32_t got = ctx.r3.u32;
      if (!got) continue;
      const uint32_t word = mp::Ld32(base, got - 4);
      if (owner >= 0 && (word & 0xFFu) == id) mp::St32(base, got - 4, Stamp(id, uint32_t(owner)));
      const uint64_t served = g_served.fetch_add(1, std::memory_order_relaxed) + 1;
      if (!(g_seen_heaps.fetch_or(1ull << heap, std::memory_order_relaxed) & (1ull << heap)))
        REXLOG_INFO("[wwe2k14][heapgrow] heap {} is full: {} bytes served from overflow heap {} at 0x{:08X} ({} overflow blocks "
                    "so far)",
                    heap, ask.bytes, id, got, served);
      return;
    }
    if (g_no_room.load(std::memory_order_relaxed)) break;
    std::lock_guard<std::mutex> lock(g_grow_mutex);
    const uint32_t now = g_chunks.load(std::memory_order_acquire);
    if (now != have) continue;  // another thread laid one meanwhile: try it
    if (NextStep(now, ask.bytes) == Grow::kSpent || !LayNew(base, now, ask.bytes)) {
      if ((NextStep(now, ask.bytes) == Grow::kSpent || RefusalEndsGrowth(ask.bytes)) && !g_no_room.exchange(true))
        REXLOG_WARN("[wwe2k14][heapgrow] heap {} is full and the overflow room is spent ({} overflow heaps): {} bytes returns 0, and "
                    "so does every later overflow that the laid heaps cannot hold",
                    heap, now, ask.bytes);
      break;
    }
    g_chunks.store(now + 1, std::memory_order_release);
  }
  ctx.r3.u64 = 0;
  ctx.lr = lr;
}

// Inside a re-cut of heaps first..last, after sub_82C2DC88 entered all 64 heap locks and before the re-cut resets them: their
// overflow blocks are freed with the game's free. The chunk locks are already this thread's (entered again here, as the game's free
// does); sub_82C2E808 takes 0x8392FFB0 inside sub_82C2DE98, after the heap locks, the re-cut's own order (sub_82C2EA70 +2C). No
// other thread can free one of these blocks between the walk and the reset (S113 review: the release used to run before the re-cut's
// original, where a game free of the same block on another thread was a double free). Registers r3..r10 and lr are put back.
inline void Release(PPCContext& ctx, uint8_t* base, uint32_t first, uint32_t last) {
  namespace mp = wwe2k14::native_mem_probe;
  const uint32_t have = g_chunks.load(std::memory_order_acquire);
  const uint32_t table = mp::Ld32(base, kHeapTablePtr);
  if (!have || !table) return;
  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, r5 = ctx.r5.u64, r6 = ctx.r6.u64, r7 = ctx.r7.u64, r8 = ctx.r8.u64,
                 r9 = ctx.r9.u64, r10 = ctx.r10.u64, lr = ctx.lr;
  uint64_t freed = 0;
  bool broken = false;
  for (uint32_t c = 0; c < have; ++c) {
    const uint32_t id = kFirstChunk + c;
    ctx.r3.u64 = Lock(id);
    ctx.lr = lr;
    __imp__RtlEnterCriticalSection(ctx, base);
    std::vector<uint32_t> blocks;
    if (OwnedBlocks([&](uint32_t a) { return mp::Ld32(base, a); }, table, id, first, last, &blocks)) {
      for (const uint32_t b : blocks) {
        ctx.r3.u64 = b;
        ctx.lr = lr;
        sub_82C2E808(ctx, base);
        ++freed;
      }
    } else {
      broken = true;
    }
    ctx.r3.u64 = Lock(id);
    ctx.lr = lr;
    __imp__RtlLeaveCriticalSection(ctx, base);
  }
  ctx.r3.u64 = r3, ctx.r4.u64 = r4, ctx.r5.u64 = r5, ctx.r6.u64 = r6, ctx.r7.u64 = r7, ctx.r8.u64 = r8, ctx.r9.u64 = r9,
  ctx.r10.u64 = r10, ctx.lr = lr;
  const uint64_t total = g_released.fetch_add(freed, std::memory_order_relaxed) + freed;
  if (broken)
    REXLOG_WARN("[wwe2k14][heapgrow] re-cut of heaps {}..{}: an overflow heap's block chain is broken; its blocks were left as they "
                "are",
                first, last);
  if (freed)
    REXLOG_INFO("[wwe2k14][heapgrow] re-cut of heaps {}..{}: {} overflow blocks freed with them ({} freed, {} served in all)", first,
                last, freed, total, g_served.load(std::memory_order_relaxed));
}

}  // namespace wwe2k14::cpu_heap_overflow

// sub_82C2D8C0: inside an overflow retry this thread's heap is the overflow heap being asked; otherwise the game's answer.
REX_HOOK_RAW(sub_82C2D8C0) {
  if (wwe2k14::cpu_heap_overflow::t_heap_override >= 0) {
    ctx.r3.u64 = uint32_t(wwe2k14::cpu_heap_overflow::t_heap_override);
    return;  // SKIP-ORIGINAL: only inside an overflow retry, which runs only with --wwe2k14_mem_unbound on
  }
  __imp__sub_82C2D8C0(ctx, base);
}

// sub_82C2F718 (r3 bytes, r4 alignment, r5 tag): the original (its inner sub_82C2F5A8 does not retry on its own), then the retry
// of the whole aligned allocation in the overflow heaps (switch on only).
// TWICE-ORIGINAL: a 0 from a full elastic heap is asked again in the overflow heaps (cpu_heap_overflow::Retry)
REX_HOOK_RAW(sub_82C2F718) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::Ask ask{ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, cho::AlignedBytes(ctx.r3.u32, ctx.r4.u32),
                     cho::AlignedUnits(ctx.r3.u32, ctx.r4.u32)};
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  {
    cho::InnerTry inner;
    __imp__sub_82C2F718(ctx, base);
  }
  if (grow) cho::Retry(ctx, base, __imp__sub_82C2F718, ask);
}

// sub_82C2EA70 (r3 = the first heap re-cut; it resets heaps r3..54): names them for the sub_82C2DC88 hook (switch on only).
REX_HOOK_RAW(sub_82C2EA70) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::ReleaseRange range(REXCVAR_GET(wwe2k14_mem_unbound), ctx.r3.u32, cho::kCommonHeap);
  __imp__sub_82C2EA70(ctx, base);
}

// sub_82C2F000 (r3..r4 = the heaps re-cut, 22..43): names them for the sub_82C2DC88 hook (switch on only). When r4 is heap 55 it
// hands the whole re-cut to sub_82C2EA70 (+2C..+3C) before its own sub_82C2DC88, and that hook names the heaps.
REX_HOOK_RAW(sub_82C2F000) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  const cho::ReleaseRange range(REXCVAR_GET(wwe2k14_mem_unbound) && ctx.r4.u32 != cho::kRestHeap, ctx.r3.u32, ctx.r4.u32);
  __imp__sub_82C2F000(ctx, base);
}

// sub_82C2DC88 (called only by the two re-cuts, first thing): the original enters the 64 heap locks; then, inside a re-cut hook's
// range, the overflow blocks of the heaps being reset are freed under them.
REX_HOOK_RAW(sub_82C2DC88) {
  namespace cho = wwe2k14::cpu_heap_overflow;
  __imp__sub_82C2DC88(ctx, base);
  if (cho::t_release_first >= 0)
    wwe2k14::cpu_heap_overflow::Release(ctx, base, uint32_t(cho::t_release_first), uint32_t(cho::t_release_last));
}
