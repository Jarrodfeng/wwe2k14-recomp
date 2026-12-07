// gpu_window_overflow.hooks.cpp: the strong definitions of gpu_window_overflow.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of gpu_window_overflow.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "gpu_window_overflow.h"

//@ hook_units: mark replaces=1 wrap=0 lines=68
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
