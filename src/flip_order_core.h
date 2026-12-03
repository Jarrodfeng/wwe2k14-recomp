// S112 STATEKEYS2 (docs\research\s112\STATEKEYS2.md, the STATEKEYS review's item 4): the PURE order of a page flip's leaving half, and its lay map. std only
// (no game, no SDK), PC + Android. The game side is src\seat_bind.h DoFlip; unit + planted twins: tools\seats\flip_order_unit.cpp,
// tools\seats\flip_order_selftest.py (reverting the order fails the unit).
//   * Leaves: EVERY leaving guest's state is exported before ANY seat is purged. A purge empties the ally / rival slots naming its seat in every record
//     (src\seat_refs.h), so a guest leaving together with his ally would otherwise export those slots already emptied. A seat whose export fails is
//     refused: he stays, nothing of his is purged.
//   * Stay: the men whose rows stay in memory through the flip. A purge remembers each slot it empties under them (src\state_keys_core.h HolderOf).
//   * After: who sits where once the flip is done: the lay map (src\slot_handover.h SetLayOwners) a laid state's allies / rivals are named by.
// A step is any type with `int seat`, `std::string leave` ("" = nobody leaves) and `std::string arrive` ("" = the seat is left empty): src\seat_bind_core.h Step.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace wwe2k14::flip_order {

// `now` (seat -> key of the man whose rows the seat holds before the flip) without every seat a leaver leaves; a refused seat keeps its man.
template <class S>
inline std::map<int, std::string> Stay(const std::vector<S>& steps, const std::set<int>& refused, const std::map<int, std::string>& now) {
  std::map<int, std::string> m = now;
  for (const S& s : steps)
    if (!s.leave.empty() && !refused.count(s.seat)) m.erase(s.seat);
  return m;
}

// The leaving half of a flip. `exp(step)` exports the leaver's state (false = failed: the seat is added to `refused`); then `purge(step, stay)` runs for
// every leaver whose export passed, with Stay of the flip. A seat already in `refused` (its arrival could not be prepared) is neither exported nor purged.
template <class S, class Export, class Purge>
inline void Leaves(const std::vector<S>& steps, std::set<int>& refused, const std::map<int, std::string>& now, Export&& exp, Purge&& purge) {
  for (const S& s : steps) {
    if (s.leave.empty() || refused.count(s.seat)) continue;
    if (!exp(s)) refused.insert(s.seat);
  }
  const std::map<int, std::string> stay = Stay(steps, refused, now);
  for (const S& s : steps)
    if (!s.leave.empty() && !refused.count(s.seat)) purge(s, stay);
}

// The lay map: `now` with every leaver's seat dropped and every arrival whose seat is `ready` (prepared) seated; an arrival not prepared leaves his seat
// empty. A refused seat keeps its man.
template <class S>
inline std::map<int, std::string> After(const std::vector<S>& steps, const std::set<int>& refused, const std::set<int>& ready, const std::map<int, std::string>& now) {
  std::map<int, std::string> after = now;
  for (const S& s : steps) {
    if (refused.count(s.seat)) continue;
    if (!s.leave.empty()) after.erase(s.seat);
    if (s.arrive.empty()) continue;
    if (ready.count(s.seat)) after[s.seat] = s.arrive;
    else after.erase(s.seat);
  }
  return after;
}

}  // namespace wwe2k14::flip_order
