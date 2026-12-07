// pacing_hooks.hooks.cpp: the strong definitions of pacing_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of pacing_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "pacing_hooks.h"
#include "entrance_sync.h"  // S115 ENTRSYNC: the scene start / every presented frame / the scene end of the entrance clock rule

//@ hook_units: mark replaces=1 wrap=0 lines=26
// sub_82BA84E8 at 0x82BA85E8, once per presented frame: r9 = the copy of the word from the last change
// (engine +472), r10 = the frame-rate word.
void wwe2k14_pacing_fps_word(PPCRegister& r9, PPCRegister& r10) {
  using namespace wwe2k14::pacing;
  wwe2k14::entrance_sync::OnPresent(r10);  // S115 ENTRSYNC: may write the halve's words and r10 = 30 (a scene at 60 that fell behind its music)
  const uint32_t copy = r9.u32;
  const uint32_t word = r10.u32;
  const uint32_t last = g_last_word.load(std::memory_order_relaxed);
  if (word == last && copy == word) return;  // the per-frame path
  g_last_word.store(word, std::memory_order_relaxed);
  const uint32_t frame = GuestFrame();
  rex::perf::timeline::Record("fps_word", word, copy, frame);
  if (!REXCVAR_GET(wwe2k14_pacing_log)) return;
  if (copy != word) {
    // The game now calls sub_82CAA828 at 0x82BA8638 with 2 for 30/25, else 1 (static reading of 0x82BA85F8-0x82BA8630).
    REXLOG_INFO("[wwe2k14][pacing] frame {}: frame-rate word {} -> {} seen at end of frame; present interval "
                "becomes {} from the next present",
                frame, copy, word, (word == 30 || word == 25) ? 2 : 1);
  } else {
    // First presented frame, or (not expected: only 0x82BA85F0 and the display constructor write the copy) the word
    // changed and the copy already matched it.
    REXLOG_INFO("[wwe2k14][pacing] frame {}: frame-rate word {}{}", frame, word,
                last == kNone ? " (first presented frame)" : " (copy already matched; unexpected)");
  }
}


//@ hook_units: after=da39a3ee5e6b#19 replaces=0 wrap=0 lines=25
// sub_82CAA838 at its first instruction: r3 = D3D device, r4 = new late-frame threshold (percent, low 7 bits).
void wwe2k14_pacing_threshold(PPCRegister& r3, PPCRegister& r4) {
  using namespace wwe2k14::pacing;
  if (const int32_t forced = REXCVAR_GET(wwe2k14_late_frame_threshold); forced >= 0 && !rex::det::Enabled()) {
    r4.u32 = (r4.u32 & ~0x7Fu) | (uint32_t(std::min(forced, 127)) & 0x7Fu);
  }
  const uint32_t value = r4.u32;
  const uint32_t n = g_threshold_calls.fetch_add(1, std::memory_order_relaxed) + 1;
  const uint32_t previous = g_last_threshold.exchange(value, std::memory_order_relaxed);
  if (previous == value) return;
  const uint32_t device = r3.u32;
  const uint32_t frame = GuestFrame();
  rex::perf::timeline::Record("fps_thresh", value, device, frame);
  if (!REXCVAR_GET(wwe2k14_pacing_log)) return;
  // The bits the setter is about to overwrite: bits 23-29 of device+12284 (the getter sub_82CAA848 reads the same).
  const uint32_t current = device ? (ReadGuestU32(device + 12284) >> 23) & 0x7F : 0;
  REXLOG_INFO("[wwe2k14][pacing] frame {}: late-frame threshold set to {} (passed 0x{:X}; was {}) on device "
              "0x{:08X}, call #{}",
              frame, value & 0x7F, value, current, device, n);
}

// Calls to sub_82BB6D50 (halve), one hook per call instruction; the template argument is the call site.
void wwe2k14_pacing_halve_8339E7D0() { wwe2k14::pacing::Halve<0x8339E7D0>(0x8339E720); }
void wwe2k14_pacing_halve_8235BA64() { wwe2k14::pacing::Halve<0x8235BA64>(0x8235B948); }
void wwe2k14_pacing_halve_825BF048() { wwe2k14::pacing::Halve<0x825BF048>(0x825BEE80); }

