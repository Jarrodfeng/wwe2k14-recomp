// frontend_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once
// S114 FRONTMISC (docs\research\s114\FRONTMISC.md): the highlight-reel pages that draw no cell under the pointer. Each is a page on the
// replay base (ctor sub_82298FB0) with its mixin at +28 and no row of options; a click is the pad's A once. Four of them (mixins
// 0x820054C0, 0x82005670, 0x820049D8, 0x82006088) take the base's shared A (sub_82298158), which ends the page (page slot 36 answers 0,
// so it calls page slot 6, sub_82282680). The camera sub-page 0x82005AA0 is the screenshot capture confirm (its prompt is text id
// 50401): its own A (mixin 0x820059C8 slot 22, sub_8229BF60) is the YES, building the capture page
// (sub_8229A0D0, page 0x820053E8, which saves through sub_8290C4E0); B is the NO.
#include <cstdint>

#include "../touch_tap.h"  // S114 PRESSSTART: kDrag (a touch swipe's button-down is no tap)

namespace wwe2k14::mouse_frontend_b {
namespace mr = ::wwe2k14::mouse_mixin_page_rules;

inline constexpr uint32_t kMixinOff = 28;
// The full-screen picture viewer (built by the slot list's slot 14, sub_8229B8E0 -> sub_8229A428): its draw sub_8229C418 is D3D only.
inline constexpr uint32_t kPictureViewerVt = 0x82005598;
// The picture page (built by the slot list's slot 33, sub_8229CEA0 -> sub_8229C1F0): its fill sub_8229AE68 sets the row to the
// picture [+456] of [+452]; one picture is drawn at a time, UP / DOWN change it (post-move sub_8229AC40).
inline constexpr uint32_t kPicturePageVt = 0x82005748;
// The replay save page (ctor sub_82292220, from the REPLAY main page's A sub_822926B8) and the camera sub-pages (0x82005AA0, the
// screenshot confirm, from widget 300's A sub_8229E330 -> sub_8229BDA0; 0x82006160 from 0x82005AA0's slot 39 sub_82299FC8): no row
// axis (their slot 2 is the empty stub, so the base mixin ctor sub_823BE530's count 0 stays).
inline constexpr uint32_t kSavePageVt = 0x82004AB0, kCameraSubVt = 0x82005AA0, kCameraLeafVt = 0x82006160;

// One picture is on screen: Shown 1 lets the wheel step the picture (one UP / DOWN per notch) when there is more than one.
inline int OnePictureShown(mr::Reader, const mr::Rule&, uint32_t, bool) { return 1; }
inline constexpr mr::Adapter kPictureAdapter{.shown = &OnePictureShown};

// S114 PRESSSTART (docs\research\s114\PRESSSTART.md; Jarrod, 2026-12-03: "a tap anywhere when it says 'Press start'"). The title
// step (startup state 5, class 0x820344B0, ctor sub_828002F0) takes its input through its own shared input mixin at title + 200
// (sub_823BE530(title + 200, 2, -1): pad mask -1, every pad fills it). Its update (slot 16, sub_82802660) runs the PRESS START phase
// sub_82800C10 while the phase word +2576 is 2; that phase starts the next one (phase 3: the press-start fade, then the save
// machine) on bit 0x4000 (START) of the mixin's press word (title + 256 = mixin + 56), only while +440 is 1 (sub_82802660 sets it
// after each phase-2 update once its delay +444 has run out), and makes the pressing pad (+340 = mixin + 84 + 4 x 14) the active
// pad. A click or a tap anywhere presses that START once into the mixin's own press word at its fill (mouse_press), so the game's
// own phase runs; the intro (phases 0 / 1), the fade (3 / 4) and the save machine (5: the storage notice) are never pressed: the
// host row `title_press_start` holds in phase 2 only, and the step re-reads the phase at the fill (frontend_b_sdk.h).
inline constexpr const char* kTitleRowName = "title_press_start";
inline constexpr uint32_t kTitleVt = 0x820344B0, kTitleMixinOff = 200, kTitlePhase = 2576, kTitleReady = 440;
inline constexpr uint32_t kPhasePressStart = 2;
inline constexpr uint64_t kPressStartStates = 1ull << kPhasePressStart;
inline constexpr uint32_t kStartBit = 0x4000;
enum class StartPress : uint8_t { kDrop, kWait, kPress };
// S114 STARTP1: the title makes the pressing pad the profile (sub_82800C10 hands +340 to sub_82665E70), and only guest user 0 is
// signed in (src\keyboard_player.h header: a START from the keyboard as P2 gave "You are not currently signed in with a profile"). The
// mouse presses as the keyboard's player (input_script.h g_mouse_user): with KEYBOARD CONTROLS and a controller that is P2. So the
// click is the keyboard's START under keyboard_player's title rule (TitleStart, frontend_b_sdk.h TitleClick): it puts the keyboard
// first, the next input read makes the keyboard (and its mouse) P1, and START lands as P1.
// The fill's answer for the title mixin m, `mouse_user` = g_mouse_user, `keyboard_first` = keyboard_player g_keyboard_first: press
// START now (phase 2, +440 = 1, the mouse is P1); wait (phase 2 and +440 not yet 1: a press read with +440 = 0 is lost, the wait ends
// with the title's own delay +444 since each step refreshes the arm's expiry; or the keyboard went first and the next input read has
// not yet made the mouse P1); or drop (not the title, the title left phase 2, or the mouse is not P1 with the keyboard not first:
// the controllers took P1 back, or the rule did not apply).
template <class Read>
inline StartPress StartAt(Read rd, uint32_t m, int mouse_user, bool keyboard_first) {
  if (m < kTitleMixinOff) return StartPress::kDrop;
  const uint32_t page = m - kTitleMixinOff;
  if (rd(page) != kTitleVt || rd(page + kTitlePhase) != kPhasePressStart) return StartPress::kDrop;
  if (mouse_user != 0) return keyboard_first ? StartPress::kWait : StartPress::kDrop;
  return rd(page + kTitleReady) == 1 ? StartPress::kPress : StartPress::kWait;
}
// A click arms START unless it is a touch drag's button-down (src\touch_menu.h Deliver kDown: a swipe is never a tap). START is
// neither a direction nor the accept bit, so touch_tap::Filter passes it: one tap acts (nothing to select first).
inline bool ClickStarts(bool touch_delivering, uint8_t tap_state) {
  return !(touch_delivering && tap_state == ::wwe2k14::touch_tap::kDrag);
}

}  // namespace wwe2k14::mouse_frontend_b
