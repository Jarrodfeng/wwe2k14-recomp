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

#include "guest_frame.h"  // S115 GUESTFRAME review: g_guest_frame, g_frame_file_opens / g_frame_mem_probes (the file and alloc bodies); FrameStats is kernel_vdswap.cpp's
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (were frame_stats.h)
#include "frame_split.h"  // S115 HUBSPLIT: frame_split::t_waits / NowNs / HookTimer in VdSwapOverride (it came through frame_stats.h before)
#include "guest_caller_log.h"  // S115 SPLIT-3: GuestCallerForLog (table_act_log.h logs it and compiles on its own)
// S115 LONGPOLE: the feature headers the override bodies call are included by the unit of each body (src/kernel_alloc.cpp,
// src/kernel_file_open.cpp, src/kernel_vdswap.cpp). The hook headers below stay here, as they were (their hooks are compiled by their
// own *.hooks.cpp parts; several tests pin these lines).
#include "native_mem_probe.h"  // Session 100 strip-360 D2: the game's free-memory probes by binary search (--wwe2k14_native_mem_probe)
#include "mem_plan.h"  // S110 REPLAN: one boot plan for the game's per-slot memory budgets (--wwe2k14_mem_plan)
#include "cpu_heap_overflow.h"  // S113 CPUGROW: a full CYMem CPU heap is served from overflow heaps in guest virtual memory (--wwe2k14_mem_unbound)
#include "cpu_heap_topedge.h"  // S113 TOPEDGE: the game's top-down CYMem search skips a heap's empty top cell (--wwe2k14_mem_unbound)
#include "gpu_window_overflow.h"  // S113 GPUGROW: a full GPU window is served from the whole GPU pool (--wwe2k14_mem_unbound)
#include "entrance_preread.h"  // S113 ENTPRE: an entrance model row of any size is pre-read, its buffer sized by the row (--wwe2k14_mem_unbound)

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

// S115 LONGPOLE: the four overrides are defined in their own units, each including only the features it calls (this header used to hold
// every body and reached ~330 of our headers; kernel_overrides.hooks.cpp, the REX_HOOK lines, needs only these declarations):
//   the physical allocations      src/kernel_alloc.cpp      (MmAllocatePhysicalMemoryEx: the fast fail, the failure lines, the range census)
//   the file opens                src/kernel_file_open.cpp  (NtCreateFile / NtOpenFile and the per-open log and notes, LogFileOpen)
//   the end of every guest frame  src/kernel_vdswap.cpp     (VdSwap: the det barrier, FrameStats::OnSwap, the per-frame steps)
uint32_t MmAllocatePhysicalMemoryExOverride(uint32_t flags, uint32_t region_size, uint32_t protect_bits, uint32_t min_addr,
                                            uint32_t max_addr, uint32_t alignment);
uint32_t NtCreateFileOverride(mapped_u32 handle_out, uint32_t desired_access, ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attrs,
                              ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block, mapped_u64 allocation_size_ptr,
                              uint32_t file_attributes, uint32_t share_access, uint32_t creation_disposition, uint32_t create_options);
uint32_t NtOpenFileOverride(mapped_u32 handle_out, uint32_t desired_access, ppc_ptr_t<rex::system::X_OBJECT_ATTRIBUTES> object_attributes,
                            ppc_ptr_t<rex::system::X_IO_STATUS_BLOCK> io_status_block, uint32_t open_options);
void VdSwapOverride(mapped_void buffer_ptr, mapped_void fetch_ptr, mapped_void unk2, mapped_void unk3, mapped_void unk4,
                    mapped_u32 frontbuffer_ptr, mapped_u32 texture_format_ptr, mapped_u32 color_space_ptr, mapped_u32 width,
                    mapped_u32 height);

}  // namespace wwe2k14

#include "heap_alloc_log.h"  // S110 PAC176CRASH diagnostic: --wwe2k14_heap_alloc_log (DEV ONLY, default off); needs GuestCallerForLog above
#include "heap_free_check.h"  // S113 diagnostic: --wwe2k14_heap_free_check (DEV ONLY, log only, default off): bad CYMem frees
#include "table_act_log.h"   // S110 TABLEACTLOG diagnostic: --wwe2k14_table_act_log (DEV ONLY, default off); needs GuestCallerForLog above
#include "table_break.h"     // S110 TABLEEVENT / TABLELATCH: the bus's `break what=table`, from the hooks of the latch writers sub_825DDEC0 / sub_825DDFA0
#include "move_log_hook.h"   // S110 BUSMOVE: the bus's `move` line, from the hooks of the move log sub_825A14A8 and the offer loop sub_826BB6F0
#include "msgbox_post_hook.h"   // S111 EVENTID: the bus's `msgbox` line names its box: the post routine sub_8291FCA0's event and caller

// hooks: kernel_overrides.hooks.cpp
