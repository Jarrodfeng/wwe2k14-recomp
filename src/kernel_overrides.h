// wwe2k14 - kernel export overrides.
//
// Generated code calls kernel imports through symbols like __imp__MmAllocatePhysicalMemoryEx, which
// rexruntime.lib provides as import thunks. Defining the symbol here wins at link time (ReXGlue wiki,
// "Function Overrides"), so these wrappers run instead and call ReXGlue's own implementation.

#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/perf/timeline.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xio.h>
#include <rex/system/xmemory.h>
#include <rex/system/xtypes.h>

#include <rex/filesystem/entry.h>

#include <atomic>
#include <cctype>
#include <cstdint>
#include <string>

#include "frame_stats.h"
#include "input_script.h"
#include "bookmark.h"  // Session 29: the "that, just now" key (frame-time ring always on, the key in harness runs)
#include "sampling_profiler.h"
#include "file_trace.h"  // --wwe2k14_file_trace (Session 8 task 7, default off)
#include "load_watch.h"  // S105 A6W: the loader watch counters
#include "renderer_scene/game_load_follow.h"  // S110 ENTRBLACK round 5: the arena pac the game opens is asked for at once (pure header)
#include "native_mem_probe.h"  // Session 100 strip-360 D2: the game's free-memory probes by binary search (--wwe2k14_native_mem_probe)
#include "mem_plan.h"  // S110 REPLAN: one boot plan for the game's per-slot memory budgets (--wwe2k14_mem_plan)
#include "cpu_heap_overflow.h"  // S113 CPUGROW: a full CYMem CPU heap is served from overflow heaps in guest virtual memory (--wwe2k14_mem_unbound)
#include "cpu_heap_topedge.h"  // S113 TOPEDGE: the game's top-down CYMem search skips a heap's empty top cell (--wwe2k14_mem_unbound)
#include "gpu_window_overflow.h"  // S113 GPUGROW: a full GPU window is served from the whole GPU pool (--wwe2k14_mem_unbound)
#include "entrance_preread.h"  // S113 ENTPRE: an entrance model row of any size is pre-read, its buffer sized by the row (--wwe2k14_mem_unbound)
#include "guest_peek.h"  // --wwe2k14_peek (Session 8 task 7 menu/UI, default off)
#include "frame_hash.h"  // --wwe2k14_det_hash (Session 8 task 8b, default off)
#include "flight_recorder.h"  // --wwe2k14_flight_recorder (Session 8 task 11, default off)
#include "load_turbo.h"  // --wwe2k14_load_turbo / _boot / _menu (Session 12, default off)
#include <rex/det.h>
#include "boot_skip.h"   // --wwe2k14_skip_boot_screens (Session 12, default off)
#include "event_bus.h"   // --wwe2k14_events (Session 91 step 7, default off): the game's transitions as events
#include "mods.h"        // --wwe2k14_mods (Session 17 item 1A, default off)
#include "step_rate.h"   // --wwe2k14_step_hz (Session 19 item 10, default off)
#include "discord_status.h"  // --wwe2k14_discord (Session 33 item 3, default off)
#include "entrance_music.h"  // --wwe2k14_entrance_music (Session 33 item 5, default off)
#include "entrance_theme.h"  // S112 VICTORYTHEME2: our theme answers the game's own theme post and ends at its stop
#include "user_playlist.h"   // lane 282: USER PLAYLIST plays the mods folder's songs (XMP play request)
#include "music_picker.h"    // lane 291: the USER PLAYLIST song picker (the console Guide's part)
#include "music_preview.h"   // lane 281: custom songs in the Create-an-Entrance MUSIC preview
#include "victory_theme.h"   // S112 VICTORYMGR: a custom theme the music manager plays (the winner's) answers the manager as its own
#include "ultrawide.h"       // --wwe2k14_aspect (Session 33 item 6, default off)
#include "perf_report.h"  // --wwe2k14_perf_report (Session 20 item 9, default off)
#include "half2_hooks.h"  // SDK gpu_native_half2 (Session 48, Half 2: the game's D3D library draws; default off)
#include "scene_crowd.h"  // --wwe2k14_scene_crowd (Session 50 step 3: the crowd as a scene-level pass; default off)

