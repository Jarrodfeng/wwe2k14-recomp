// S103 L31A: the arena set's rebuild debounce (EnsureArena, rf_c_core.cpp). The signature (slots, moving, screens) can flap for a frame or two at a look flip or a movie loop;
// every rebuild retires a whole GPU set. The set is rebuilt only after the same NEW signature was SEEN on `k` guest frames with no other signature seen between; meanwhile the
// old set keeps drawing. S112 TRONMP4: frames, not consecutive frames: a phone that drops ticks draws (and asks) every other guest frame or so, and a gap is no evidence of a
// flap (a flap is seen as a frame with another signature, which restarts the count); the old "a gap restarts" rule kept newly sized stage screens on the idle black for whole
// entrances there. A guest clock that goes back (a new job's record) restarts the count.
// Pure logic (no game, no GPU): unit-tested by tools\renderer\own_nodes_unit.cpp (debounce_*; planted twin 18 = the old gap rule).
#pragma once
#include <cstdint>

namespace rdr_scene::rf::c {

inline constexpr uint32_t kRebuildDebounceFrames = 8;

struct SigDebounce {
  uint64_t pending = 0, first_frame = 0, last_frame = 0;
  uint32_t seen = 0;
  bool active = false;
  // `current` = the signature of the built set, `sig` = this frame's. True = rebuild now. A call for a frame already counted does not count twice (several appliers ask in one frame).
  bool Step(uint64_t current, uint64_t sig, uint64_t frame, uint32_t k = kRebuildDebounceFrames) {
    if (sig == current) { active = false; return false; }
    if (!active || pending != sig) { active = true, pending = sig, seen = 1, first_frame = last_frame = frame; return k <= 1; }
    if (frame == last_frame) return seen >= k;
    if (frame < last_frame) { seen = 1, first_frame = frame; last_frame = frame; return k <= 1; }   // the clock went back: a new run
    last_frame = frame, ++seen;   // a later frame seen with the same new signature, whatever the gap (S112 TRONMP4)
    return seen >= k;
  }
};

}  // namespace rdr_scene::rf::c
