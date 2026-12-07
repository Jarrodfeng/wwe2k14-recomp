// scenario.hooks.cpp: the strong definitions of scenario.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scenario.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scenario.h"

//@ hook_units: mark replaces=1 wrap=0 lines=153
// sub_82B6D900 entry: r3 = object, r4 = value stored at object+4.
void wwe2k14_scn_mode(PPCRegister& r3, PPCRegister& r4) {
  using namespace wwe2k14::scenario;
  if (!On() && !Capturing()) return;
  if (r3.u32 != CurrentM()) {
    ++g_mode_other;
    return;
  }
  if (Capturing()) Record("mode_set", {int32_t(r4.u32)});
  if (!On() || !Admit(g_n_mode, "mode setter")) return;
  REXLOG_INFO("[wwe2k14][scenario] call mode_set(M={:08X}, mode={}) from {:08X} frame={} (other objects so far: {})",
              r3.u32, int32_t(r4.u32), CallerLr(), Frame(), g_mode_other.load());
}

// sub_822CA9C0 entry: r3 = M, r4 = match type id, r5 = option.
void wwe2k14_scn_type(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5) {
  using namespace wwe2k14::scenario;
  if (!On() && !Capturing()) return;
  if (Capturing() && r3.u32 == CurrentM()) Record("type_set", {int32_t(r4.u32), int32_t(r5.u32)});
  if (!On() || !Admit(g_n_type, "type setter")) return;
  REXLOG_INFO("[wwe2k14][scenario] call type_set(M={:08X}{}, type={}, opt={}) from {:08X} frame={}", r3.u32,
              r3.u32 == CurrentM() ? "" : " NOT current M", int32_t(r4.u32), int32_t(r5.u32), CallerLr(), Frame());
}

// sub_822C9748 entry: r3 = M, r4 = arena id (300 = the type's default), r5 = flag (M+537).
void wwe2k14_scn_arena(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5) {
  using namespace wwe2k14::scenario;
  if (!On() && !Capturing()) return;
  if (Capturing() && r3.u32 == CurrentM()) Record("arena_set", {int32_t(r4.u32), int32_t(r5.u32)});
  if (!On() || !Admit(g_n_arena, "arena setter")) return;
  REXLOG_INFO("[wwe2k14][scenario] call arena_set(M={:08X}{}, arena={}, flag={}) from {:08X} frame={}", r3.u32,
              r3.u32 == CurrentM() ? "" : " NOT current M", int32_t(r4.u32), int32_t(r5.u32), CallerLr(), Frame());
}

// sub_822C89F8 entry: r3 = M, r4 = index, r5 = wrestler id (500 = clear), r6 = team, r7..r10 = a5..a8.
void wwe2k14_scn_part(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6, PPCRegister& r7,
                      PPCRegister& r8, PPCRegister& r9, PPCRegister& r10) {
  using namespace wwe2k14::scenario;
  if (!On() && !Capturing()) return;
  if (Capturing() && r3.u32 == CurrentM()) {
    Record("participant_set", {int32_t(r4.u32), int32_t(r5.u32), int32_t(r6.u32), int32_t(r7.u32), int32_t(r8.u32),
                               int32_t(r9.u32), int32_t(r10.u32)});
  }
  if (!On() || !Admit(g_n_part, "participant setter")) return;
  REXLOG_INFO("[wwe2k14][scenario] call participant_set(M={:08X}{}, i={}, id={}, team={}, a5={}, a6={}, a7={}, "
              "a8={}) from {:08X} frame={}",
              r3.u32, r3.u32 == CurrentM() ? "" : " NOT current M", int32_t(r4.u32), int32_t(r5.u32),
              int32_t(r6.u32), int32_t(r7.u32), int32_t(r8.u32), int32_t(r9.u32), int32_t(r10.u32), CallerLr(),
              Frame());
}