namespace rex::kernel::xboxkrnl {
// ReXGlue's implementations, exported by rexruntime.dll but not declared in the public headers.
// Signatures must match exactly (checked against the mangled names in rexruntime.lib).
uint32_t MmAllocatePhysicalMemoryEx_entry(uint32_t flags, uint32_t region_size, uint32_t protect_bits,
                                          uint32_t min_addr_range, uint32_t max_addr_range,
                                          uint32_t alignment);
uint32_t NtCreateFile_entry(mapped_u32 handle_out, uint32_t desired_access,
                            ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attrs,
                            ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block,
                            mapped_u64 allocation_size_ptr, uint32_t file_attributes, uint32_t share_access,
                            uint32_t creation_disposition, uint32_t create_options);
uint32_t NtOpenFile_entry(mapped_u32 handle_out, uint32_t desired_access,
                          ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attributes,
                          ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block, uint32_t open_options);
void VdSwap_entry(mapped_void buffer_ptr, mapped_void fetch_ptr, mapped_void unk2, mapped_void unk3,
                  mapped_void unk4, mapped_u32 frontbuffer_ptr, mapped_u32 texture_format_ptr,
                  mapped_u32 color_space_ptr, mapped_u32 width, mapped_u32 height);
}  // namespace rex::kernel::xboxkrnl

REXCVAR_DECLARE(bool, wwe2k14_log_file_opens);

// Port of Xenia's ignore_offset_for_ranged_allocations (CLAUDE.md known-good setting for 2K14).
// ReXGlue v0.10.0 deliberately left it out (see the NOTE in src/kernel/xboxkrnl/xboxkrnl_memory.cpp).
REXCVAR_DECLARE(bool, wwe2k14_ignore_offset_for_ranged_allocations);

// Session 15 (A3): the game sizes its memory pools by asking for a block, then 1 MB less, ... until one fits (~480
// tries per pool, 5-8 pools per load; run 1089). Most tries ask for more than their whole min..max range (e.g. 0x1BA00000
// in a 0x680000 range), which ReXGlue rejects before any heap search, but each rejection logs two [error] lines
// ("BaseHeap::Alloc page count too big for requested range" + "PhysicalHeap::Alloc unable to alloc ... parent heap"):
// 9,740 of a run's 11,889 lines, ~6 ms per pool. With this on, a ranged request whose page-rounded size exceeds the
// range plus every rounding the SDK can add (alignment + page size + 64 KB) returns 0 at once: the same result, no
// SDK call. _verify: call the SDK anyway and log any request it would have satisfied (never expected).
REXCVAR_DECLARE(bool, wwe2k14_phys_alloc_fast_fail);
REXCVAR_DECLARE(bool, wwe2k14_phys_alloc_fast_fail_verify);
REXCVAR_DECLARE(bool, wwe2k14_cache_all_files);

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

// S110 CASCRASH review: who asked for the failing request: the guest thread, the lr its import call site set (0x82261704 = the
// pool allocator sub_822616C0), then the guest return addresses above it, innermost first (the pool path: 0x8225F6E4 in
// sub_8225F650, then its requester's chain). The walk is FlightGuestThreads' guarded one (guest_stack_walk.h: every word
// table-checked, bounded by the thread's KPCR stack range); a bad word ends it with a marker. Failure path only.
inline std::string GuestCallerForLog() {
  auto* thread = rex::system::XThread::GetCurrentThread();
  auto* ts = thread ? thread->thread_state() : nullptr;
  const PPCContext* c = ts ? ts->context() : nullptr;
  if (!c) return "caller: no guest thread";
  std::string s = fmt::format("guest_thread=0x{:X} lr=0x{:08X}", thread->thread_id(), uint32_t(c->lr));
  auto* memory = REX_KERNEL_MEMORY();
  auto* pcr = thread->pcr_ptr() ? memory->TranslateVirtual<rex::system::X_KPCR*>(thread->pcr_ptr()) : nullptr;
  if (!pcr || !GuestWordReadable(thread->pcr_ptr() & ~3u, pcr)) return s + " (KPCR unreadable)";
  const uint32_t stack_high = pcr->stack_base_ptr, stack_low = pcr->stack_end_ptr;
  auto read = [&](uint32_t a, uint32_t* v) {
    if ((a & 3) != 0 || a < 0x1000) return false;
    const void* host = memory->TranslateVirtual(a);
    if (!host || !GuestWordReadable(a, host) || !GuestWordCommitted(a)) return false;
    return GuestLoadBe32Guarded(host, v);
  };
  const GuestWalkResult walk = WalkGuestStack(c->r1.u32, stack_low, stack_high, 8, read);
  for (uint32_t ret : walk.callers) s += fmt::format(" <- 0x{:08X}", ret);
  if (*walk.end) s += fmt::format(" <- ({})", walk.end);
  return s;
}

