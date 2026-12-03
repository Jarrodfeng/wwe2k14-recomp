// S112 REFLEAK (docs\research\s112\REFLEAK.md): the GAME side of src\seat_refs_core.h. src\slot_handover.h PurgeSeat calls PurgeLeftRefs after the
// game's own purge (sub_827DB798) for a seat whose occupant leaves (a guest at a page flip, GuestLeaves; any leaver at a save load, BeforeSeating).
// Pure inline: no hook, no cvar, no static.
#pragma once

#include <rex/hook.h>
#include <rex/ppc/context.h>

#include <cstdint>
#include <map>
#include <string>

#include "guest_call.h"
#include "seat_refs_core.h"
#include "seats.h"
#include "state_keys_core.h"  // S112 STATEKEYS2: a purge's memo (the away table)

REX_EXTERN(sub_82B640D0);  // the Universe index of a character id (r3 = id): 0..499, or -1 (the index sub_82B79070 / sub_82B7C850 use)

namespace wwe2k14::seat_refs {

struct Cleared {
  int refs = 0;           // ally / rival slots emptied
  bool universe = false;  // the seat's own Universe counters and friend / enemy lists were reset
};

// (S112 STATEKEYS2) What a purge remembers: each slot it empties is kept in `away` as naming `gone`, under the holder of its record
// (state_keys::HolderOf with `stay` = seat -> key of the men whose rows stay in memory). No `away` = the slots are only emptied.
struct Memo {
  std::string gone;
  const std::map<int, std::string>* stay = nullptr;
  state_keys::Away* away = nullptr;
};

// rarr = [0x8376F3C0] (block A). Every roster row (id 100 + r) and every created-superstar record (id i): an ally / rival slot naming `seat` -> 512 (and,
// with a memo, remembered). Returns how many. (S112 STATEKEYS: also called by src\slot_handover.h ForgetArrival for a seat whose planned arrival at a
// page flip could not be seated.)
inline int ClearRefsTo(uint8_t* base, uint32_t rarr, int seat, const Memo& m = Memo()) {
  int n = 0;
  if (!seats::Plausible(rarr)) return 0;
  auto one = [&](uint32_t a, int id) {
    if (!seats::Readable(a, uint32_t(kRowRefEnd))) return;
    uint8_t* rec = seats::P(base, a);
    if (m.away && m.stay) n += state_keys::ForgetSeat(rec, seat, state_keys::HolderOf(id, seats::g_roster, *m.stay), m.gone, *m.away);
    else n += ClearRowRefs(rec, seat);
  };
  for (uint32_t r = 0; r < kRosterRows; ++r) one(rarr + kRowStride * r, st::kFirstId + int(r));
  for (uint32_t i = 0; i < kCawCount; ++i) one(rarr + kCawBase + kCawStride * i, int(i));
  return n;
}

// rarr = [0x8376F3C0] (block A). ClearRefsTo (with the memo), then the seat's own Universe counters and friend / enemy lists (index sub_82B640D0(seat))
// back to their new-save values. Only the words named are written.
inline Cleared PurgeLeftRefs(uint8_t* base, scene_director::Caller& call, uint32_t rarr, int seat, const Memo& m = Memo()) {
  Cleared c;
  c.refs = ClearRefsTo(base, rarr, seat, m);
  const int32_t u = int32_t(call(sub_82B640D0, {uint64_t(seat)}));
  if (u >= 0 && uint32_t(u) < kUniCount) {
    const uint32_t cnt = rarr + kUniverse + kCounterStride * uint32_t(u);
    const uint32_t fr = rarr + kUniverse + kFriendBase + kFriendStride * uint32_t(u);
    if (seats::Readable(cnt, kCounterStride) && seats::Readable(fr, kFriendStride)) {
      ResetCounters(seats::P(base, cnt));
      ResetFriends(seats::P(base, fr));
      c.universe = true;
    }
  }
  return c;
}

}  // namespace wwe2k14::seat_refs
