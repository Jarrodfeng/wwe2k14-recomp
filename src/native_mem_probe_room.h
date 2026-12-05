// wwe2k14 - S112 MEMPROBE (docs\research\s112\MEMPROBE.md): the SDK side of src\native_mem_probe_core.h. Measure answers the game's
// ranged free-memory probe (sub_8225ED80: r3 min, r4 max, r5 protect) from the parent physical heap's page table, read once, with
// no allocation: it works out the page range the probe's own requests would search, by the same steps they take,
//   1. src\kernel_overrides.h MmAllocatePhysicalMemoryExOverride: the ignore-offset bounds (--wwe2k14_ignore_offset_for_ranged_
//      allocations) and the fast fail (--wwe2k14_phys_alloc_fast_fail: a request larger than its range plus every rounding is refused);
//   2. the SDK's MmAllocatePhysicalMemoryEx_entry: the protection check, the view heap of the protect word's page size, the bounds
//      moved into it;
//   3. PhysicalHeap::AllocRange: the bounds clamped to the view and turned into physical (parent) addresses;
//   4. BaseHeap::AllocRange on the parent: both ends rounded up to the 64 KB alignment, the low / high page numbers;
// then hands the free runs of that range to Answer. False = a shape this does not model (16 MB pages, no heaps): the caller runs the
// allocating search (native_mem_probe.h Run) as before.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include <rex/cvar.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xtypes.h>

#include "native_mem_probe_core.h"

REXCVAR_DECLARE(bool, wwe2k14_ignore_offset_for_ranged_allocations);
REXCVAR_DECLARE(bool, wwe2k14_phys_alloc_fast_fail);

namespace wwe2k14::native_mem_probe {

// The SDK's rex::align on 32-bit values (it wraps the same way).
inline uint32_t AlignUp32(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

inline bool Measure(uint32_t min, uint32_t max, uint32_t protect, Room* out) {
  namespace mem = rex::memory;
  *out = Room{};
  if (!min || !max) return false;  // the ranged probe passes both bounds; anything else keeps the allocating search
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory) return false;
  // 2. (first check of the entry) without a read or read-write bit every request fails: the probe's words stay 0.
  if (!(protect & (rex::X_PAGE_READONLY | rex::X_PAGE_READWRITE))) return true;
  const uint32_t vps = (protect & rex::X_MEM_LARGE_PAGES) ? 0x10000u : (protect & rex::X_MEM_16MB_PAGES) ? 0x1000000u : 0x1000u;
  if (vps > kUnitBytes) return false;  // 16 MB pages round every request past the probe's units: not modelled
  auto* view = static_cast<mem::PhysicalHeap*>(memory->LookupHeapByType(true, vps));
  mem::BaseHeap* parent = memory->GetPhysicalHeap();
  if (!view || !parent || !view->heap_size() || !parent->heap_size()) return false;
  const uint32_t pps = parent->page_size();
  if (!pps || kUnitBytes % pps) return false;
  // 1. The override's bounds and its fast-fail limit (a size above `limit` never reaches the SDK).
  const uint32_t offset = view->GetPhysicalAddress(view->heap_base());
  uint32_t cmin = min, cmax = max;
  if (REXCVAR_GET(wwe2k14_ignore_offset_for_ranged_allocations) && offset) {
    cmin = min > 0xFFFFFFFFu - offset ? 0xFFFFFFFFu : min + offset;
    cmax = max > 0xFFFFFFFFu - offset ? 0xFFFFFFFFu : max + offset;
  }
  uint64_t limit = UINT64_MAX;
  if (cmax >= cmin && REXCVAR_GET(wwe2k14_phys_alloc_fast_fail))
    limit = uint64_t(cmax) - cmin + kUnitBytes /* the 64 KB alignment, page-rounded */ + vps + 0x10000u;
  // 2. The entry: the bounds into the view heap.
  const uint32_t vbase = view->heap_base(), vsize = view->heap_size();
  const uint32_t smin = cmin > offset ? cmin - offset : 0u, smax = cmax > offset ? cmax - offset : 0u;
  uint32_t lo = vbase + std::min(smin, vsize - 1), hi = vbase + std::min(smax, vsize - 1);
  // 3. PhysicalHeap::AllocRange: clamped to the view, then the parent's (physical) addresses.
  lo = std::max(vbase, lo);
  hi = std::min(vbase + (vsize - 1), hi);
  const uint32_t plo = view->GetPhysicalAddress(lo), phi = view->GetPhysicalAddress(hi);
  // 4. BaseHeap::AllocRange on the parent: the ends rounded up to the alignment, then its page numbers.
  const uint32_t pbase = parent->heap_base(), psize = parent->heap_size();
  const uint32_t alo = std::max(pbase, AlignUp32(plo, kUnitBytes));
  const uint32_t ahi = std::min(pbase + (psize - 1), AlignUp32(phi, kUnitBytes));
  if (ahi < alo) return true;  // the SDK's invalid range: every request fails
  const uint32_t pages = psize / pps;
  Shape s;
  s.low_page = std::min(pages - 1, (alo - pbase) / pps);
  s.high_page = std::min(pages - 1, (ahi - pbase) / pps);
  if (s.high_page < s.low_page) return true;
  s.stride = kUnitBytes / pps;
  s.unit_pages = kUnitBytes / pps;
  s.mb_pages = 0x100000u / pps;
  s.big_reaches = 0x100000u <= limit;
  s.small_reaches = kUnitBytes <= limit;
  const uint64_t limit_units = limit / kUnitBytes;
  s.max_units = uint32_t(std::min<uint64_t>(kMaxSearchUnits, limit_units));
  // The free runs of the range, region by region (QueryRegionInfo: a free region runs to the next used page; a used one to the end
  // of its allocation).
  std::vector<FreeRun> runs;
  for (uint64_t page = s.low_page; page <= s.high_page;) {
    mem::HeapAllocationInfo info{};
    if (!parent->QueryRegionInfo(pbase + uint32_t(page * pps), &info) || info.region_size < pps) return false;
    const uint64_t n = info.region_size / pps;
    if (!info.state) runs.push_back({uint32_t(page), uint32_t(std::min<uint64_t>(page + n - 1, s.high_page))});
    page += n;
  }
  *out = Answer(s, runs.data(), runs.size());
  return true;
}

}  // namespace wwe2k14::native_mem_probe
