// wwe2k14 - S113 GPUGROW (docs\research\s113\GPUGROW.md): the hook of src\gpu_window_overflow_core.h (the why and the addresses are
// there). sub_8225F650 (r3 size, r4 attrs) -> r3 the block or 0; its one caller, sub_8225FB30 (two sites), returns the result as it
// is. With --wwe2k14_mem_unbound on, a 0 from the original (the window is full) is asked once more over the whole GPU pool, with the
// original's own size, alignment, protect word, address check and zeroing; the block is the game's like any other (freed, sized and
// re-cut by address). Off: the original only, the game's behaviour exactly.
#pragma once

#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "gpu_window_overflow_core.h"
#include "native_mem_probe.h"  // Ld32; REX_EXTERN sub_822616C0 (ranged physical alloc) and sub_82261738 (physical free)

REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);

REX_EXTERN(__imp__sub_8225F650);
REX_EXTERN(sub_82261730);  // MmQueryAllocationSize (r3 address) -> r3 bytes
REX_EXTERN(sub_822619D8);  // the vector memset (r3 dest, r4 value, r5 bytes)
REX_EXTERN(sub_82C79530);  // memset (r3 dest, r4 value, r5 bytes)
REX_EXTERN(sub_82C2D8C0);  // the current thread's id word

namespace wwe2k14::gpu_window_overflow {

// True on the thread while the original runs under the switch: a failure then is the window's, asked again over the pool here, so
// kernel_overrides.h (MmAllocatePhysicalMemoryExOverride) does not log it as a REAL failure; the pool's own failure is logged there.
// The original makes one allocation call (sub_822616C0) and no other allocator call.
inline thread_local bool t_window_try = false;

inline std::atomic<uint32_t> g_overflows{0};        // window allocations served from the pool
inline std::atomic<uint64_t> g_overflow_bytes{0};   // the sizes they asked
inline std::atomic<uint32_t> g_overflow_failed{0};  // the pool could not hold them either: the game's 0
inline Seen g_seen;

}  // namespace wwe2k14::gpu_window_overflow

// hooks: gpu_window_overflow.hooks.cpp