inline uint32_t MmAllocatePhysicalMemoryExOverride(uint32_t flags, uint32_t region_size,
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

// --- File opens (CLAUDE.md harness: structured log of file opens) ---

// The path as the game passed it (relative to root_directory when that's a real directory handle).
inline std::string GuestObjectPath(ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> attrs) {
  if (!attrs) return "<no attributes>";
  const uint32_t name_ptr = attrs->name_ptr;
  if (!name_ptr) return "<no name>";
  auto* name = REX_KERNEL_MEMORY()->TranslateVirtual<rex::system::X_ANSI_STRING*>(name_ptr);
  const uint32_t length = name->length, pointer = name->pointer;
  if (!pointer || !length) return "";
  return std::string(REX_KERNEL_MEMORY()->TranslateVirtual<const char*>(pointer), length);
}

inline void LogFileOpen(const char* call, ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> attrs,
                        uint32_t disposition, uint32_t access, uint32_t result, mapped_u32 handle_out) {
  const std::string path = GuestObjectPath(attrs);
  g_frame_file_opens.fetch_add(1, std::memory_order_relaxed);  // Session 73 (frame_stats.h)
  load_probe::NoteOpen(path.data(), path.size(), result, handle_out ? uint32_t(*handle_out) : 0);  // S105 A6W: PAC opens only, before the log switch below
  if (result == 0) g_input_script.OnFileOpened(path);  // wait_file sync points / recording comments
  if (result == 0) rdr_scene::loadfollow::NoteGameOpen(path);  // S110 ENTRBLACK round 5: pac\bg\bgNN.pac -> our arena load starts with the game's
  if (result == 0) bookmark::NoteFileOpen(g_guest_frame);  // Session 29: no automatic bookmark right after a load
  if (result == 0) g_load_turbo.OnFileOpened(path);    // no-op unless --wwe2k14_load_turbo*
  if (result == 0 && g_readback_file_hook) g_readback_file_hook(path, g_guest_frame.load());  // --wwe2k14_readback_loads
  BootSkipOnFileOpen(g_guest_frame.load());            // --wwe2k14_skip_boot_screens bookkeeping
  if (result == 0) events::OnFileOpened(path, g_guest_frame.load());  // --wwe2k14_events: archive loads
  FileTraceOnOpen(path, result, handle_out ? uint32_t(*handle_out) : 0);  // no-op unless --wwe2k14_file_trace
  // Session 89: watch cache: handles (MATCH HIGHLIGHTS' Spectacular.rps) - their writes / reads / closes are logged
  // ([wwe2k14][cachefile], flight_recorder.h).
  if (result == 0 && handle_out && path.size() >= 6) {
    std::string lower = path.substr(0, 6);
    for (auto& c : lower) c = char(std::tolower(uint8_t(c)));
    if (lower == "cache:") CacheHandleOpened(uint32_t(*handle_out), path);
  }
  FlightOnFileOpen(call[2] == 'O', path, disposition, access, result == 0 && handle_out ? uint32_t(*handle_out) : 0,
                   result);  // no-op unless --wwe2k14_flight_recorder
  if (!REXCVAR_GET(wwe2k14_log_file_opens)) return;
  static constexpr const char* kDispositions[] = {"supersede", "open", "create", "open_if", "overwrite",
                                                  "overwrite_if"};
  const uint32_t root = attrs ? uint32_t(attrs->root_directory) : 0;
  const std::string root_note =
      (root && root != 0xFFFFFFFD) ? fmt::format(" (relative to handle 0x{:X})", root) : "";
  REXLOG_INFO("[wwe2k14][file] {} '{}'{} {} access=0x{:X} -> 0x{:08X}{} frame={}", call, path,
              root_note, disposition < 6 ? kDispositions[disposition] : "?", access, result,
              result == 0 && handle_out ? fmt::format(" handle=0x{:X}", uint32_t(*handle_out)) : "",
              g_guest_frame.load());
}

inline uint32_t NtCreateFileOverride(mapped_u32 handle_out, uint32_t desired_access,
                                     ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attrs,
                                     ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block,
                                     mapped_u64 allocation_size_ptr, uint32_t file_attributes,
                                     uint32_t share_access, uint32_t creation_disposition,
                                     uint32_t create_options) {
  // Session 88 (endless loading screens in v0.2.17: Defeat / Defend the Streak, Create an Entrance, the moveset
  // editor; unconfirmed cause): v0.2.17 mounted cache: (MATCH HIGHLIGHTS), which also switched on the game's two
  // large caches that no earlier build had: CAR.cac (sub_822AE1B0 -> sub_822B41A0, 200 MB) and EditEx.cac
  // (sub_823011C0, 400 MB). Both are refused here exactly as without cache: (v0.2.16 and before: no such file), so
  // only the highlights file (Spectacular.rps) uses the partition. --wwe2k14_cache_all_files lets them through.
  if (!REXCVAR_GET(wwe2k14_cache_all_files)) {
    using rex::X_HANDLE;  // (the status / handle macros below name these unqualified)
    using rex::X_STATUS;
    std::string path = GuestObjectPath(object_attrs);
    for (auto& c : path) c = char(std::tolower(uint8_t(c)));
    if (path.find("cache:") != std::string::npos &&
        (path.ends_with("\\car.cac") || path.ends_with("\\editex.cac"))) {
      if (io_status_block) {
        io_status_block->status = X_STATUS_NO_SUCH_FILE;
        io_status_block->information = uint32_t(rex::filesystem::FileAction::kDoesNotExist);
      }
      *handle_out = X_INVALID_HANDLE_VALUE;
      LogFileOpen("NtCreateFile", object_attrs, creation_disposition, desired_access, X_STATUS_NO_SUCH_FILE,
                  handle_out);
      return X_STATUS_NO_SUCH_FILE;
    }
  }
  mods::OpenRedirect redirect(object_attrs);  // no-op unless --wwe2k14_mods and a replacement exists
  uint32_t result = rex::kernel::xboxkrnl::NtCreateFile_entry(
      handle_out, desired_access, object_attrs, io_status_block, allocation_size_ptr, file_attributes,
      share_access, creation_disposition, create_options);
  LogFileOpen("NtCreateFile", object_attrs, creation_disposition, desired_access, result, handle_out);
  return result;
}

inline uint32_t NtOpenFileOverride(mapped_u32 handle_out, uint32_t desired_access,
                                   ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attributes,
                                   ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block,
                                   uint32_t open_options) {
  mods::OpenRedirect redirect(object_attributes);  // no-op unless --wwe2k14_mods and a replacement exists
  uint32_t result = rex::kernel::xboxkrnl::NtOpenFile_entry(handle_out, desired_access, object_attributes,
                                                            io_status_block, open_options);
  LogFileOpen("NtOpenFile", object_attributes, 1 /* open */, desired_access, result, handle_out);
  return result;
}

// --- Frame timing: VdSwap marks the end of every guest frame (frame_stats.h) ---

// Session 16 (item 6, src/cinecam.h freeze cam): called every VdSwap on the guest thread after the input script
// step (null = nothing; set at install time only when its setting is on).
inline void (*g_vdswap_hook)(uint64_t frame) = nullptr;

inline void VdSwapOverride(mapped_void buffer_ptr, mapped_void fetch_ptr, mapped_void unk2, mapped_void unk3,
                           mapped_void unk4, mapped_u32 frontbuffer_ptr, mapped_u32 texture_format_ptr,
                           mapped_u32 color_space_ptr, mapped_u32 width, mapped_u32 height) {
  const uint64_t hook_t0 = frame_split::NowNs();   // S112 ENDFREEZE: this hook's wall time before OnSwap (the det barrier below; off in a player build)
  // Session 15 (determinism): with det_frames (SDK patch 0010), every frame ends at a barrier: the other guest
  // threads and the command processor settle first, so the frame's state (and the per-frame hashes below) does not
  // depend on host timing.
  if (rex::det::SerialEnabled() && rex::det::SerialIsGuestThread()) {
    // det_serial: at least one vblank per frame (none if one already came since the previous frame).
    static uint64_t last_frame_vblank = 0;
    const uint64_t target = last_frame_vblank + 1;
    if (rex::det::Vblanks() < target) rex::det::SerialBlock(nullptr, target);
    last_frame_vblank = rex::det::Vblanks();
  } else if (rex::det::Enabled()) {
    rex::det::FrameBarrier();
  }
  frame_split::t_waits.hooks += frame_split::NowNs() - hook_t0;
  g_frame_stats.OnSwap();
  frame_split::HookTimer hook_time;   // S112 ENDFREEZE: the rest of this hook (VdSwap_entry included) is the NEXT frame's: OnSwap has just taken this one
  FlightOnSwap(g_guest_frame);  // no-op unless --wwe2k14_flight_recorder (its forced-hang/crash tests run here)
  rex::perf::timeline::Record("vdswap", uint32_t(g_guest_frame.load()));
  g_input_script.OnFrame(g_guest_frame);
  bookmark::OnFrame(g_guest_frame);  // Session 29: frame-time ring for the bookmark key and the live !status fps
  replay::g_replay.OnFrame(g_guest_frame);  // no-op unless --wwe2k14_replay_* (Session 16)
  if (g_vdswap_hook) g_vdswap_hook(g_guest_frame);  // --wwe2k14_cinecam_freeze (Session 16)
  GuestPeekOnFrame(g_guest_frame);  // no-op unless --wwe2k14_peek
  g_load_turbo.OnFrame(g_guest_frame);  // no-op unless --wwe2k14_load_turbo*
  BootSkipOnFrame(g_guest_frame);       // no-op unless --wwe2k14_skip_boot_screens
  FrameHashOnFrame(g_guest_frame);  // no-op unless --wwe2k14_det_hash
  step_rate::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // --wwe2k14_step_hz
  discord::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // no-op unless --wwe2k14_discord
  if (g_photo_frame_hook) g_photo_frame_hook(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // --wwe2k14_photo_mode
  if (g_touch_frame_hook) g_touch_frame_hook(g_guest_frame);  // S114 PADVIS (Android): menus / match / pause for the menu touch
  if (g_wm30_frame_hook) g_wm30_frame_hook(g_guest_frame);  // --wwe2k14_wm30 (Session 34)
  if (g_readback_frame_hook) g_readback_frame_hook(g_guest_frame);  // --wwe2k14_readback_sequences (Session 57)
  if (g_pipeline_wait_frame_hook) g_pipeline_wait_frame_hook(g_guest_frame);  // --wwe2k14_load_pipeline_wait (S57)
  if (g_session_frame_hook) g_session_frame_hook(g_guest_frame);  // --wwe2k14_session_log (Session 58)
  entrance_music::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless a custom theme plays
  user_playlist::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless the user playlist plays
  music_picker::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // lane 291: closes the picker when the game leaves its sequence
  victory_theme::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless a manager theme of ours plays (S112 VICTORYMGR)
  ultrawide::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // no-op at 16:9
  perf_report::OnFrame();  // no-op unless --wwe2k14_perf_report (after step_rate: its scene flags)
  ProfilerOnSwap();
  rex::kernel::xboxkrnl::VdSwap_entry(buffer_ptr, fetch_ptr, unk2, unk3, unk4, frontbuffer_ptr,
                                      texture_format_ptr, color_space_ptr, width, height);
  // Session 87 stage 2 (2b): the swap's words VdSwap_entry just formed, queued for the no-ring consumer (no-op unless attached).
  wwe2k14::d3d_noring::AfterVdSwap(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), buffer_ptr.guest_address());
  replay::g_replay.HoldPoint(g_guest_frame);  // S101 lane31: --wwe2k14_replay_hold, after frame F is hashed and presented
}

}  // namespace wwe2k14

