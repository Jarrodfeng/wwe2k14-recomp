// wwe2k14 - kernel export overrides: MmAllocatePhysicalMemoryEx (S115 LONGPOLE: moved verbatim out of src/kernel_overrides.h, which declares it;
// the REX_HOOK line is in src/kernel_overrides.hooks.cpp). This unit includes only the features this body calls.
#include "kernel_overrides.h"
#include "flight_recorder.h"  // FlightCall, kFlightPAlloc (--wwe2k14_flight_recorder, Session 8 task 11)

namespace wwe2k14 {

inline std::atomic<uint32_t> g_phys_alloc_fast_failed{0};
inline std::atomic<uint32_t> g_phys_alloc_fast_fail_mismatch{0};
inline std::atomic<uint32_t> g_phys_alloc_calls{0};
inline std::atomic<uint32_t> g_phys_alloc_failures{0};
inline std::atomic<uint32_t> g_phys_alloc_offset_ignored{0};
inline std::atomic<uint32_t> g_phys_alloc_failure_streak{0};  // consecutive failures since the last success
inline std::atomic<bool> g_phys_heap_map_dumped{false};
inline std::atomic<uint32_t> g_phys_alloc_real_failures{0};  // S110 CASCRASH: failures outside the game's free-memory probes

// S110 CASCRASH: what occupies the physical range [lo, hi], read from the parent physical heap's page table (every physical view,
// 4 KB / 64 KB / 16 MB pages, allocates through it: PhysicalHeap::AllocRange). One clause for the failure line. Failure path only.
inline std::string PhysRangeCensus(uint32_t lo, uint32_t hi) {
  auto* heap = REX_KERNEL_MEMORY()->GetPhysicalHeap();
  if (!heap || !heap->heap_size()) return "census: no physical heap";
  const uint32_t first = heap->heap_base(), last = first + (heap->heap_size() - 1);
  lo &= ~0xFFFu;
  if (lo < first) lo = first;
  if (hi > last) hi = last;
  if (hi < lo) return "census: empty range";
  uint64_t used = 0, free_bytes = 0, largest_free = 0, largest_used = 0;
  uint32_t used_regions = 0, free_runs = 0;
  for (uint64_t at = lo; at <= hi;) {
    rex::memory::HeapAllocationInfo info{};
    if (!heap->QueryRegionInfo(uint32_t(at), &info) || !info.region_size) break;
    uint64_t len = info.region_size;
    if (at + len > uint64_t(hi) + 1) len = uint64_t(hi) + 1 - at;
    if (info.state) {
      used += len;
      ++used_regions;
      if (len > largest_used) largest_used = len;
    } else {
      free_bytes += len;
      ++free_runs;
      if (len > largest_free) largest_free = len;
    }
    at += len;
  }
  return fmt::format("census of {:08X}-{:08X}: used {} KB in {} regions (largest {} KB), free {} KB in {} runs (largest free run {} KB)",
                     lo, hi, used >> 10, used_regions, largest_used >> 10, free_bytes >> 10, free_runs, largest_free >> 10);
}

// GuestCallerForLog: who asked for a failing request (guest_caller_log.h).

uint32_t MmAllocatePhysicalMemoryExOverride(uint32_t flags, uint32_t region_size,
                                                   uint32_t protect_bits, uint32_t min_addr,
                                                   uint32_t max_addr, uint32_t alignment) {
  ++g_phys_alloc_calls;
  g_frame_mem_probes.fetch_add(1, std::memory_order_relaxed);  // Session 73 (frame_stats.h)
  uint32_t call_min = min_addr, call_max = max_addr;
  // Same condition as Xenia (xboxkrnl_memory.cc): only ranged allocations with both bounds set.
  if (min_addr && max_addr && REXCVAR_GET(wwe2k14_ignore_offset_for_ranged_allocations)) {
    uint32_t page_size = (protect_bits & rex::X_MEM_LARGE_PAGES)  ? 64 * 1024
                         : (protect_bits & rex::X_MEM_16MB_PAGES) ? 16 * 1024 * 1024
                                                                  : 4 * 1024;
    auto* heap = static_cast<rex::memory::PhysicalHeap*>(
        REX_KERNEL_MEMORY()->LookupHeapByType(true, page_size));
    uint32_t offset = heap ? heap->GetPhysicalAddress(heap->heap_base()) : 0;
    if (offset) {
      // ReXGlue subtracts `offset` from both bounds; pre-adding it is equivalent to Xenia's offset = 0.
      call_min = min_addr > 0xFFFFFFFFu - offset ? 0xFFFFFFFFu : min_addr + offset;
      call_max = max_addr > 0xFFFFFFFFu - offset ? 0xFFFFFFFFu : max_addr + offset;
      if (++g_phys_alloc_offset_ignored == 1) {
        REXLOG_INFO("[wwe2k14][mem] ignore_offset_for_ranged_allocations applied for the first time: "
                    "size=0x{:X} min=0x{:X} max=0x{:X} offset=0x{:X}", region_size, min_addr, max_addr, offset);
      }
    }
  }
  FlightCall flight(kFlightPAlloc, region_size, protect_bits, min_addr, max_addr);  // no-op unless the recorder is on
  // Session 15 (A3): a ranged request that cannot fit its range fails at once (see wwe2k14_phys_alloc_fast_fail). The
  // SDK rounds the size and alignment up to the page size, aligns the range's ends to the alignment (the top end up)
  // and counts 4 KB pages in the parent heap, so the most it can offer is span + alignment + one page; the 64 KB is
  // extra margin.
  bool fast_failed = false;
  if (min_addr && max_addr && call_max >= call_min && REXCVAR_GET(wwe2k14_phys_alloc_fast_fail)) {
    const uint64_t ps = (protect_bits & rex::X_MEM_LARGE_PAGES)  ? 64 * 1024
                        : (protect_bits & rex::X_MEM_16MB_PAGES) ? 16 * 1024 * 1024
                                                                 : 4 * 1024;
    const uint64_t size = (uint64_t(region_size) + ps - 1) / ps * ps;
    const uint64_t align = (uint64_t(alignment) + ps - 1) / ps * ps;
    fast_failed = size > uint64_t(call_max) - call_min + align + ps + 0x10000;
  }
  uint32_t result = 0;
  if (fast_failed) {
    ++g_phys_alloc_fast_failed;
    if (REXCVAR_GET(wwe2k14_phys_alloc_fast_fail_verify)) {
      result = rex::kernel::xboxkrnl::MmAllocatePhysicalMemoryEx_entry(flags, region_size, protect_bits, call_min,
                                                                       call_max, alignment);
      if (result) {
        REXLOG_WARN("[wwe2k14][mem] fast_fail MISMATCH #{}: the SDK satisfied size=0x{:X} min=0x{:X} max=0x{:X} "
                    "align=0x{:X} protect=0x{:X} at 0x{:08X} (kept)",
                    ++g_phys_alloc_fast_fail_mismatch, region_size, call_min, call_max, alignment, protect_bits,
                    result);
      }
    }
    flight.Done(result);
  } else {
    result = flight.Done(rex::kernel::xboxkrnl::MmAllocatePhysicalMemoryEx_entry(
        flags, region_size, protect_bits, call_min, call_max, alignment));
  }
  if (!result) {
    uint32_t n = ++g_phys_alloc_failures;
    // S113: a window's own try under --wwe2k14_mem_unbound is a first choice, not a failure of the request: it does not start a
    // streak, so the pool's success right after it logs no "succeeded after" line (one per overflow, unthrottled, before).
    if (!gpu_window_overflow::t_window_try) ++g_phys_alloc_failure_streak;
    // S110 CASCRASH (report 046): a failure outside the game's free-memory probe is a request the game needed. sub_8225F650 hands
    // the 0 on and callers such as the model vertex-buffer build (sub_82BD7790) use it untested: a guest null read a few
    // instructions later. The budget below was spent by probe failures in the first load, so that failure had no line. These have
    // their own count and are always logged (the first 64, then every 64th), with what occupies the range that was searched.
    // S113 GPUGROW: a window's own try under --wwe2k14_mem_unbound is not one (gpu_window_overflow.h asks the whole GPU pool next and
    // that ask, if it fails too, is logged here as the real failure).
    if (!native_mem_probe::t_in_probe && !gpu_window_overflow::t_window_try) {
      const uint32_t r = ++g_phys_alloc_real_failures;
      if (r <= 64 || r % 64 == 0) {
        REXLOG_ERROR("[wwe2k14][mem] MmAllocatePhysicalMemoryEx REAL failure #{} (outside a free-memory probe; the game may use "
                     "the 0 untested): size=0x{:X} protect=0x{:X} min=0x{:X} max=0x{:X} align=0x{:X} flags=0x{:X} "
                     "offset_ignored={} fast_failed={} frame={}; {}; {}",
                     r, region_size, protect_bits, min_addr, max_addr, alignment, flags, call_min != min_addr, fast_failed,
                     g_guest_frame.load(std::memory_order_relaxed), GuestCallerForLog(), PhysRangeCensus(call_min, call_max));
      }
    }
    if (n <= 40 || n % 500 == 0) {
      REXLOG_WARN("[wwe2k14][mem] MmAllocatePhysicalMemoryEx failed #{} (of {} calls): size=0x{:X} "
                  "protect=0x{:X} min=0x{:X} max=0x{:X} align=0x{:X} flags=0x{:X} offset_ignored={} "
                  "fast_failed={} (fast {} in all)",
                  n, g_phys_alloc_calls.load(), region_size, protect_bits, min_addr, max_addr,
                  alignment, flags, call_min != min_addr, fast_failed, g_phys_alloc_fast_failed.load());
    }
    // Once per run: show what occupies guest memory when a big (>=16 MB) request first fails.
    if (region_size >= 0x1000000 && !g_phys_heap_map_dumped.exchange(true)) {
      REXLOG_WARN("[wwe2k14][mem] first failed request >= 16 MB; dumping guest memory map:");
      REX_KERNEL_MEMORY()->DumpMap();
    }
  } else if (uint32_t streak = g_phys_alloc_failure_streak.exchange(0)) {
    REXLOG_WARN("[wwe2k14][mem] MmAllocatePhysicalMemoryEx succeeded after {} failures: size=0x{:X} "
                "({} MB) at 0x{:08X} protect=0x{:X}",
                streak, region_size, region_size >> 20, result, protect_bits);
  }
  return result;
}

}  // namespace wwe2k14
