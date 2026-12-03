// S112 GAPSEATS (docs\research\s112\GAPSEATS.md): the game's unused "gap" roster ids, the second set of seats an imported character may take
// beside 397..499 (Jarrod, DECISIONS 2026-12-03: up to 267 imports in the game at once, the LB / RB pages for the rest).
//
// The game knows a roster id 100..499 as a character only when two static tables name it: the load flag (u8[500] at 0x835DE760, one reader
// sub_822C0AD0) and the valid-id list (u16[235] at 0x82006A00, one reader sub_822C0B18). Both name the same 335 ids (0..99 and the 235 listed
// ones); the 165 ids of 100..376 that neither names are the gaps: no disc character, a blank chEtc row (bank word = the id, music word 255).
// The game side (src\seat_gaps.h) answers both tables for a gap id the frame offers as a seat; the importer (importer_core.cpp FreeSlots)
// offers them after 397..499, minus any this player's files use.
//
// The list is the complement of the valid ids below 377 as the image holds them (`q words 0x82006A00 118`, a sorted list ending with 397..499);
// src\seat_gaps.h checks it against the running image once and answers nothing when they differ. Pure and portable (importer core, the game
// side, tools\importer\test_imp.cpp).
#pragma once

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace importer::gap_seats {

constexpr int kFirstRosterId = 100, kLastGapId = 376;  // the gaps lie in 100..376; 377..499 are all in the valid-id list
// The valid ids of 100..376, as [first, last] runs (112 ids): every other id of 100..376 is a gap (165).
constexpr int kValidRuns[][2] = {
    {100, 107}, {109, 109}, {114, 115}, {119, 119}, {123, 123}, {125, 125}, {130, 131}, {136, 136}, {138, 139}, {144, 145}, {147, 147}, {150, 150},
    {153, 153}, {156, 156}, {159, 161}, {166, 166}, {172, 172}, {176, 177}, {179, 179}, {187, 187}, {192, 193}, {196, 198}, {201, 201}, {205, 205},
    {210, 210}, {215, 215}, {218, 219}, {228, 230}, {246, 246}, {249, 257}, {267, 267}, {272, 272}, {275, 276}, {278, 279}, {287, 288}, {290, 290},
    {298, 299}, {318, 319}, {322, 327}, {334, 336}, {339, 339}, {342, 344}, {346, 349}, {351, 351}, {353, 375}};
constexpr int kGapCount = 165;

// The compact index the game side answers for a gap seat: kCompactBase + its rank among the gaps (235..399). The valid ids hold 0..234; the
// arrays the index reaches: the u8 per character at block B + 0x92C30 holds 400 (sub_827D9F18 / sub_827D9F80: index < 400), the two u16 usage
// counters hold 236 (sub_827EF328 / sub_827EF660 refuse an index >= 236) and the matches / wins pairs 336 after + 100 (sub_827D7F78 / 7FF8 /
// 8078 refuse >= 336): so only the first gap seat has counters, the others none, and nothing is written past an array.
constexpr int kCompactBase = 235;
constexpr int kCompactCap = 400;
// The crowd-sign pictures: 336 blocks of 4 x 2176 bytes at the save file's start, block = compact + 100 (sub_8290BF80 / sub_8290BF18, no upper
// bound of their own). Blocks 0..99 are the created superstars', 100..334 the valid ids'; 335 is held by no id. Every gap seat's pictures are
// that one block (the save has no room for 165 more), so they never land past the area.
constexpr int kSignBlocks = 336, kSharedSignBlock = 335;

inline bool IsGap(int id) {
  if (id < kFirstRosterId || id > kLastGapId) return false;
  for (const auto& r : kValidRuns)
    if (id >= r[0] && id <= r[1]) return false;
  return true;
}

// Every gap id, ascending.
inline const std::vector<int>& All() {
  static const std::vector<int> v = [] {
    std::vector<int> g;
    for (int id = kFirstRosterId; id <= kLastGapId; ++id)
      if (IsGap(id)) g.push_back(id);
    return g;
  }();
  return v;
}

// The gap's rank (0..164), -1 = not a gap.
inline int Rank(int id) {
  const std::vector<int>& g = All();
  const auto it = std::lower_bound(g.begin(), g.end(), id);
  return it != g.end() && *it == id ? int(it - g.begin()) : -1;
}

// The order seats are offered in: 397..499 first (a frame built before the gaps keeps every seat's place and rank), then the gaps ascending.
inline int SeatOrderKey(int seat) { return seat >= 397 && seat <= 499 ? seat - 397 : 1000 + seat; }
inline void SortSeats(std::vector<int>& seats) {
  std::stable_sort(seats.begin(), seats.end(), [](int a, int b) { return SeatOrderKey(a) < SeatOrderKey(b); });
}

// Every seat takes its own entrance bank number (frame_pack.h Plan): with fewer free numbers than seats, the last gap seats are left out (a
// build never fails on a gap seat; 397..499 are never cut here). `seats` in SortSeats order. Returns how many were left out.
inline size_t TrimToBanks(std::vector<int>& seats, size_t banks) {
  size_t cut = 0;
  while (seats.size() > banks && !seats.empty() && IsGap(seats.back())) seats.pop_back(), ++cut;
  return cut;
}

// (S112 GAPSEATS review) The image's valid-id list (`listed`: the u16[235] at 0x82006A00 as the running game holds it; src\seat_gaps.h ImageDiffers
// reads it) is the one this file knows: its ids in 100..376, each counted once, are exactly the 112 valid ones (no gap id among them). "" = it
// agrees; else why not (src\superstars.h Load then takes the gap seats out of the frame, seats::DropGapSeats, and says this).
inline std::string ValidListDiffers(const std::vector<int>& listed) {
  std::set<int> in_range;
  int gaps = 0;
  for (int id : listed)
    if (id >= kFirstRosterId && id <= kLastGapId) in_range.insert(id), gaps += IsGap(id);
  const int valid = kLastGapId - kFirstRosterId + 1 - kGapCount;
  if (gaps == 0 && int(in_range.size()) == valid) return {};
  return "the game's valid-id list differs from the gap list (" + std::to_string(listed.size()) + " ids read, " + std::to_string(in_range.size()) +
         " distinct in 100..376 where " + std::to_string(valid) + " are expected, " + std::to_string(gaps) + " of them gap ids)";
}

}  // namespace importer::gap_seats
