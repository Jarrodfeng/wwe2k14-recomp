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

REX_HOOK_RAW(sub_8225F650) {
  namespace gwo = wwe2k14::gpu_window_overflow;
  namespace mp = wwe2k14::native_mem_probe;
  if (!REXCVAR_GET(wwe2k14_mem_unbound)) {
    __imp__sub_8225F650(ctx, base);
    return;
  }
  const uint32_t size = ctx.r3.u32, attrs = ctx.r4.u32;
  gwo::t_window_try = true;
  __imp__sub_8225F650(ctx, base);
  gwo::t_window_try = false;
  if (ctx.r3.u32) return;  // the window held it
  const gwo::Range pool = gwo::PoolRange(mp::Ld32(base, gwo::kPoolStartWord), mp::Ld32(base, gwo::kPoolSizeWord));
  if (!pool.ok) return;
  // The original's request (+68..+90) with the pool for the window's range.
  ctx.r3.u64 = size;
  ctx.r4.u64 = pool.lo;
  ctx.r5.u64 = pool.hi;
  ctx.r6.u64 = gwo::AlignOf(attrs);
  ctx.r7.u64 = mp::Ld32(base, gwo::ProtectWordOf(attrs));
  ctx.lr = 0x8225F6E4;
  sub_822616C0(ctx, base);
  uint32_t block = ctx.r3.u32;
  if (block && !gwo::Accept(block, pool.lo)) {  // the original's address check (+AC..+B0)
    ctx.r3.u64 = block;
    ctx.lr = 0x8225F704;
    sub_82261738(ctx, base);
    block = 0;
  }
  if (!block) {
    gwo::g_overflow_failed.fetch_add(1, std::memory_order_relaxed);
    ctx.r3.u64 = 0;
    return;
  }
  // The original's zeroing (+E4..+124).
  const gwo::Zero zero = gwo::ZeroOf(attrs);
  if (zero != gwo::Zero::kNone) {
    ctx.r3.u64 = block;
    ctx.lr = 0x8225F738;
    sub_82261730(ctx, base);
    const uint32_t bytes = ctx.r3.u32;
    ctx.r3.u64 = block;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = bytes;
    if (zero == gwo::Zero::kVector) {
      ctx.lr = 0x8225F75C;
      sub_822619D8(ctx, base);
    } else {
      ctx.lr = 0x8225F76C;
      sub_82C79530(ctx, base);
    }
  }
  const uint32_t n = gwo::g_overflows.fetch_add(1, std::memory_order_relaxed) + 1;
  const uint64_t total = gwo::g_overflow_bytes.fetch_add(size, std::memory_order_relaxed) + size;
  const uint32_t id = gwo::IdOf(attrs);
  uint32_t window = mp::Ld32(base, gwo::kIdWindowWords + gwo::kIdWindowStride * id);
  if (window == 0xFFFFFFFFu) {  // the original's window choice (+24..+44): the thread's current id
    ctx.lr = 0x8225F698;
    sub_82C2D8C0(ctx, base);
    window = ctx.r3.u32;
  }
  if (gwo::g_seen.Mark(window)) {
    REXLOG_INFO("[wwe2k14][memunbound] GPU window {} (request id {}) full: 0x{:X} bytes served from the GPU pool {:08X}-{:08X} at "
                "0x{:08X} (this window's first overflow; {} overflows, {} KB so far)",
                window, id, size, pool.lo, pool.hi, block, n, total >> 10);
  }
  ctx.r3.u64 = block;
}
