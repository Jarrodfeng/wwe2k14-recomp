// S112 REFLEAK (docs\research\s112\REFLEAK.md): the PURE half of "nothing a seat's last occupant left behind passes to the next man in the seat".
// std only (no rex / Windows / game headers). The game side is src\seat_refs.h, called by src\slot_handover.h (PurgeSeat: a seat's occupant leaves;
// LayState: a character's own state is laid over a seat). Unit: tools\seats\seat_refs_unit.cpp (built and run, with planted twins, by
// tools\seats\seat_refs_selftest.py).
//
// What the game's own purge of a gone id (sub_827DB798) does not reach, and what is done here instead:
//   * the MY WWE allies / rivals of EVERY character (row +60 / +70, u16 x 5 each, 512 = empty): a slot naming the seat is emptied, as the game's
//     purge empties a Universe friend / enemy slot naming the id (sub_82B6EBB0);
//   * the seat's own Universe counters (U + 360 i) and friend / enemy lists (U + 180000 + 20 i), i = the Universe index of the seat: set back to the
//     values a new save gives them (sub_82B7AC60), as the game's purge resets the seat's own Universe record (sub_82B7CFC0);
//   (S112 STATEKEYS) a character's own allies / rivals carried in his state file name the MAN, not the seat: src\state_keys_core.h.
// Every buffer here is the game's live (big-endian) form.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <set>

#include "seats_core.h"

namespace wwe2k14::seat_refs {

namespace st = wwe2k14::seats;

// The MY WWE allies / rivals of a character: u16 x 5 at +60 and u16 x 5 at +70 of his record (a roster row, or a created superstar's record: the
// game's getter sub_822C0898 returns either), 512 = an empty slot. Written by the ALLIES SLOTS pages through sub_829ED0B8 (allies) / sub_829ED188 (rivals).
constexpr size_t kAllyOff = 60, kRivalOff = 70, kRefSlots = 5, kRowRefEnd = kRivalOff + 2 * kRefSlots;  // the slots end at +80
constexpr uint16_t kNoChar = 512;
// Block A ([0x8376F3C0]): 400 roster rows of 204 bytes at +0; 100 created-superstar records of 2924 bytes at +0x1E500 (sub_827DA788).
constexpr uint32_t kRosterRows = 400, kRowStride = 204, kCawBase = 0x1E500, kCawCount = 100, kCawStride = 2924;
// The Universe area U = A + 0x76CA4 (sub_827D9020). Per Universe index i = sub_82B640D0(id), i < 500:
//   counters  U + 360 i           360 bytes (per-title u16 x 86 at +0 and at +172, +344 .. +359)
//   friends   U + 180000 + 20 i   u16 x 5 friends + u16 x 5 enemies, 512 = empty
constexpr uint32_t kUniverse = 0x76CA4, kUniCount = 500, kCounterStride = 360, kFriendBase = 180000, kFriendStride = 20;

// The ally / rival slots of `rec` (at least kRowRefEnd bytes) that name `seat` -> 512. Returns how many were emptied.
inline int ClearRowRefs(uint8_t* rec, int seat) {
  int n = 0;
  for (size_t off : {kAllyOff, kRivalOff})
    for (size_t k = 0; k < kRefSlots; ++k) {
      uint8_t* p = rec + off + 2 * k;
      if (st::Be16(p) == uint16_t(seat)) st::PutBe16(p, kNoChar), ++n;
    }
  return n;
}

// One Universe counters entry back to the new-save values (sub_82B7AC60 +88..+C8): u16 x 86 at +0 and at +172 = 0, +344 = 0x3C000000, +348 = 0,
// +352 / +353 = 0, +354 = 14, +355 = 0, +356 .. +359 = 0.
inline void ResetCounters(uint8_t* e) {
  std::memset(e, 0, kCounterStride);
  st::PutBe32(e + 344, 0x3C000000u);
  e[354] = 14;
}

// One friend / enemy entry back to the new-save values (sub_82B7AC60 +F4 / +F8): ten empty slots.
inline void ResetFriends(uint8_t* e) {
  for (uint32_t k = 0; k < kFriendStride / 2; ++k) st::PutBe16(e + 2 * k, kNoChar);
}

}  // namespace wwe2k14::seat_refs
