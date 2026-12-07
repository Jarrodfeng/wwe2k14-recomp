// flow_probe.hooks.cpp: the strong definitions of flow_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of flow_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "flow_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=47
REX_HOOK_RAW(sub_827A9AE0) {
  if (REXCVAR_GET(wwe2k14_flow_probe)) {
    using namespace wwe2k14::flow_probe;
    const uint32_t flow = ctx.r3.u32, id = ctx.r4.u32, old = W(base, flow + 4);
    REXLOG_INFO("[wwe2k14][flow] set flow={:08X} vt={:08X} old={:08X} (id {}) -> id {} lr={:08X} frame={}", flow,
                W(base, flow), old, old ? int32_t(W(base, old + 4)) : -1, int32_t(id), uint32_t(ctx.lr), Frame());
  }
  if (wwe2k14::wm30_fire::g_watch.load(std::memory_order_relaxed)) {  // S101 lane 108: log only
    using namespace wwe2k14::flow_probe;
    const uint32_t old = W(base, ctx.r3.u32 + 4);
    wwe2k14::wm30_fire::LogFlowSet(old ? int32_t(W(base, old + 4)) : -1, int32_t(ctx.r4.u32), Frame());
  }
  {  // S111 WM30LOAD: leaving the 30 Years season card's state (id 30) re-opens the load turbo's in-game window (load_turbo.h).
     // Reads only (the old state at flow+4, its id at +4); no guest memory or register is changed.
    using namespace wwe2k14::flow_probe;
    const uint32_t old = W(base, ctx.r3.u32 + 4);
    if (old) wwe2k14::g_load_turbo.OnFlowStateLeft(int32_t(W(base, old + 4)), Frame());
  }
  __imp__sub_827A9AE0(ctx, base);
}

REX_HOOK_RAW(sub_827BDA68) {
  const bool fire_watch = wwe2k14::wm30_fire::g_watch.load(std::memory_order_relaxed);  // S101 lane 108: log only
  if (!REXCVAR_GET(wwe2k14_flow_probe) && !fire_watch) {
    __imp__sub_827BDA68(ctx, base);
    return;
  }
  using namespace wwe2k14::flow_probe;
  const uint32_t self = ctx.r3.u32;
  const uint32_t id = W(base, self + 4);
  const uint32_t ent = W(base, 0x836F2E58);
  const uint32_t c0 = W(base, 0x839295F0);
  const uint32_t c1 = c0 ? W(base, c0 + 8) : 0;
  const uint32_t c2 = c1 ? W(base, c1 + 176) : 0xFFFFFFFFu;
  const uint32_t g468 = W(base, kG + 468) >> 24;
  const uint32_t g18576 = W(base, kG + 18576);
  const uint32_t e9644 = ent ? W(base, ent + 9644) : 0xFFFFFFFFu;
  __imp__sub_827BDA68(ctx, base);
  if (REXCVAR_GET(wwe2k14_flow_probe)) {
    REXLOG_INFO("[wwe2k14][flow] entrance_next id={} -> {} G+18576={} G+468={} ent={:08X} ent+9644={} "
                "[0x839295F0]={:08X} >+8={:08X} >+176={} frame={}",
                int32_t(id), int32_t(ctx.r3.u32), int32_t(g18576), g468, ent, int32_t(e9644), c0, c1, int32_t(c2),
                Frame());
  }
  if (fire_watch) wwe2k14::wm30_fire::LogFlowNext(int32_t(id), int32_t(ctx.r3.u32), int32_t(e9644), g468, g18576, Frame());
}


//@ hook_units: after=8011c1415a6f#1 replaces=0 wrap=0 lines=10
REX_EXTERN(__imp__sub_82506A50);
REX_HOOK_RAW(sub_82506A50) {
#ifdef _WIN32
  if (REXCVAR_GET(wwe2k14_name_havok_back)) {
    SetThreadDescription(GetCurrentThread(), L"HavokBackThread");
    REXLOG_INFO("[wwe2k14][flow] HavokBackThread = host thread {}", GetCurrentThreadId());
  }
#endif
  __imp__sub_82506A50(ctx, base);
}

//@ hook_units: after=801aa7d65f40#2 replaces=0 wrap=0 lines=20
REX_EXTERN(__imp__sub_82647C00);
REX_HOOK_RAW(sub_82647C00) {
  if (!REXCVAR_GET(wwe2k14_havok_probe)) return __imp__sub_82647C00(ctx, base);
  const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32, lr = uint32_t(ctx.lr);
  const auto t0 = std::chrono::steady_clock::now();
  __imp__sub_82647C00(ctx, base);
  const int64_t us =
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
  wwe2k14::flow_probe::HavokProbe("sub_82647C00", wwe2k14::flow_probe::g_havok_c00, r3, r4, lr, base, us);
}
REX_EXTERN(__imp__sub_826455D0);
REX_HOOK_RAW(sub_826455D0) {
  if (!REXCVAR_GET(wwe2k14_havok_probe)) return __imp__sub_826455D0(ctx, base);
  const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32, lr = uint32_t(ctx.lr);
  const auto t0 = std::chrono::steady_clock::now();
  __imp__sub_826455D0(ctx, base);
  const int64_t us =
      std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
  wwe2k14::flow_probe::HavokProbe("sub_826455D0", wwe2k14::flow_probe::g_havok_5d0, r3, r4, lr, base, us);
}
