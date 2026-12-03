// S112 GUESTKEEP (docs\research\s112\GUESTKEEP.md): the GAME side of "an important page superstar keeps his seat": copies the save's places that name a
// character (src\guest_keep_core.h lists them, with the code each is read from) out of guest memory, for the pager's flip (src\seat_bind.h DoFlip). Reads
// only, every block bounds-checked (seats::Readable); a block that is not readable is left empty and skipped by the core.
#pragma once

#include <cstdint>
#include <vector>

#include "guest_keep_core.h"
#include "seats.h"

namespace wwe2k14::guest_keep {

// [at, at + n) of guest memory into v; empty when it is not readable.
inline void CopyOut(uint8_t* base, uint32_t at, size_t n, std::vector<uint8_t>& v) {
  v.clear();
  if (!seats::Readable(at, uint32_t(n))) return;
  const uint8_t* p = seats::P(base, at);
  v.assign(p, p + n);
}

inline Blocks ReadBlocks(uint8_t* base) {
  Blocks b;
  const uint32_t a = seats::U32(base, seats::kRosterPtr);  // block A
  if (!seats::Plausible(a)) return b;
  const uint32_t u = a + kUniverse;
  CopyOut(base, a + kTitles, kTitlesBytes, b.titles);
  CopyOut(base, a + kTeams, kTeamsBytes, b.teams);
  CopyOut(base, u + kRivals, kRivalsBytes, b.rivals);
  CopyOut(base, u + kStories, kStoriesBytes, b.stories);
  CopyOut(base, u + kCard, kCardBytes, b.card);
  std::vector<uint8_t> head;
  for (uint32_t c = 0; c < kPlansWeeklyCount + kPlansPpvCount; ++c) {
    const uint32_t at = c < kPlansWeeklyCount ? u + kPlansWeekly + kPlanStride * c : u + kPlansPpv + kPlanStride * (c - kPlansWeeklyCount);
    CopyOut(base, at, kPlanHead, head);
    if (head.size() != kPlanHead) {  // one header not readable: no plan is read (the core skips a short block)
      b.plans.clear();
      break;
    }
    b.plans.insert(b.plans.end(), head.begin(), head.end());
  }
  return b;
}

}  // namespace wwe2k14::guest_keep
