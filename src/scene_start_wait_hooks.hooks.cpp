// scene_start_wait_hooks.hooks.cpp: the strong definitions of scene_start_wait_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_start_wait_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_start_wait_hooks.h"
#include "entrance_sync.h"  // S115 ENTR30 review: a part's start begins the entrance rule's count (entrance_sync::PartStarted)

//@ hook_units: mark replaces=1 wrap=0 lines=60
REX_EXTERN(__imp__sub_8232E1E8);
// SKIP-ORIGINAL: while our scene is not ready the entrance part stays unstarted (r3 = 0, the object manager calls it again next frame); otherwise the original runs
REX_HOOK_RAW(sub_8232E1E8) {
  namespace sw = rdr_scene::startwait;
  using wwe2k14::load_probe::SafeRead32;
  const uint32_t self = ctx.r3.u32;
  uint32_t vt = 0, started = 1;
  if (sw::g_armed.load(std::memory_order_acquire) && SafeRead32(self + sw::kPartStartedOff, &started) && SafeRead32(self, &vt) && sw::PartStartPoint(vt, started) &&
      wwe2k14::scene_start_wait::WaitOnNow() && wwe2k14::scene_start_wait::HoldNow("entrance")) {
    ctx.r3.u64 = 0;   // the part stays unstarted ([+124] == 0): the object manager calls this update again next frame; no controller, no fade yet
    return;
  }
  // S115 ENTR30 review: the call that starts the part (slot 4: the controller, the fade from black, [+124] 0 -> 1) starts the entrance's own clock;
  // the entrance rate rule counts from here, not from the halve call, which comes before the loading card this hook holds up.
  uint32_t before = 1, after = 0;
  const bool unstarted = SafeRead32(self + sw::kPartStartedOff, &before) && before == 0;
  __imp__sub_8232E1E8(ctx, base);
  if (unstarted && SafeRead32(self + sw::kPartStartedOff, &after) && after != 0) wwe2k14::entrance_sync::PartStarted();
}

REX_EXTERN(__imp__sub_82331BC0);
// SKIP-ORIGINAL: while our scene is not ready the loading card stays up (the game's own wait answer 1, the item runs this stage again next frame); otherwise the original runs
REX_HOOK_RAW(sub_82331BC0) {
  if (rdr_scene::startwait::g_armed.load(std::memory_order_acquire) && wwe2k14::scene_start_wait::WaitOnNow() && wwe2k14::scene_start_wait::HoldNow("card")) {
    ctx.r3.u64 = 1;   // the game's own wait answer (sub_827E63D8's 1): +24 stays sub_82331BC0, the card stays up, the item runs this stage again next frame
    return;
  }
  __imp__sub_82331BC0(ctx, base);
}

REX_EXTERN(__imp__sub_82331DD8);
REX_HOOK_RAW(sub_82331DD8) {
  rdr_scene::startwait::Arm();   // a card item: sub_8231CAF0 builds it only while the loading card is up; the start behind it waits for our scene
  rdr_scene::startbodies::TheBoard().Reset();   // S110 ENTRBODIES: this start's own body set (its polls ask them again; a resident body is no new job)
  __imp__sub_82331DD8(ctx, base);
}

REX_EXTERN(__imp__sub_8273D0C0);
// SKIP-ORIGINAL: while our scene is not ready the match start answers "not yet" (r3 = 0, the loading card stays; sub_825C0718 polls again next frame); otherwise the original runs
REX_HOOK_RAW(sub_8273D0C0) {
  namespace sw = rdr_scene::startwait;
  using wwe2k14::load_probe::SafeRead32;
  const uint32_t self = ctx.r3.u32;
  uint32_t delay = 1, step = 0, word = 0;
  if (SafeRead32(self + sw::kLoadDelayOff, &delay) && delay == 0 && SafeRead32(self + sw::kLoadStepOff, &step)) {
    if (sw::LoadFirstStep(delay, step)) {
      sw::Arm();   // a new match load (a rematch in the same arena too): its first start waits for our scene
      rdr_scene::startbodies::TheBoard().Reset();   // S110 ENTRBODIES: this start asks its own bodies (a body an arena change retired is asked again)
    } else {
      if (step >= sw::kLoadStepBodies && sw::g_armed.load(std::memory_order_acquire) && wwe2k14::scene_start_wait::WaitOnNow())   // S110 ENTRBODIES: step 1 handed every slot's character on; ask their bodies now
        wwe2k14::scene_start_wait::AskBodies(wwe2k14::g_guest_frame.load(std::memory_order_relaxed), wwe2k14::scene_start_wait::CardUpNow());
      if (step == sw::kLoadStepStart && SafeRead32(sw::kSceneWord, &word) && sw::MatchStartPoint(delay, step, word) && wwe2k14::scene_start_wait::WaitOnNow() &&
          wwe2k14::scene_start_wait::HoldNow("match")) {
        ctx.r3.u64 = 0;   // the game's own "not yet": sub_825C0718 polls step 3 again next frame, its loading card stays
        return;
      }
    }
  }
  __imp__sub_8273D0C0(ctx, base);
}
