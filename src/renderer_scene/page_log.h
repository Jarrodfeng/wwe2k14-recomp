// S112 FRONTROW (docs\research\s112\FRONTROW.md): where the arena's [L2] dev lines go (rf_arena_live.cpp UpdatePages, behind WWE_RDR_L2_LOG).
// live::SetLog (live_scene.cpp) stores the run log's sink here too, so in the game (both builds) the lines reach the run log; the offline rigs that link the
// applier without the scene writer leave it null and the lines go to stderr as before. Header only (an inline function's one static), no game or SDK includes.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
#pragma once
#include <atomic>

namespace rdr_scene {

using PageLogFn = void (*)(const char* line);
inline std::atomic<PageLogFn>& PageLogRef() {
  static std::atomic<PageLogFn> fn{nullptr};
  return fn;
}

}  // namespace rdr_scene
