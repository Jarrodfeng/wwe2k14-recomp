// barrier_probe.hooks.cpp: the strong definitions of barrier_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of barrier_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "barrier_probe.h"
#include "frame_split.h"  // S115 HUBSPLIT: frame_split::BarrierBegin / BarrierEnd (it came through frame_stats.h before)

//@ hook_units: mark replaces=1 wrap=0 lines=56
// sub_82C3BC60 at 0x82C3BC64 (after mflr r12): r12 = the guest return address of this barrier call.
void wwe2k14_barrier_client_enter(PPCRegister& r12) {
  using namespace wwe2k14::barrier;
  if (!On()) return;
  t_lr = r12.u32;
#ifdef _WIN32
  if (!t_named && REXCVAR_GET(wwe2k14_barrier_names)) {
    t_named = true;
    wchar_t name[64];
    swprintf(name, 64, L"bclient_%08X_%u", t_lr, unsigned(GetCurrentThreadId()));
    SetThreadDescription(GetCurrentThread(), name);
    REXLOG_INFO("[wwe2k14][barrier] client thread {} (barrier call returns to 0x{:08X}) named bclient_{:08X}_{}",
                GetCurrentThreadId(), t_lr, t_lr, GetCurrentThreadId());
  }
#endif
}

// sub_82C3BC60 at 0x82C3BCA0 (the arrival-event signal call): r31 = this thread's slot.
void wwe2k14_barrier_client_arrive(PPCRegister& r31) {
  using namespace wwe2k14::barrier;
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  const int64_t now = Qpc();
  const int i = FindOrAddSlot(r31.u32);
  t_slot = i;
  if (i < 0) return;
  g_slots[i].lr.store(t_lr, std::memory_order_relaxed);
  g_slots[i].tid.store(GetCurrentThreadId(), std::memory_order_relaxed);
  g_slots[i].arrive.store(now, std::memory_order_release);
}

// sub_82C3BC60 at 0x82C3BCB0 (first instruction after the release wait returned): r31 = the slot.
void wwe2k14_barrier_client_released(PPCRegister& r31) {
  using namespace wwe2k14::barrier;
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  const int64_t now = Qpc();
  int i = t_slot;
  if (i < 0 || g_slots[i].addr.load(std::memory_order_relaxed) != r31.u32) i = FindOrAddSlot(r31.u32);
  if (i < 0) return;
  g_slots[i].wake.store(now, std::memory_order_release);
}

// sub_82BB5CC0 at 0x82BB5DE4: the render thread is about to release the clients (sub_82C3BB38).
void wwe2k14_barrier_render_release() {
  using namespace wwe2k14::barrier;
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  g_release.store(Qpc(), std::memory_order_release);
}

// sub_82BB5CC0 at 0x82BB5F5C: the render thread is about to wait for the clients (sub_82C3BAE0).
void wwe2k14_barrier_render_wait_begin() {
  using namespace wwe2k14::barrier;
  wwe2k14::frame_split::BarrierBegin();  // S102 H3: the wait for the update thread's frame barrier, wall time (--wwe2k14_frame_split; independent of the probe)
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  g_wait_begin.store(Qpc(), std::memory_order_release);
}


//@ hook_units: after=da39a3ee5e6b#20 replaces=0 wrap=0 lines=64
// sub_82BB5CC0 at 0x82BB5F64 (bl sub_82BA78F8) and 0x82BB5F68 (after it).
void wwe2k14_barrier_post_call_begin() {
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  wwe2k14::barrier::PostBegin(0x82BA78F8);
}
void wwe2k14_barrier_post_call_end() {
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  wwe2k14::barrier::PostEnd(0);
}
// sub_82C3BA08 at 0x82C3BA38 (bctrl): r11 = callback, r3 = context.
void wwe2k14_barrier_cb_begin(PPCRegister& r11, PPCRegister& r3) {
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  wwe2k14::barrier::t_cb_ctx = r3.u32;
  wwe2k14::barrier::PostBegin(r11.u32);
}
// sub_82C3BA08 at 0x82C3BA3C (after a callback, or a null slot skipped: then nothing was started).
void wwe2k14_barrier_cb_end() {
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  wwe2k14::barrier::PostEnd(wwe2k14::barrier::t_cb_ctx);
}

// sub_82BB5CC0 at 0x82BB5F60: the wait returned; every active client has arrived for this iteration.
void wwe2k14_barrier_render_wait_end() {
  using namespace wwe2k14::barrier;
  rdr_adapter::tail::The().OnArrive();  // S102 U1: every client has arrived and is parked until the release (tail_release.h)
  wwe2k14::frame_split::BarrierEnd();  // S102 H3
  if (!REXCVAR_GET(wwe2k14_barrier_probe)) return;
  const int64_t now = Qpc();
  const int64_t rel = g_release.load(std::memory_order_acquire);
  if (rel == 0) return;  // the pre-loop wait at 0x82BB5D90 is not hooked; first loop iteration not released yet
  Writer& w = g_writer;
  if (w.failed) return;
  if (!w.f) {
    const int run = wwe2k14::CurrentLogNumber();
    char name[64];
    std::snprintf(name, sizeof(name), "barrier_%03d.csv", run < 0 ? 0 : run);
    const std::filesystem::path p = std::filesystem::current_path() / "logs" / name;
    w.f = _wfopen(p.wstring().c_str(), L"w");
    if (!w.f) {
      w.failed = true;
      REXLOG_WARN("[wwe2k14][barrier] cannot write {}", p.string());
      return;
    }
    std::setvbuf(w.f, nullptr, _IOFBF, 1 << 20);
    std::fputs("frame,t_s,wait_begin,wait_end,n,slots(lr;tid;wake;arrive)...\n", w.f);
    w.t0 = rel;
    REXLOG_INFO("[wwe2k14][barrier] probe on: writing {}", p.string());
  }
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const int n = g_nslots.load(std::memory_order_acquire);
  const double base = QpcMs(rel);
  std::fprintf(w.f, "%llu,%.4f,%.3f,%.3f,%d", static_cast<unsigned long long>(frame), (QpcMs(rel - w.t0)) / 1000.0,
               QpcMs(g_wait_begin.load(std::memory_order_acquire)) - base, QpcMs(now) - base, n);
  for (int i = 0; i < n; ++i) {
    const int64_t wk = g_slots[i].wake.load(std::memory_order_acquire);
    const int64_t ar = g_slots[i].arrive.load(std::memory_order_acquire);
    const bool ran = wk >= rel;
    std::fprintf(w.f, ",%08X;%u;%.3f;%.3f", g_slots[i].lr.load(std::memory_order_relaxed),
                 g_slots[i].tid.load(std::memory_order_relaxed), ran ? QpcMs(wk) - base : -1.0,
                 (ran && ar >= wk) ? QpcMs(ar) - base : -1.0);
  }
  std::fputc('\n', w.f);
  if (++w.rows % 120 == 0) std::fflush(w.f);
}