#include "heap_alloc_log.h"  // S110 PAC176CRASH diagnostic: --wwe2k14_heap_alloc_log (DEV ONLY, default off); needs GuestCallerForLog above
#include "heap_free_check.h"  // S113 diagnostic: --wwe2k14_heap_free_check (DEV ONLY, log only, default off): bad CYMem frees
#include "table_act_log.h"   // S110 TABLEACTLOG diagnostic: --wwe2k14_table_act_log (DEV ONLY, default off); needs GuestCallerForLog above
#include "table_break.h"     // S110 TABLEEVENT / TABLELATCH: the bus's `break what=table`, from the hooks of the latch writers sub_825DDEC0 / sub_825DDFA0
#include "move_log_hook.h"   // S110 BUSMOVE: the bus's `move` line, from the hooks of the move log sub_825A14A8 and the offer loop sub_826BB6F0
#include "msgbox_post_hook.h"   // S111 EVENTID: the bus's `msgbox` line names its box: the post routine sub_8291FCA0's event and caller

REX_HOOK(__imp__MmAllocatePhysicalMemoryEx,wwe2k14::MmAllocatePhysicalMemoryExOverride)
REX_HOOK(__imp__NtCreateFile, wwe2k14::NtCreateFileOverride)
REX_HOOK(__imp__NtOpenFile, wwe2k14::NtOpenFileOverride)
REX_HOOK(__imp__VdSwap, wwe2k14::VdSwapOverride)
