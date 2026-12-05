// S110 ENTRBODIES (docs\research\s110\ENTRBODIES.md): the bodies of the game's characters, handed from the game thread to our scene loader while the game's scene start is held behind its
// loading card (src\scene_start_wait_hooks.h). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause. Pure: no game or SDK includes (tools\renderer\host_core_unit.cpp drives it).
//   Why: the record names a body only once the game's skin update has sized its skeleton (wrestler_contrib.cpp LatchTargets: no node count = no target), which happens on the start's first
//   frame, so the loader asked it only after the start (run 330: slots 6-8 asked 0.26 s after the wait opened). The characters, their descriptors and keys exist before the start
//   (sub_8273D0C0 step 1 hands every slot's character to sub_82512A58; step 2 waits until none of the nine is loading).
//   Game thread (src\scene_start_bodies.h Publish): Set each seat's body, named exactly as the record will name it (WrestlerContributor::SlotKeyLink). Host (LiveSceneDraw::AskStartBodies):
//   TakeIfNew, then ModelCache::Want (the key Get looks up) and the loader queue. Reset at each arm: a new start asks its seats' bodies again (a rematch too).
// S114 RUMBLEHITCH (docs\research\s114\RUMBLEHITCH.md): the board is PER SEAT of the game's character table (0x836F38D0, kSeats words), so it holds at most one body per seat: the count is the
//   game's own, whatever the match (a 40-man Royal Rumble refills the same six ring seats). A character made DURING a match (a Rumble entrant, a run-in) is named when the game registers him
//   in his seat (src\scene_mid_bodies.h, the slot register sub_8251E928), and the body of a character who LEFT his seat goes on the retire list (Leave): the host drops it once the record no
//   longer names it (LiveSceneDraw::RetireLeftBodies), so the bodies on the GPU follow the game's seats instead of growing with every entrant.
#pragma once
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "scene_start_wait.h"   // START_WAIT_PLANT (plant 13)

namespace rdr_scene::startbodies {

#ifdef WWE2K14_HOST_PLANTS
inline int g_seat_plant = 0;   // test only: 1 a seat's leaving body is never retired (the board before RUMBLEHITCH); 2 a seat arrival is never asked mid-match (the hold-only ask);
                               // 3 a body still named by another seat is retired anyway; 4 a seat's body renamed under the same occupant address is not given up (the rule before STREAKMEM)
#define SEAT_PLANT(n) (::rdr_scene::startbodies::g_seat_plant == (n))
#else
#define SEAT_PLANT(n) false
#endif

inline constexpr size_t kSeats = 9;   // the game's character table 0x836F38D0: 9 words (slotkey::kSlotTable; drawn_slots.h kSlots)

struct Body {
  std::string pac, entry;   // the AssetRef the record will carry (pac\ch\chNNN.pac, model_key:K[/c:...])
  uint32_t variant = 0;
  bool operator==(const Body& o) const { return variant == o.variant && pac == o.pac && entry == o.entry; }
  std::string Key() const { return pac + "|" + entry + "|" + std::to_string(variant); }   // ModelCache's key (record_frame.cpp AssetKey, ModelCache::Want)
};

class Board {
 public:
  // Game thread: seat `s`'s occupant `ch` is named `b` now. true = asked anew (a body new to this seat since the last arm): scene_start_wait.h NoteAsked re-stamps a held start's decision.
  // A seat whose BODY changed gives its old body up as Leave does: a new occupant without a Leave seen first (a slot swap), or the same occupant address named by another body
  // (S112 STREAKMEM: a character rebuilt at a freed one's address, a key renamed once its colours latch). The old rule asked for a new address too, so a renamed seat dropped its old body from the
  // board while the cache kept it resident for good.
  bool Set(size_t s, uint32_t ch, const Body& b) {
    if (s >= kSeats || !ch) return false;
    std::lock_guard<std::mutex> l(mu_);
    Seat& st = seats_[s];
    if (st.has && !(st.body == b) && (st.ch != ch || !SEAT_PLANT(4))) GiveUpL(s);
    const bool grew = !st.has || !st.asked || !(st.body == b);
    st.ch = ch, st.body = b, st.has = true, st.asked = true;
    if (grew) ++seq_;
    return grew;
  }
  // Game thread: `ch` left seat `s` (the game's table no longer holds him there). His body goes on the retire list unless another seat's occupant is named by it.
  void Leave(size_t s, uint32_t ch) {
    if (s >= kSeats) return;
    std::lock_guard<std::mutex> l(mu_);
    if (seats_[s].has && seats_[s].ch == ch) GiveUpL(s);
  }
  // Game thread, at each arm (a match load's step 0, a card item): a new start asks every seat's body again. The seats keep their occupants (their departures still retire their bodies).
  void Reset() {
    std::lock_guard<std::mutex> l(mu_);
    if (START_WAIT_PLANT(13)) return;
    for (Seat& st : seats_) st.asked = false;
    ++seq_;
  }
  // Host thread: when the board changed since `seen` (`seen` is updated): `ask` = every named seat's body, `retire` = the bodies given up since the last take (moved out). false = no change.
  bool TakeIfNew(uint64_t& seen, std::vector<Body>& ask, std::vector<Body>& retire) {
    std::lock_guard<std::mutex> l(mu_);
    if (seen == seq_) return false;
    seen = seq_;
    ask.clear();
    for (const Seat& st : seats_)
      if (st.has) ask.push_back(st.body);
    retire.swap(retire_);
    retire_.clear();
    return true;
  }
  size_t Size() const {   // the seats named (at most kSeats)
    std::lock_guard<std::mutex> l(mu_);
    size_t n = 0;
    for (const Seat& st : seats_) n += st.has ? 1u : 0u;
    return n;
  }
  void Clear() {   // test only: no seat, nothing to retire
    std::lock_guard<std::mutex> l(mu_);
    for (Seat& st : seats_) st = Seat{};
    retire_.clear();
    ++seq_;
  }