// sub_829263B0 entry (exhibition finalize; argument meanings unknown, logged raw).
void wwe2k14_scn_finalize(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6) {
  using namespace wwe2k14::scenario;
  if (Capturing()) {
    std::lock_guard<std::mutex> lock(g_cap_mutex);
    g_calls.clear();
    g_finalize_lr = CallerLr();
  }
  if (!On() || !Admit(g_n_fin, "finalize")) return;
  REXLOG_INFO("[wwe2k14][scenario] call finalize(r3={:08X}, r4={:08X}, r5={:08X}, r6={:08X}) from {:08X} frame={}",
              r3.u32, r4.u32, r5.u32, r6.u32, CallerLr(), Frame());
  LogMatchDesc("finalize entry", CurrentM());
  SnapAll("finalize_entry", true, false, false);
  // r3 = the menu state object finalize reads the choices from (index at +11000, 1,100-byte records, fields read up
  // to +12520 in the listing): snapshot 12,800 bytes of it (layout G = flat offsets in diff_bin.py).
  REXLOG_INFO("[wwe2k14][scenario] snapshot finalize_entry_S: {} (S+11000={})",
              Snapshot("finalize_entry_S", r3.u32, kMenuStateSize), int32_t(U32(r3.u32 + 11000)));
}

// sub_822CA740 entry: r3 = M.
void wwe2k14_scn_apply(PPCRegister& r3) {
  using namespace wwe2k14::scenario;
  if (g_build_applying.load() && r3.u32 == CurrentM()) g_build_m = CopyGuest(r3.u32, kMatchDescSize);  // Session 91
  if (Capturing() && !g_launcher_applying.load() && !g_build_applying.load()) {  // a built match is never a capture
    std::lock_guard<std::mutex> lock(g_cap_mutex);
    if (r3.u32 && r3.u32 == CurrentM()) {
      g_pending_m = CopyGuest(r3.u32, kMatchDescSize);
      g_pending_x = CopyExtras();
      g_pending = true;
      g_pending_lr = CallerLr();
      g_pending_frame = Frame();
    } else {
      REXLOG_INFO("[wwe2k14][scenario] capture: apply on {:08X}, not the current M {:08X}: not captured frame={}",
                  r3.u32, CurrentM(), Frame());
    }
  }
  if (!On() || !Admit(g_n_apply, "apply")) return;
  REXLOG_INFO("[wwe2k14][scenario] call apply(M={:08X}{}) from {:08X} frame={}", r3.u32,
              r3.u32 == CurrentM() ? "" : " NOT current M", CallerLr(), Frame());
  LogMatchDesc("apply entry", r3.u32);
  SnapAll("apply_entry", true, true, true);
}

// sub_822CA740 at 0x822CA77C (`addi r1,r1,96`, after its last call): G and A as apply left them.
void wwe2k14_scn_apply_exit() {
  using namespace wwe2k14::scenario;
  if (g_build_applying.load()) BuildCompare();  // Session 91: the match builder's byte check
  if (Capturing()) {
    std::lock_guard<std::mutex> lock(g_cap_mutex);
    if (g_pending) {
      WriteScenarioLocked(g_pending_m, g_pending_x);
      g_pending = false;
      g_pending_m.clear();
      g_pending_x.clear();
      g_calls.clear();
      g_finalize_lr = 0;
    }
  }
  if (!On() || !Admit(g_n_apply_exit, "apply exit")) return;
  REXLOG_INFO("[wwe2k14][scenario] apply done frame={}", Frame());
  LogSettings("apply exit");
  SnapAll("apply_exit", false, true, true);
}

// sub_827DD0B0 entry (launch match, no arguments).
void wwe2k14_scn_launch() {
  using namespace wwe2k14::scenario;
  if (!On() || !Admit(g_n_launch, "launch")) return;
  REXLOG_INFO("[wwe2k14][scenario] call launch() from {:08X} frame={}", CallerLr(), Frame());
  LogSettings("launch entry");
  LogMatchDesc("launch entry", CurrentM());
  SnapAll("launch_entry", true, true, true);
  // Step 3 diagnosis (entrances skipped after a launcher launch although M, G and A match): the image's whole
  // static data range after the code (q info: code ends 0x835C34F4, image ends 0x83A60000) and the first 128 KB of
  // the game data object P, so menu-driven and launcher runs can be compared word by word.
  REXLOG_INFO("[wwe2k14][scenario] snapshot launch_entry_D: {} (0x{:08X}..0x{:08X})",
              Snapshot("launch_entry_D", kImageDataStart, kImageDataEnd - kImageDataStart), kImageDataStart,
              kImageDataEnd);
  REXLOG_INFO("[wwe2k14][scenario] snapshot launch_entry_P: {} (P={:08X})",
              Snapshot("launch_entry_P", U32(kGameDataPtr), kGameDataSnapSize), U32(kGameDataPtr));
}

