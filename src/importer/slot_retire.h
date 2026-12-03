// S105 IMP (docs\research\s105\IMP_ADV.md item 4): the importer never re-uses a retired slot.
//
// The game copies an import's row into the save once, into an INACTIVE row; after that the save's row wins (edits in the importer
// never reach it). A slot handed to a NEW import after its old one was removed would inherit that stale row (old ratings,
// moveset, attire ids under the new name and model). So a slot that held an import once is "retired" (pack.json "retired": [..]):
// a new import gets a never-used slot, and only when none is left does it fall back to a retired one (last, never refused).
// Pure and portable (importer core, the viewer's panel, the PC check tools\importer\test_imp.cpp).
#pragma once

#include <algorithm>
#include <vector>

#include "gap_seats.h"  // S112 GAPSEATS review: kSeatsMost counts the gap ids

namespace importer::slots {

// The retired list after a manifest write: the old list + every slot in `old_slots` that the new list no longer holds (removed, or
// moved to another slot). S105 IMP review M1: WriteManifest passes the slots of the last BUILT pack (superstars.txt) as `old_slots`:
// a slot no build ever held cannot be in any save, so removing it retires nothing; a slot a character holds NOW is not retired. Sorted, no duplicates.
inline std::vector<int> MergeRetired(const std::vector<int>& old_retired, const std::vector<int>& old_slots,
                                     const std::vector<int>& new_slots) {
  std::vector<int> r = old_retired;
  for (int s : old_slots)
    if (std::find(new_slots.begin(), new_slots.end(), s) == new_slots.end()) r.push_back(s);
  r.erase(std::remove_if(r.begin(), r.end(), [&](int s) { return std::find(new_slots.begin(), new_slots.end(), s) != new_slots.end(); }),
          r.end());
  std::sort(r.begin(), r.end());
  r.erase(std::unique(r.begin(), r.end()), r.end());
  return r;
}

// free slots in the order to hand them out: never-used ones first (their own order), then retired slots no build ever held (no save
// can hold a row there), then retired slots a build held (S105 IMP review M1). `built` = the slots of the last built superstars.txt.
inline std::vector<int> NeverUsedFirst(const std::vector<int>& free_slots, const std::vector<int>& retired,
                                       const std::vector<int>& built = {}) {
  auto has = [](const std::vector<int>& v, int s) { return std::find(v.begin(), v.end(), s) != v.end(); };
  std::vector<int> v, mid, late;
  for (int s : free_slots) (!has(retired, s) ? v : has(built, s) ? late : mid).push_back(s);
  v.insert(v.end(), mid.begin(), mid.end());
  v.insert(v.end(), late.begin(), late.end());
  return v;
}

// S112 SEATCAP (docs\research\s112\SEATCAP.md): how many characters a build may seat as residents. While they fit, every one; with more
// characters than seats, all seats but kGuestSeats, which stay free so the game binds the rest of the library a page at a time (src\seat_bind_core.h
// Catalog::Bindable = the frame's seats minus the residents: with none left there is no page, and nobody past the residents ever reaches the game).
// kGuestSeats = 41 (Jarrod's call, 2026-12-03, DECISIONS: "We should have a FSR higher number, some players already have close to 150 mods"):
// the select screen's largest hold, a Royal Rumble's 40 picks (src\seat_bind_core.h ScreenHeld), + 1 seat for the page being browsed, so an
// all-library Rumble fits and pages stay large; 61 seats stay resident. (S112 SEATCAP first landed 7 = 6 participants + 1.)
inline constexpr int kGuestSeats = 41;
inline int ResidentSeats(int characters, int seats) {
  if (seats <= 0) return 0;
  return characters <= seats ? seats : std::max(0, seats - kGuestSeats);
}

// S112 SEATCAP review: how many MORE characters a screen may seat now (the importer screen's SLOT list and its bulk add): the residents the build
// keeps for `characters` (ResidentSeats) minus the `seated` ones; 0 = a new seat would only be taken back by the next build.
inline int OpenSeats(int characters, int seated, int seats) { return std::max(0, ResidentSeats(characters, seats) - seated); }

// S112 GAPSEATS review: how many seats a library can fill (importer_core.h SeatCount), and whether that is only the estimate: no game files read
// and no frame built, so the gap seats are not counted yet. kSeatsNoFiles = 397..499 minus 399; kSeatsMost = that + every gap id (gap_seats.h).
inline constexpr int kSeatsNoFiles = 102, kSeatsMost = kSeatsNoFiles + gap_seats::kGapCount;
struct SeatTotal {
  int seats = kSeatsNoFiles;
  bool estimate = true;
};
// `offered` = the build's own count on the game files (-1 = they were not read), `frame_seats` = the last built frame's seat lines (-1 = none).
inline SeatTotal ChooseSeats(int offered, int frame_seats) {
  if (offered >= 0) return {offered, false};
  if (frame_seats >= 0) return {frame_seats, false};
  return {};
}

}  // namespace importer::slots