 private:
  struct Seat { uint32_t ch = 0; Body body; bool has = false, asked = false; };
  void GiveUpL(size_t s) {   // mu_ held
    const Body b = seats_[s].body;
    seats_[s] = Seat{};
    bool held = false;
    for (const Seat& o : seats_) held = held || (o.has && o.body == b);
    if (!SEAT_PLANT(1) && (!held || SEAT_PLANT(3))) retire_.push_back(b);
    ++seq_;
  }
  mutable std::mutex mu_;
  Seat seats_[kSeats];
  std::vector<Body> retire_;
  uint64_t seq_ = 0;
};

inline Board& TheBoard() {
  static Board b;
  return b;
}

// S114 RUMBLEHITCH: the game's character table between two calls of its slot register (src\scene_mid_bodies.h). Step = what changed: `arrived` bit s = seat s holds a new character,
// `left[s]` = the character that left seat s (0 = none). Game thread only.
struct SeatChange { uint32_t arrived = 0; uint32_t left[kSeats] = {}; };
class SeatWatch {
 public:
  SeatChange Step(const uint32_t now[kSeats]) {
    SeatChange c;
    for (size_t s = 0; s < kSeats; ++s) {
      if (now[s] == last_[s]) continue;
      if (last_[s]) c.left[s] = last_[s];
      if (now[s]) c.arrived |= 1u << s;
      last_[s] = now[s];
    }
    return c;
  }
 private:
  uint32_t last_[kSeats] = {};
};
// Which seats the mid-match ask names now: the seats that arrived and are not named yet (`pending`), in the in-game sequence (`in_game`) and never while a held start asks every seat itself
// (`start_asks` = scene_start_wait.h AskBodiesNow: that path re-stamps the start's decision). Outside a match nothing is asked (the caller forgets the pending seats).
inline uint32_t MidAskSeats(uint32_t pending, bool start_asks, bool in_game) { return start_asks || !in_game || SEAT_PLANT(2) ? 0u : pending; }

}  // namespace rdr_scene::startbodies
