// wwe2k14 - S112 LETTERTAP (docs\research\s112\LETTERTAP.md; Jarrod 2026-12-04: "the LT and RT of our alphabetical sorting box isn't effected by
// clicks or touch inputs, we should allow that"): a click / tap on the SELECT SUPERSTAR letter strip (src\letter_ui.h) turns the letter as the
// trigger does.
//   - Where: the strips the draw published in the last two guest frames (src\letter_ui.h StripsForMouse, through g_strip_source): each one's area
//     and tokens come from the SAME placement the strip is drawn with (letter_ui_core.h TokensFor / AreaFor), with the place of the group its copies
//     are drawn in. No strip drawn = nothing taken.
//   - What: the token under the point (letter_ui_core.h StripTokenAt): LT / RT (the glyphs, or the pills) = the previous / next letter, exactly the
//     trigger's own letter_jump::OnTrigger; a letter shown in the strip = the first row of that letter (letter_jump::OnLetter). Only the strip of a
//     panel the mouse's pad drives (the grid's rule, mouse_grid_core PadDrives), and only while that panel has the input (letter_ui_core
//     MixinHasInput: the mixin tick's own gates, the reach of the trigger it stands for).
//   - How: the click arms the panel's own input mixin (src\mouse_press.h); at its next fill for the mouse's pad (game thread, past the tick's gates,
//     before its dispatch) Step calls the jump (g_jump = letter_jump::JumpForMouse) and presses nothing. One click is one jump (letter_ui_core
//     ActAfterClick / ActAfterJump: a second click on LT / RT before the fill is one more jump, at the next fill). One tap is one jump: a button, nothing to
//     select first (no accept, so the touch tap policy of src\touch_tap.h has nothing to drop); a finger's drag that starts on the strip is not a press.
// The game side is reached through the two pointers the app's install sets (src\wwe2k14_app.h), as JUKEMOUSE reaches JUKEHEAD's arrows.
// Pure parts and their unit: src\letter_ui_core.h, tools\letter_ui\letter_ui_unit.cpp (letter_ui_selftest.py, planted twins).
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <atomic>
#include <cstdint>
#include <string>

#include "input_script.h"     // g_mouse_user
#include "letter_ui_core.h"   // StripSet, StripToken, StripTokenAt (pure)
#include "mouse_grid_core.h"  // PadDrives, kMixinPadMask
#include "mouse_hit.h"        // Word (the page-checked guest read)
#include "mouse_layout.h"     // kLayoutToScreen (the 1280 x 720 screen is twice the layout's 640 x 360)
#include "mouse_press.h"      // Arm (a CtxStep at the mixin's own fill)
#include "touch_tap.h"        // State / kDrag

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_letter_strip {

// The strips on screen (src\letter_ui.h StripsForMouse), set by the app's install. Null = no strip lane: nothing taken.
inline std::atomic<letter_ui::StripSet (*)()> g_strip_source{nullptr};
// Game thread: one token's jump on the panel whose input mixin is `mixin` (dir -1 / +1, or a letter with dir 0); true = the cursor moved.
// Set by the app's install to letter_jump::JumpForMouse.
using Jump = bool (*)(PPCContext& ctx, uint8_t* base, uint32_t mixin, int dir, char letter);
inline std::atomic<Jump> g_jump{nullptr};

// UI -> game: the token to jump by and the jumps still owed, one word (letter_ui_core PackAct); 0 = none.
inline std::atomic<uint32_t> g_act{0};

struct Hit {
  uint32_t mixin = 0;
  letter_ui::StripToken tok;
  bool ok = false;
};

// UI thread: the strip token under the 1280 x 720 point, on a strip whose panel the mouse's pad drives and which has the input now; not ok = none.
inline Hit At(float ux, float uy) {
  Hit h;
  const auto src = g_strip_source.load();
  if (!src) return h;
  const letter_ui::StripSet set = src();
  const int pad = g_mouse_user.load(std::memory_order_relaxed);
  const float lx = ux / mouse_layout::kLayoutToScreen, ly = uy / mouse_layout::kLayoutToScreen;
  for (int i = 0; i < set.n; ++i) {
    const letter_ui::PlacedStrip& s = set.s[i];
    const uint32_t m = s.mixin;
    if (!mouse_grid_core::PadDrives(mouse_hit::Word(m + mouse_grid_core::kMixinPadMask), pad)) continue;
    if (!letter_ui::MixinHasInput(mouse_hit::Word(m + letter_ui::kMixinInput), mouse_hit::Word(m + letter_ui::kMixinFocus),
                                  mouse_hit::Word(letter_ui::kFocusLevelGlobal)))
      continue;  // drawn, but a page or pop-up above holds the input: not the strip's click
    if (const letter_ui::StripToken* t = letter_ui::StripTokenAt(s, lx, ly)) {
      h.mixin = s.mixin, h.tok = *t, h.ok = true;
      return h;
    }
  }
  return h;
}

inline std::string TokenName(const letter_ui::StripToken& t) {
  return t.dir < 0 ? std::string("LT") : t.dir > 0 ? std::string("RT") : std::string(1, t.letter);
}

// Game thread, at the armed panel mixin's fill for the mouse's pad (mouse_press::OnFill): one owed jump per fill (done when none is left). No press
// bits: the jump is the letter jump's own call.
inline uint32_t Step(PPCContext& ctx, uint8_t* base, uint32_t m, bool& done) {
  done = true;
  const Jump jump = g_jump.load();
  if (!jump) {
    g_act = 0;
    return 0;
  }
  // one jump off the word as it is now (a click landing meanwhile adds to it or replaces it: the exchange retries on that word)
  uint32_t w = g_act.load();
  while ((w & letter_ui::kActLive) && !g_act.compare_exchange_weak(w, letter_ui::ActAfterJump(w))) {
  }
  if (!(w & letter_ui::kActLive)) return 0;
  done = letter_ui::ActAfterJump(w) == 0;
  letter_ui::StripToken t;
  t.dir = letter_ui::ActDir(w);
  t.letter = letter_ui::ActLetter(w);
  const bool moved = jump(ctx, base, m, t.dir, t.letter);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] letter strip: mixin {:08X} {} -> {}", m, TokenName(t), moved ? "moved" : "no move");
  return 0;
}

// UI thread (src\mouse_menu.h OnMouseDown, before every family: only a point on a strip drawn now, of the panel the mouse drives, while that panel has
// the input): true = the click was the strip's.
inline bool OnClick(float ux, float uy) {
  if (touch_tap::State() == touch_tap::kDrag) return false;  // a finger's drag (a swipe) that starts on the strip presses nothing here
  const Hit h = At(ux, uy);
  if (!h.ok) return false;
  // one jump per click: the same LT / RT still owed on this panel (its arm ours and live) gets one more, any other click replaces the word
  const bool live = mouse_press::Live(h.mixin) && mouse_press::P().ctx_step.load() == &Step;
  uint32_t w = g_act.load();
  while (!g_act.compare_exchange_weak(w, letter_ui::ActAfterClick(w, live, h.tok.dir, h.tok.letter))) {
  }
  mouse_press::Arm(h.mixin, &Step);
  if (REXCVAR_GET(wwe2k14_mouse_menus_log))
    REXLOG_INFO("[wwe2k14][mouse] letter strip click ({:.0f}, {:.0f}): {} on mixin {:08X}", ux, uy, TokenName(h.tok), h.mixin);
  return true;
}

}  // namespace wwe2k14::mouse_letter_strip
