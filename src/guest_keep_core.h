// S112 GUESTKEEP (docs\research\s112\GUESTKEEP.md; Jarrod 2026-12-03: "once the save has designated someone important, they should stay in their seat
// properly"): the PURE half of "an important page superstar keeps his seat". std only (no game, no SDK), PC + Android. The game side is src\guest_keep.h
// (it copies the blocks below out of guest memory); the pager (src\seat_bind_core.h Catalog::kept) never unbinds a kept guest at a flip, so the game's
// purge of his seat (sub_827DB798, run by src\slot_handover.h GuestLeaves) never strips his belts, teams or Universe stories. Unit + planted twins:
// tools\seats\guest_keep_unit.cpp, tools\seats\guest_keep_selftest.py.
//
// A guest is IMPORTANT while the save names his seat id in one of these places (A = block A, [0x8376F3C0]; U = A + 0x76CA4, sub_827D9020; big-endian):
//   titles     A + 0x112828 + 676 t (t < 86): the holders u32 at +156 + 4k and the Universe set at +164 + 4k (k < 2)
//              (sub_827D9518 walks the same 86 through sub_822D0010 -> sub_822554E8 (+156); save_character_refs.md R1 / R2)
//   teams      A + 81600 + 304 (70 set + i) (set < 2, i < 70): u16 members at +0 + 2j for j < the count byte +15
//              (sub_822CBF90 the record, sub_822CC680 the member walk; the purge's sub_827D94A0 deletes both sets; R4)
//   rivalries  U + 262944 + 12 e (e < 240): in use when the byte +8 != 0 (sub_82B792A0); u16 ids at +0 + 2j (j < 4; init 512, sub_82B79278; R9)
//   stories    U + 265832 + 32 k (k < 32): in use when the u16 +0 != 0 (sub_82B87498); participants u16 at +8 + 4j (j < 6) (universe.md section 6; R10)
//   plans      the 32-byte headers of the rivalry / story plans U + 200152 + 3272 c (c < 18) and U + 555996 + 3272 c (c < 25): u16 ids at +0 + 2j,
//              j < 2 when the byte +12 is 0, 4 when it is 1, none else (sub_82B7E728 with sub_82B81110; R8)
//   card       the current card U + 259048 + 252 m (m < 10), a match not yet played (status +3 != 2): the count byte +2 participants; a Royal Rumble type
//              (+0 = 20..23, sub_822BA578) or the bare-id kind (sub_82B79F00: flag bits 8..10 of +4 = 4, i.e. byte +5 & 7 == 4) holds bare u16 ids at
//              +16 + 2k, any other match a 12-byte record per participant with its id at +16 + 12k (sub_82B7A400; R18; universe_strip_core.h)
// The game compares team members by their rows' +4 words (sub_822C1E88); a guest's row +4 is his seat (seat_bind_core.h MakeRow, slot_handover_core.h
// RetargetRow), so every place names him by the seat id.
// A PENDING seat (slot_handover.h g_pending: a man left it and the Universe roster check has not yet run the game's deferred purge sub_82B72538 for it) is
// named by its Universe places (rivalries, stories, plans, the card) on behalf of the man who LEFT: only its titles and teams (the purge sub_827DB798 clears
// those at once) can name the guest sitting there now.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "universe_strip_core.h"

