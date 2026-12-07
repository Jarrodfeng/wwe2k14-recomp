// S115 TECAM2 (docs\research\s115\TECAM.md, Review findings 2 and 4): the TRON EDITOR's camera is the ARENA's, the same in every look.
// The look's own load keeps only that look's screen keys (stage_media.h StageKeys: the match look 801 / 800 / 805 / 806 / 808 has no 804 /
// 803; bg28 / 29 / 34 / 36..42 have no screen at all there), so a camera measured from it jumped when the player switched look. Here the
// arena is loaded a second time as its files hold it, whatever look is shown: every screen key 800..814 asked through StageKeys' A/B
// override Settings::keys (the loader keeps the ones the arena's pac holds; that override reads 800..809 only, so a created arena's 811..814
// walls stay out, in every look alike: widening it is stage_media.h's change), both looks' `e` / `g` slots (load_detail::KeepLookSlots, as the live
// load), the ring (no DropRing: Measure reads the ring's reach off it). tron_editor::Measure reads the titantron, the Parts and the ring's
// reach off that model and the UV sheets off the shown one. (The floor stays TECAM's, the load offset's y: Jarrod's "the titantron bottom is
// the floor" is the ARENA floor; the ground under the titantron moved 13 arenas' eyes onto rigs over the ring, main session S115 TECAM2.)
#pragma once
#include <string>

#include "../load_plants.h"
#include "../stage_media.h"
#include "loader_seam.h"
#include "tron_editor.h"

namespace view {
namespace tron_editor {

// Every screen key SetupTitan walks (kScreenKeyLo..kScreenKeyHi), as StageKeys' override text.
inline std::string FullKeyList() {
  std::string s;
  for (int k = kScreenKeyLo; k <= kScreenKeyHi; ++k) s += (s.empty() ? "" : ",") + std::to_string(k);
  return s;
}

// Loads arena `id` into `out` for the camera. `full` = the full key set and both looks' slots (the camera's model); false = the shown look's
// own key set and slots, with the ring (the planted twin of the test hook: {"cmd":"tron_editor","full_keys":false}). The loader's global
// settings are restored after.
inline bool LoadFullStage(int id, bool full, assets::Model& out, std::string& err) {
  namespace sm = assets::stage_media;
  const std::string keys0 = sm::Cfg().keys;
  const bool keep0 = assets::load_detail::KeepLookSlots();
  if (full) sm::Cfg().keys = FullKeyList(), assets::load_detail::KeepLookSlots() = true;
  const bool ok = ViewerLoad("arena", id, 0, out, err);
  sm::Cfg().keys = keys0, assets::load_detail::KeepLookSlots() = keep0;
  return ok;
}

// The stage of the arena whose camera model is `cam_model` (LoadFullStage; null = it could not load: the shown model, without the ring, is
// measured instead) and whose shown look loaded `shown`, at the load offset `at`.
inline Stage MeasureStage(const assets::Model* cam_model, const assets::Model& shown, const float at[3]) {
  return Measure(cam_model ? *cam_model : shown, at, &shown);
}

}  // namespace tron_editor
}  // namespace view
