// S103 SPBF (review M1): the one decision "is this crowd figure drawn" of the stream-free crowd (live_crowd.cpp add_member), pure, so a unit test (tools\crowd\crowd_density_test.cpp) can prove that CROWD DENSITY
// applies to the far CARDS as well as the members (the stream binder culls both: binder.h CrowdRank, crowd_cards_core.cpp). The first stream-free version returned from the card branch before the density test.
// No game or SDK includes.
#pragma once
#include <cstdint>

namespace rdr_scene::crowd_density {

enum class Figure { Skipped, Culled, Drawn };   // Skipped: a test switch left this kind out (counted as a skip); Culled: the player's CROWD DENSITY (counted, not a skip); Drawn

// `rank()` is the figure's 0-99 density rank (crowd_rank.h); it is asked only when density < 100 (100 = every figure: no test, no cost) and only for a figure not already skipped.
template <class RankFn>
inline Figure Decide(bool card, bool no_cards, bool no_members, int density, RankFn rank) {
  if (card ? no_cards : no_members) return Figure::Skipped;
  if (density < 100 && int(rank()) >= density) return Figure::Culled;
  return Figure::Drawn;
}

// S112 CROWDCULL-GPU review: the density rank (0-99) of a stands member of the game's words (record version 3: member k of person type `type`), a stateless hash of the member's
// identity. The member keeps it in every frame, as a body and as a far card, whatever the game's cull does to the members around it, with no memory of earlier frames, so the GPU
// cull pass (rdr_crowd_cull.comp MemberRank, word for word) and the CPU list (live_crowd.cpp, the words' members) cull the same members. The position tracker (crowd_rank.h) stays
// for the figures that can move (record objects, run members, singles).
inline uint32_t MemberRank(uint32_t type, uint32_t k) {
  uint32_t h = (type + 1u) * 0x9E3779B1u ^ k * 0x85EBCA77u;
  h ^= h >> 16, h *= 0x7FEB352Du, h ^= h >> 15, h *= 0x846CA68Bu, h ^= h >> 16;
  return h % 100u;
}

}  // namespace rdr_scene::crowd_density