namespace wwe2k14::guest_keep {

namespace us = wwe2k14::universe_strip;

constexpr uint32_t kUniverse = 0x76CA4;  // U = A + this (sub_827D9020)
constexpr uint32_t kTitles = 0x112828, kTitleStride = 676, kTitleCount = 86, kHolders = 156, kUniHolders = 164, kHolderSlots = 2;
constexpr uint32_t kTeams = 81600, kTeamStride = 304, kTeamsPerSet = 70, kTeamSets = 2, kTeamCountByte = 15, kTeamMaxMembers = 7;  // (7 u16 fit before +15)
constexpr uint32_t kRivals = 262944, kRivalStride = 12, kRivalCount = 240, kRivalUsed = 8, kRivalIds = 4;
constexpr uint32_t kStories = 265832, kStoryStride = 32, kStoryCount = 32, kStoryIds = 8, kStoryIdStep = 4, kStoryIdMax = 6;
constexpr uint32_t kPlansWeekly = 200152, kPlansWeeklyCount = 18, kPlansPpv = 555996, kPlansPpvCount = 25, kPlanStride = 3272, kPlanHead = 32, kPlanKind = 12;
constexpr uint32_t kCard = 259048, kMatchStride = 252, kMatchType = 0, kMatchPeople = 2, kMatchStatus = 3, kMatchKindByte = 5;

constexpr size_t kTitlesBytes = size_t(kTitleStride) * kTitleCount;
constexpr size_t kTeamsBytes = size_t(kTeamStride) * kTeamsPerSet * kTeamSets;
constexpr size_t kRivalsBytes = size_t(kRivalStride) * kRivalCount;
constexpr size_t kStoriesBytes = size_t(kStoryStride) * kStoryCount;
constexpr size_t kPlansBytes = size_t(kPlanHead) * (kPlansWeeklyCount + kPlansPpvCount);
constexpr size_t kCardBytes = size_t(kMatchStride) * us::kMatches;

// Copies of the game's memory (big-endian). A block shorter than its size above (not readable) is skipped. `plans` = the 43 plan headers back to back,
// the 18 weekly ones first.
struct Blocks {
  std::vector<uint8_t> titles, teams, rivals, stories, plans, card;
};

inline uint32_t Be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// The bare-id kind of a card match (sub_82B79F00: the flag bits 8, 9, 10 of the bit array at +4 read as b10 b9 b8 = 0b100; bit n = byte +4 + n / 8, n % 8).
inline bool BareKind(const uint8_t* m) { return (m[kMatchKindByte] & 7) == 4; }
inline bool RumbleType(uint8_t type) { return type >= 20 && type <= 23; }

// "" = the save names the seat nowhere above (he pages as any guest); else the first place found, for the log. `universe` false = a pending seat: the
// Universe places are not read (they name the man who left).
inline std::string Why(const Blocks& b, int seat, bool universe = true) {
  if (seat < 100 || seat > 499) return {};
  const uint32_t id = uint32_t(seat);
  if (b.titles.size() >= kTitlesBytes)
    for (uint32_t t = 0; t < kTitleCount; ++t) {
      const uint8_t* r = b.titles.data() + size_t(kTitleStride) * t;
      for (uint32_t k = 0; k < kHolderSlots; ++k) {
        if (Be32(r + kHolders + 4 * k) == id) return "holds title " + std::to_string(t);
        if (Be32(r + kUniHolders + 4 * k) == id) return "holds title " + std::to_string(t) + " (the Universe set)";
      }
    }
  if (b.teams.size() >= kTeamsBytes)
    for (uint32_t i = 0; i < kTeamsPerSet * kTeamSets; ++i) {
      const uint8_t* r = b.teams.data() + size_t(kTeamStride) * i;
      const uint32_t n = r[kTeamCountByte] < kTeamMaxMembers ? r[kTeamCountByte] : kTeamMaxMembers;
      for (uint32_t j = 0; j < n; ++j)
        if (Be16(r + 2 * j) == id) return "in team " + std::to_string(i % kTeamsPerSet) + " of set " + std::to_string(i / kTeamsPerSet);
    }
  if (!universe) return {};
  if (b.rivals.size() >= kRivalsBytes)
    for (uint32_t e = 0; e < kRivalCount; ++e) {
      const uint8_t* r = b.rivals.data() + size_t(kRivalStride) * e;
      if (r[kRivalUsed] == 0) continue;
      for (uint32_t j = 0; j < kRivalIds; ++j)
        if (Be16(r + 2 * j) == id) return "in Universe rivalry " + std::to_string(e);
    }
  if (b.stories.size() >= kStoriesBytes)
    for (uint32_t k = 0; k < kStoryCount; ++k) {
      const uint8_t* r = b.stories.data() + size_t(kStoryStride) * k;
      if (Be16(r) == 0) continue;
      for (uint32_t j = 0; j < kStoryIdMax; ++j)
        if (Be16(r + kStoryIds + kStoryIdStep * j) == id) return "in Universe story slot " + std::to_string(k);
    }
  if (b.plans.size() >= kPlansBytes)
    for (uint32_t c = 0; c < kPlansWeeklyCount + kPlansPpvCount; ++c) {
      const uint8_t* r = b.plans.data() + size_t(kPlanHead) * c;
      const uint32_t n = r[kPlanKind] == 0 ? 2 : r[kPlanKind] == 1 ? 4 : 0;
      for (uint32_t j = 0; j < n; ++j)
        if (Be16(r + 2 * j) == id) return "in Universe rivalry plan " + std::to_string(c);
    }
  if (b.card.size() >= kCardBytes)
    for (int m = 0; m < us::kMatches; ++m) {
      const uint8_t* r = b.card.data() + size_t(kMatchStride) * size_t(m);
      if (r[kMatchStatus] == us::kStatusResult) continue;  // a played match is a result, not a booking
      const bool rumble = RumbleType(r[kMatchType]), bare = !rumble && BareKind(r);
      const int cap = us::SlotCap(rumble, bare), n = r[kMatchPeople] < cap ? r[kMatchPeople] : cap;
      for (int k = 0; k < n; ++k)
        if (Be16(r + (rumble || bare ? us::BareIdOffset(k) : us::IdOffset(k))) == id) return "booked on the Universe card (match " + std::to_string(m) + ")";
    }
  return {};
}

// The guests (seat -> key) the save names somewhere above: they keep their seats through a flip. `why` (optional) = seat -> the place, for the log.
// `pending` (optional) = the seats whose deferred Universe purge is still to run: only their titles and teams count.
inline std::map<int, std::string> Kept(const Blocks& b, const std::map<int, std::string>& guests, std::map<int, std::string>* why = nullptr,
                                       const std::set<int>* pending = nullptr) {
  std::map<int, std::string> out;
  for (const auto& [seat, key] : guests) {
    const std::string w = Why(b, seat, !(pending && pending->count(seat)));
    if (w.empty()) continue;
    out[seat] = key;
    if (why) (*why)[seat] = w;
  }
  return out;
}

}  // namespace wwe2k14::guest_keep
