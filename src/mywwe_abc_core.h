// S112 ABCMYWWE (docs\research\s112\ABCMYWWE.md): the PURE half of "the MY WWE EDIT SUPERSTARS tab list in alphabetical order". std only; the order and
// the collation are src\roster_abc_core.h's (Moves(), AbcOrder(): one rule for every roster list). src\mywwe_abc.h is the game side.
// Unit: tools\mywwe_abc\mywwe_abc_unit.cpp (planted twins: mywwe_abc_selftest.py).
//
// The page's list is an array of (id, category) pairs the game has just put in rank order (sub_82B32B38). Every pair whose id moves (Moves(): a character
// id below 500 with a name) is refilled in the positions the moving pairs already hold, in alphabetical order; the id and its category move TOGETHER;
// every other pair stays where it is.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "roster_abc_core.h"  // roster_abc::Moves, roster_abc::AbcOrder (the one collation: seat_bind::FoldedName)

namespace wwe2k14::mywwe_abc {

struct Pair {
  uint32_t id = 0;   // the character id (page + 8 + 8 i)
  uint32_t cat = 0;  // its category byte, widened (page + 12 + 8 i)
};

// The pairs in their new order. names[i] is the display name of pairs[i] ("" = not read: the pair keeps its place). Same size as pairs.
inline std::vector<Pair> AbcPairs(const std::vector<Pair>& pairs, const std::vector<std::string>& names) {
  const size_t n = pairs.size();
  std::vector<roster_abc::AbcItem> items(n);
  for (size_t i = 0; i < n; ++i) {
    items[i].name = i < names.size() ? names[i] : std::string();
    items[i].moves = roster_abc::Moves(pairs[i].id, items[i].name);
  }
  const std::vector<int> perm = roster_abc::AbcOrder(items);
  std::vector<Pair> out(n);
  for (size_t i = 0; i < n; ++i) out[i] = pairs[perm[i]];
  return out;
}

}  // namespace wwe2k14::mywwe_abc