// sub_82833440 entry (main-menu dispatcher): the selection word it switches on. First calls, then changes only.
void wwe2k14_scn_dispatch() {
  using namespace wwe2k14::scenario;
  if (!On()) return;
  const uint32_t sel = U32(kMenuSelection);
  const uint32_t last = g_last_menu_sel.exchange(sel);
  const uint32_t n = ++g_n_disp;
  if (n > 8 && sel == last) return;
  REXLOG_INFO("[wwe2k14][scenario] call menu_dispatch #{} selection={} (was {}) from {:08X} frame={}", n,
              int32_t(sel), int32_t(last), CallerLr(), Frame());
}

// sub_8225E790 entry: r3 = object, r4 = sequence kind, r5 = factory function.
void wwe2k14_scn_switch(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5) {
  using namespace wwe2k14::scenario;
  if (!On() || !Admit(g_n_switch, "sequence switch")) return;
  REXLOG_INFO("[wwe2k14][scenario] call switch_sequence(obj={:08X}, kind={}, factory={:08X}) from {:08X} frame={}",
              r3.u32, int32_t(r4.u32), r5.u32, CallerLr(), Frame());
}


//@ hook_units: after=da39a3ee5e6b#67 replaces=0 wrap=0 lines=33
// S109 ENT: the team-table build (sub_822CBD28, no arguments; its r3 is unused at every call site read: finalize 0x82927158, FireLaunch). HARNESS
// ONLY: g_build_no_entrances is true only inside FireBuild's own finalize call for a spec with entrances=0 (thread_local, set on the owner update's
// thread around that one call), so every other call - a player's menus -> finalize, the launcher's own call, the game's other callers - takes the
// one branch and runs the original with the same registers. Skipped, the table stays as apply left it (empty: sub_822CA740 -> sub_827F60D0) and the
// in-game sequence plays no entrances, the same state --wwe2k14_launch_skip_entrances leaves (docs\research\s109\ENT_plan.md sections 1-3).
// SKIP-ORIGINAL: harness only: the team-table build is skipped for a spec with entrances=0 (the comment above); every other call runs the original
REX_HOOK_RAW(sub_822CBD28) {
  if (wwe2k14::scenario::g_build_no_entrances) {
    REXLOG_INFO("[wwe2k14][build] team table not built (entrances=0): no entrances frame={}", wwe2k14::scenario::Frame());
    return;
  }
  __imp__sub_822CBD28(ctx, base);
}

// Override of the per-frame owner update (weak alias of __imp__sub_82C302A0): the snapshot trigger and the
// launcher's tick, then the original body with its entry registers. With both settings empty this is two string
// reads (the trigger one every 30 frames) and a call.
REX_HOOK_RAW(sub_82C302A0) {
  wwe2k14::crowd::Tick();  // --wwe2k14_crowd_hype (Session 14, default off: one setting read)
  wwe2k14::scenario::SnapshotTick();
  wwe2k14::scenario::LaunchTick(ctx, base);
  wwe2k14::scenario::BuildTick(ctx, base);  // Session 91: the match builder (--wwe2k14_match / _go)
  if (wwe2k14::scenario::g_director_tick) wwe2k14::scenario::g_director_tick(ctx, base);  // S101 lane 32: the scene director (!scene)
  if (wwe2k14::scenario::g_page_tick) wwe2k14::scenario::g_page_tick(ctx, base);  // S110 GOTO: !page (a flow record opened through the game's own mailbox)
  if (wwe2k14::scenario::g_seat_tick) wwe2k14::scenario::g_seat_tick(ctx, base);  // S110 SEAT3: the seat bind (src/seat_bind.h)
  if (wwe2k14::scenario::g_cas_tick) wwe2k14::scenario::g_cas_tick(ctx, base);  // S110 CASENTRY: --wwe2k14_launch=@cas, the editor's flow dump (src/cas_launch.h)
  wwe2k14::events::Tick(wwe2k14::scenario::Frame());  // Session 91 step 7: the event bus (--wwe2k14_events)
  wwe2k14::freeze::RunnerEnter(ctx, base);  // Session 36: the true freeze (step fields, single tasks)
  __imp__sub_82C302A0(ctx, base);
  wwe2k14::freeze::RunnerLeave(base);
  // S103 lane WMB: --wwe2k14_wm30_direct (the menu-free 30 Years start). AFTER the original update: a press handled this frame is already in 0x83929434 when the idle tests run.
  if (wwe2k14::scenario::g_wm30_boot_tick) wwe2k14::scenario::g_wm30_boot_tick(ctx, base);
}
