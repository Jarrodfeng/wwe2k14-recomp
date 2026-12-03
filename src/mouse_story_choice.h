// wwe2k14 - S114 SMALLS: Create-a-Story's cutscene CHOICE overlay takes the mouse / touch while it waits for a pick, although it runs in
// story playback, which src\mouse_story_gate.h otherwise holds as a match (the main session's decision, docs\DECISIONS.md 2026-12-02
// 23:19: a menu shown over a scene, like the pause menu; gameplay itself still never takes the mouse). docs\research\s114\SMALLS.md.
//
// Where the overlay lives (each link a store read in the game's code):
//   - the story event manager E = [0x836F2E68] (its ctor sub_8233EB00 stores it, sub_8233DAE0 clears it);
//   - E + 108 holds the overlay's holder W (sub_8233EB00 builds W with sub_82A3A9F0; the script's accessor sub_833AFA80 reads it);
//   - W + 52 holds the overlay O (vtable 0x82058410, built by sub_82A3A9F0 with the ctor sub_82A3A7B8).
// The choice is up while O is in the choice mode O+224 == 1 with options (the row count O+24 > 0) and no answer yet (O+228 == 0):
// sub_82A39698 sets the mode, the count and the input together, sub_82A39620 clears them all, the accept sub_82A3A6C0 sets +228.
// The row the mouse walks is src\mouse_rules\story_a.inc `story_choice_overlay`.
// The pure part (core::) is unit-tested in tools\input_scripts\mouse_story_choice_unit.cpp; WWE_MOUSE_STORY_GATE_CORE_ONLY (the
// gate's own switch) leaves out the game part.
#pragma once

#include <cstdint>

#include "mouse_rules/story_a.h"  // the overlay's class and words (pure)

namespace wwe2k14::mouse_story_choice {

namespace core {

constexpr uint32_t kEventManagerPtr = 0x836F2E68;  // E (sub_8233EB00 +26C)
constexpr uint32_t kHolderOffset = 108;            // W = [E + 108] (sub_8233EB00 +13C; sub_833AFA80)
constexpr uint32_t kOverlayOffset = 52;            // O = [W + 52] (sub_82A3A9F0 +E4)

// What the read sees of the overlay (0 where it is absent).
struct Overlay {
  uint32_t vt = 0;        // [O]
  uint32_t mode = 0;      // O+224: 1 = a choice is shown, 2 = the caption mode (input off), 0 = reset
  uint32_t rows = 0;      // O+24: the options
  uint32_t answered = 0;  // O+228: the accept was pressed
};

// A choice waits for the player's pick.
inline bool ChoiceUp(const Overlay& o) {
  return o.vt == mouse_story_a::kChoiceVtable && o.mode == mouse_story_a::kChoiceModeShown && o.rows > 0 && o.answered == 0;
}

}  // namespace core

}  // namespace wwe2k14::mouse_story_choice

#ifndef WWE_MOUSE_STORY_GATE_CORE_ONLY

#include "mouse_hit.h"  // Word (the page-checked guest read)

namespace wwe2k14::mouse_story_choice {

// Any thread: the overlay's words (page-checked reads; no manager, holder or overlay reads as absent).
inline core::Overlay ReadOverlay() {
  core::Overlay o;
  const uint32_t E = mouse_hit::Word(core::kEventManagerPtr), W = E ? mouse_hit::Word(E + core::kHolderOffset) : 0,
                 O = W ? mouse_hit::Word(W + core::kOverlayOffset) : 0;
  if (!O) return o;
  o.vt = mouse_hit::Word(O);
  o.mode = mouse_hit::Word(O + mouse_story_a::kChoiceMode);
  o.rows = mouse_hit::Word(O + mouse_story_a::kChoiceRows);
  o.answered = mouse_hit::Word(O + mouse_story_a::kChoiceAnswered);
  return o;
}

// Any thread: the cutscene choice waits for a pick.
inline bool ChoiceUp() { return core::ChoiceUp(ReadOverlay()); }

}  // namespace wwe2k14::mouse_story_choice

#endif  // WWE_MOUSE_STORY_GATE_CORE_ONLY
