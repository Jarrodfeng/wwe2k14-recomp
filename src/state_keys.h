// S112 STATEKEYS / STATEKEYS2 / STATEKEYS3 (docs\research\s112\STATEKEYS3.md): the GAME side of src\state_keys_core.h. src\slot_handover.h calls MovesOf
// when it exports a seat's state (ReadOwnState), VacateMoved when it purges the seat (PurgeSeat), CawRec for the write-back (WhereBack, Restore) and
// RelinkAttires when it lays a state over a seat (LayState), CawThere for what his file still needs (ExportSeat, DropReturned), and RecordAt for the away
// table's lay (LayAwayRefs). rarr = [0x8376F3C0] (block A): the 400 roster rows at rarr + 204 (id - 100), the 100 created-superstar records at rarr +
// 0x1E500 + 2924 i (sub_827DA788). Pure inline: no hook, no cvar, no static.
#pragma once

#include <cstdint>
#include <vector>

#include "seat_refs_core.h"
#include "seats.h"
#include "state_keys_core.h"

namespace wwe2k14::state_keys {

// The record of created-superstar slot i, 0 = block A is not there or the record is not readable.
inline uint32_t CawAt(uint32_t rarr, uint32_t i) {
  if (!seats::Plausible(rarr)) return 0;
  const uint32_t a = rarr + sr::kCawBase + sr::kCawStride * i;
  return seats::Readable(a, sr::kCawStride) ? a : 0;
}

// The live record of character `id` (0..99 a created superstar, 100..499 a roster row) with its ally / rival slots readable; nullptr = none.
inline uint8_t* RecordAt(uint8_t* base, uint32_t rarr, int id) {
  if (!seats::Plausible(rarr) || id < 0 || id > st::kLastId) return nullptr;
  const uint32_t a = id < st::kFirstId ? rarr + sr::kCawBase + sr::kCawStride * uint32_t(id) : rarr + sr::kRowStride * uint32_t(id - st::kFirstId);
  return seats::Readable(a, uint32_t(sr::kRowRefEnd)) ? seats::P(base, a) : nullptr;
}

// Every attire based on `seat` (read only): what his state file keeps (the slot and the whole record).
inline std::vector<CawMove> MovesOf(uint8_t* base, uint32_t rarr, int seat) {
  std::vector<CawMove> v;
  for (uint32_t i = 0; i < sr::kCawCount; ++i) {
    const uint32_t a = CawAt(rarr, i);
    CawMove m;
    if (a && MoveOf(seats::P(base, a), seat, uint8_t(i), m)) v.push_back(m);
  }
  return v;
}

// (S112 STATEKEYS3) Slot i's live record, nullptr = block A is not there or the record is not readable.
inline uint8_t* CawRec(uint8_t* base, uint32_t rarr, int i) {
  const uint32_t a = i >= 0 && i < int(sr::kCawCount) ? CawAt(rarr, uint32_t(i)) : 0;
  return a ? seats::P(base, a) : nullptr;
}

// Whether a slot holds the record `m` now (SameCaw, any +2060): its own, or (S112 STATEKEYS3) the one an earlier return moved it to.
inline bool CawThere(uint8_t* base, uint32_t rarr, const CawMove& m) {
  for (int i = 0; i < int(sr::kCawCount); ++i) {
    const uint8_t* r = CawRec(base, rarr, i);
    if (r && r[kCawUsed] != 0 && SameCaw(r, m.rec.data())) return true;
  }
  return false;
}

// Every move of his file whose slot still holds that record: the slot -> the game's empty slot (2924 zero bytes) and (S112 STATEKEYS3) the id's two
// matches / wins words 0, as the game's own delete sub_827DA978 leaves a slot (+2C, +B4). Returns the slots emptied.
inline std::vector<int> VacateMoved(uint8_t* base, uint32_t rarr, const std::vector<CawMove>& moves) {
  std::vector<int> out;
  for (const CawMove& m : moves) {
    const uint32_t a = CawAt(rarr, m.slot);
    if (!a || !Vacate(seats::P(base, a), m)) continue;
    out.push_back(m.slot);
    const uint32_t w = StatsAddr(m.slot);
    if (seats::Readable(w, 8)) ZeroStats(seats::P(base, w));
  }
  return out;
}

// (A version-2 file) his parked attires based on `seat`, each only while it is still the record he left. Returns how many.
inline int RelinkAttires(uint8_t* base, uint32_t rarr, const std::vector<BaseLink>& links, int seat) {
  int n = 0;
  for (const BaseLink& l : links) {
    const uint32_t a = CawAt(rarr, l.slot);
    if (a && Relink(seats::P(base, a), l, seat)) ++n;
  }
  return n;
}

}  // namespace wwe2k14::state_keys
