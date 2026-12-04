// wwe2k14 - S110 ENTRBODIES (docs\research\s110\ENTRBODIES.md): while the game's scene start is held behind its loading card (src\scene_start_wait_hooks.h), the bodies of the game's characters are
// named the way the record will name them and handed to our loader (src\renderer_scene\start_bodies.h), so the start's first frame finds them resident.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Read only (game thread): the slot table 0x836F38D0 (9 character pointers; sub_8273D0C0 step 1 reads the same table, +C8..+D4), each character's chosen key (slot_key.h SlotKeyOf: the descriptor
// [[0x837635A4] + 8] + 192 x [ch + 3760], +92, while +52 says loaded), the slot's build-step colours (attire_build.h SlotDescForChar, only when the latch has the key) and the slot descriptor
// (slotkey::SlotDescriptor): the inputs wrestler_hook.h OnSkelExit hands SubmitSlotKey, through the record's one naming rule (WrestlerContributor::SlotKeyLink). A key not ready yet (its
// descriptor not loaded) is skipped and read again at the next call.
// S114 RUMBLEHITCH: also called for the seats a character arrived in during a match (src\scene_mid_bodies.h, `seats` = those seats); `named` says which seats it named.
#pragma once
#include <cstdint>
#include <vector>

#include "renderer_scene/start_bodies.h"
#include "scene_live/wrestler_hook.h"   // wrestlers::ReadWordNoNote, slotkey::*, attire_build::*, WrestlerContributor, scene_frame::CurrentMode

namespace wwe2k14::scene_start_bodies {

inline constexpr uint32_t kAllSeats = (1u << rdr_scene::startbodies::kSeats) - 1u;

// Game thread: name the body of every occupied seat in `seats` (bit s = table word s) now and set it on the board. true = a body new to its seat since the last arm (scene_start_wait.h NoteAsked
// re-stamps the decision). `named` (optional) = the bits of the seats named.
inline bool Publish(uint32_t seats = kAllSeats, uint32_t* named = nullptr) {
  if (named) *named = 0;
  if (scene_frame::CurrentMode() == scene_frame::Mode::Off) return false;   // the record names no body then (wrestler_hook.h OnSkelExit: scene switch off = no reads, key cleared)
  const auto rd = [](uint32_t a, uint32_t& v) { return wrestlers::ReadWordNoNote(a, v); };
  bool grew = false;
  for (uint32_t s = 0; s < rdr_scene::startbodies::kSeats; ++s) {
    if (!((seats >> s) & 1u)) continue;
    uint32_t ch = 0;
    if (!rd(slotkey::kSlotTable + 4u * s, ch) || !ch) continue;
    const uint32_t key = slotkey::SlotKeyOf(rd, int(s), ch);
    if (!key) continue;
    uint32_t slot_desc = 0;
    if (attire_build::Latch::Instance().HasChosen(key)) {   // as wrestler_hook.h OnSkelExit (its HasChosen -> SlotDescForChar step)
      attire_build::SlotWhy why = attire_build::SlotWhy::kNoDesc;
      slot_desc = attire_build::SlotDescForChar(rd, ch, key, attire_build::Latch::Instance(), why);
    }
    const rdr_scene::live::WrestlerContributor::Link l = rdr_scene::live::WrestlerContributor::SlotKeyLink(key, slot_desc, slotkey::SlotDescriptor(rd, ch));
    if (!l.known) continue;
    grew = rdr_scene::startbodies::TheBoard().Set(s, ch, rdr_scene::startbodies::Body{l.pac, l.entry, l.variant}) || grew;
    if (named) *named |= 1u << s;
  }
  return grew;
}

}  // namespace wwe2k14::scene_start_bodies
