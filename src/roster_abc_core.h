// S110 DLCRANK (docs\research\s110\DLCRANK.md), widened by S112 ABCTABS (docs\research\s112\ABCTABS.md): the PURE half of "the select lists in one
// alphabetical order". std only (plus the one collation in seat_bind_core.h); src\roster_abc.h is the game side. Unit: tools\roster_abc\roster_abc_unit.cpp
// (planted twins: roster_abc_selftest.py).
//
// The list the game has just built (list 4) holds entries in rank order (the stock rows alphabetical, then the DLC rows in pack order, the imports, and the
// created superstars by their own rank word). The entries that MOVE (Moves(): every character entry with a name) are refilled in the positions the moving
// entries already hold, in alphabetical order; every other entry stays exactly where it is. Every tab of the select screen walks list 4 through its filter,
// so every tab reads alphabetical.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "seat_bind_core.h"  // seat_bind::FoldedName: the ONE collation (letters by case-folded base letter, digits / symbols first, a leading THE dropped)

namespace wwe2k14::roster_abc {

struct AbcItem {
  std::string name;    // the display name ("" sorts first among the moving entries; the game side never marks a nameless entry as moving: Moves())
  bool moves = false;  // only these move
};

// S112 ABCTABS: which entry of a select list takes part in the order. `word` is the list's id word: bit 31 set = a created-superstar POOL index (named
// through a pool record, not read here: it keeps its place); a word of 500 or more is no character id (it keeps its place); any other id (0..99 the
// created superstars, 100..499 the stock, DLC and imported rows) moves when its name was read.
inline bool Moves(uint32_t word, const std::string& name) {
  if (word & 0x80000000u) return false;
  if (word >= 500) return false;
  return !name.empty();
}

// A PERMUTATION of 0..n-1: result[p] = the index of the entry that belongs at position p. Indexes that do not move map to themselves; the moving
// positions (in list order) are refilled with the moving entries stable-sorted by FoldedName (ties keep list order: the rank order, so a Retro row
// whose name equals the plain one stays after it).
inline std::vector<int> AbcOrder(const std::vector<AbcItem>& items) {
  const int n = int(items.size());
  std::vector<int> out(n);
  std::vector<int> pos;  // the positions the downloaded entries hold, ascending
  for (int i = 0; i < n; ++i) {
    out[i] = i;
    if (items[i].moves) pos.push_back(i);
  }
  std::vector<std::vector<uint32_t>> key(n);
  for (int p : pos) key[p] = seat_bind::FoldedName(items[p].name);
  std::vector<int> order = pos;
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
    return std::lexicographical_compare(key[a].begin(), key[a].end(), key[b].begin(), key[b].end());
  });
  for (size_t k = 0; k < pos.size(); ++k) out[pos[k]] = order[k];
  return out;
}

inline bool IsIdentity(const std::vector<int>& perm) {
  for (size_t i = 0; i < perm.size(); ++i)
    if (perm[i] != int(i)) return false;
  return true;
}

}  // namespace wwe2k14::roster_abc
