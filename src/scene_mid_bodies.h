// wwe2k14 - RUMBLEHITCH (S114, docs\research\s114\RUMBLEHITCH.md): a character the game makes DURING a match (a Royal Rumble entrant, a run-in) has his body asked from our scene loader the
// moment the game registers him in his seat, not when our record first names him; a character who leaves his seat gives his body up (start_bodies.h Board::Leave -> the host retires it).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//   Why: the record names a body only once the game poses it (src\renderer_scene\start_bodies.h header), and the stream-free host asked the bodies early only while a match start is held behind
//   its loading card (scene_start_wait.h AskBodiesNow), so a Rumble entrant's body was first asked at his walk-in and the picture stood still while our loader built it.
//   Hook point: sub_8251E928, the game's slot register (db character_slot_table_register; called every period by sub_82512B80). For each seat record whose load is done (record +16 == 3)
//   it stores the character into the character table 0x836F38D0 + 4 x seat (+0x1A0) and marks the record registered (+16 = 4, +0x124). Every request path ends there: the match load
//   (sub_827E54D0, seats 0..8), a Rumble entrant (entrant flow state 2 sub_826D3568 +0x90 -> sub_82512940 -> sub_827E4448 -> sub_825217C0, the character built by sub_82521668), a run-in
//   (sub_8259BBB0 +0xA0 -> sub_826D3350 -> sub_82512940). The release (sub_8251ECA0 / sub_8251F150, char_release.h) clears a table word in another task; the next register call sees it gone.
//   After the original returns, the table is compared with the one the previous call left (SeatWatch): a seat that holds a new character is named (scene_start_bodies::Publish of that seat,
//   repeated each period only while its descriptor is not loaded yet: SlotKeyOf answers 0 until desc+52 is set); a seat whose character left gives his body up. Only in the in-game sequence,
//   and never while a held start asks every seat itself (that path re-stamps the start's decision).
// Read only: the guest is not touched; the original runs first, unchanged. Stream-free build only (only its host reads the board): the stream build keeps the game's function as it is.
#pragma once
#include <atomic>
#include <cstdint>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "keep_stream.h"                   // WWE2K14_STREAM()
#include "load_probe.h"                    // load_probe::CurrentSequence
#include "renderer_scene/start_bodies.h"   // startbodies::SeatWatch, MidAskSeats, TheBoard
#include "scene_start_wait_hooks.h"        // scene_start_wait::CardUpNow, scene_start_bodies::Publish, startwait::AskBodiesNow / g_armed, g_guest_frame

namespace wwe2k14::scene_mid_bodies {

constexpr uint32_t kInGameSequence = 9;   // the in-game sequence (a match, Create-a-Story's scene editor): load_probe.h CurrentSequence
inline rdr_scene::startbodies::SeatWatch g_watch;   // the register's thread only
inline uint32_t g_pending = 0;                      // the register's thread only: seats a character arrived in whose body is not named yet

// After the game's slot register (its thread).
inline void AfterRegister() {
  namespace sb = rdr_scene::startbodies;
  namespace sw = rdr_scene::startwait;
  uint32_t now[sb::kSeats] = {};
  for (uint32_t s = 0; s < sb::kSeats; ++s)
    if (!wrestlers::ReadWordNoNote(slotkey::kSlotTable + 4u * s, now[s])) now[s] = 0;
  const sb::SeatChange c = g_watch.Step(now);
  for (uint32_t s = 0; s < sb::kSeats; ++s) {
    if (c.left[s]) sb::TheBoard().Leave(s, c.left[s]);
    if (!now[s]) g_pending &= ~(1u << s);
  }
  g_pending |= c.arrived;
  if (!g_pending) return;
  const bool in_game = load_probe::CurrentSequence() == kInGameSequence;
  if (!in_game) { g_pending = 0; return; }   // outside a match nothing is asked here
  const bool start_asks = sw::AskBodiesNow(sw::g_armed.load(std::memory_order_acquire), scene_start_wait::CardUpNow());
  const uint32_t seats = sb::MidAskSeats(g_pending, start_asks, in_game);
  if (!seats) return;   // a held start asks every seat itself; the seats stay pending for after it
  uint32_t named = 0;
  scene_start_bodies::Publish(seats, &named);
  g_pending &= ~named;
  if (named) REXLOG_INFO("[scene][midbodies] guest frame {}: seat mask 0x{:03X} named after the game registered its character (asked before the record names it)", g_guest_frame.load(std::memory_order_relaxed), named);
}

}  // namespace wwe2k14::scene_mid_bodies

#if !WWE2K14_STREAM()
REX_EXTERN(__imp__sub_8251E928);
// The game's slot register (see the header): the original first, unchanged; then our read of the table it left.
REX_HOOK_RAW(sub_8251E928) {
  __imp__sub_8251E928(ctx, base);
  wwe2k14::scene_mid_bodies::AfterRegister();
}
#endif