//@ hook_units: after=b7f25be37d09#1 replaces=0 wrap=0 lines=31
bool wwe2k14_pacing_halve_82331778() {
  wwe2k14::pacing::Halve<0x82331778>(0x82331628);
  if (!wwe2k14::entrance_sync::SceneStart(REXCVAR_GET(wwe2k14_entrance_60fps))) return false;  // S115 ENTRSYNC: the lever, unless this run fell behind at 60
  REXLOG_INFO("[wwe2k14][pacing] entrance 60 fps experiment: skipping the halve call at 0x82331778 (frame {})",
              wwe2k14::g_guest_frame.load());
  wwe2k14::g_lever_scene.store(true);   // S110 FLASHHOLD: the game would be at 30 here; the crowd flash rows hold 2 guest frames per step (FLASH60)
  wwe2k14::g_lever_began.store(true);   // S115 ENTRSYNC review: kept when the rate rule moves this scene to the game's 30 (lever_scene.h)
  return true;
}
void wwe2k14_pacing_halve_82330BC0() { wwe2k14::pacing::Halve<0x82330BC0>(0x82330B50); }
void wwe2k14_pacing_halve_833B5A1C() { wwe2k14::pacing::Halve<0x833B5A1C>(0x833B59E0); }
void wwe2k14_pacing_halve_825C0FA8() { wwe2k14::pacing::Halve<0x825C0FA8>(0x825C0EC8); }
void wwe2k14_pacing_halve_82A4BD1C() { wwe2k14::pacing::Halve<0x82A4BD1C>(0x82A4BCE0); }
void wwe2k14_pacing_halve_82704D24() { wwe2k14::pacing::Halve<0x82704D24>(0x82704CF8); }

// Calls to sub_82BB6DF0 (restore).
void wwe2k14_pacing_restore_8339E83C() { wwe2k14::pacing::Restore<0x8339E83C>(0x8339E720); }
void wwe2k14_pacing_restore_825BBE24() { wwe2k14::pacing::Restore<0x825BBE24>(0x825BBC00); }
void wwe2k14_pacing_restore_825BF818() { wwe2k14::pacing::Restore<0x825BF818>(0x825BEE80); }
void wwe2k14_pacing_restore_825BF89C() { wwe2k14::pacing::Restore<0x825BF89C>(0x825BEE80); }
void wwe2k14_pacing_restore_8233178C() { wwe2k14::pacing::Restore<0x8233178C>(0x82331628); }
void wwe2k14_pacing_restore_82330BC8() { wwe2k14::entrance_sync::SceneEnd(0x82330BC8); wwe2k14::pacing::Restore<0x82330BC8>(0x82330B50); }  // S115 ENTRSYNC: the end line (the sequence exit)
void wwe2k14_pacing_restore_83392A28() { wwe2k14::pacing::Restore<0x83392A28>(0x833929E8); }
void wwe2k14_pacing_restore_82A44A4C() { wwe2k14::pacing::Restore<0x82A44A4C>(0x82A44A38); }
void wwe2k14_pacing_restore_833B51F8() { wwe2k14::pacing::Restore<0x833B51F8>(0x833B5198); }
void wwe2k14_pacing_restore_82705CA0() { wwe2k14::pacing::Restore<0x82705CA0>(0x82705C80); }
void wwe2k14_pacing_restore_82A49C58() { wwe2k14::pacing::Restore<0x82A49C58>(0x82A49C48); }
void wwe2k14_pacing_restore_82A4C100() { wwe2k14::pacing::Restore<0x82A4C100>(0x82A4C0F0); }
void wwe2k14_pacing_restore_8232F80C() { wwe2k14::entrance_sync::SceneEnd(0x8232F80C); wwe2k14::pacing::Restore<0x8232F80C>(0x8232F7D8); }  // S115 ENTRSYNC: the end line (the entrance's end)
void wwe2k14_pacing_restore_827ABECC() { wwe2k14::pacing::Restore<0x827ABECC>(0x827ABDD8); }
void wwe2k14_pacing_restore_8235B92C() { wwe2k14::pacing::Restore<0x8235B92C>(0x8235B688); }
