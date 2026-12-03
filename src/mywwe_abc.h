// S112 ABCMYWWE (docs\research\s112\ABCMYWWE.md): the MY WWE EDIT SUPERSTARS tab list in the same alphabetical order as the select screen's tabs. The
// owner's decision: 2026-12-03 21:5x ("everywhere we have the roster visible"). Same switch as the select lists: --wwe2k14_roster_abc (roster_abc::AbcOn()).
//
// Hook: sub_82B32B38, the page's list build (vtable 0x820648F0 page; called by sub_82B32F30 when the page opens and by sub_82B33360 when LB / RB change
// the category). It fills the page's 500 (id, category) pairs at page + 8 (count at page + 4008) from the roster order table, then orders them by the
// roster row's rank (an exchange sort on row +2) and puts the cursor (page + 4012) and the scroll (page + 4016) at 0. AFTER the original returns, the pairs
// whose id moves (roster_abc_core.h Moves()) are put in alphabetical order inside the positions they hold; an id and its category move together. Nothing
// else on the page indexes the pairs across a build: the opening page finds the cursor again BY ID (sub_82B32F30 +0x60..+0xA8, the remembered id at
// [0x83929590] + 144288), the category change keeps the cursor at 0 and remembers the id now there. NO roster row and nothing outside the page's pairs is
// written (UI memory, never the save): off = the stock rank order at the next build. The pure half is src\mywwe_abc_core.h
// (unit: tools\mywwe_abc\mywwe_abc_unit.cpp).
// Logs: one `[abc] my wwe list` line when a build's resulting order differs from the previous build's; nothing per frame.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <cstdint>
#include <string>
#include <vector>

#include "guest_call.h"
#include "letter_jump.h"  // NameOf (the one name getter), kTextManagerPtr
#include "mywwe_abc_core.h"
#include "roster_abc.h"   // AbcOn (the one switch)
#include "seats.h"

REX_EXTERN(__imp__sub_82B32B38);

namespace wwe2k14::mywwe_abc {

constexpr uint32_t kPairsAt = 8;     // page + 8 + 8 i: the id; + 12 + 8 i: the category
constexpr uint32_t kCountAt = 4008;  // page + 4008: the count (500 pairs end exactly here)
constexpr uint32_t kMaxCount = 500;

inline std::vector<uint32_t> g_last_order;  // the ids of the previous build, in the order they were left (the log only)

// Reorders the pairs of the page at `page` (= the r3 sub_82B32B38 was called with). true = the words were rewritten.
inline bool Reorder(PPCContext& ctx, uint8_t* base, uint32_t page) {
  if (!seats::Plausible(page) || !seats::Readable(page + kCountAt, 4)) return false;
  const uint32_t count = seats::U32(base, page + kCountAt);
  if (count < 2 || count > kMaxCount) return false;
  if (!seats::Readable(page + kPairsAt, 8 * count)) return false;
  if (!seats::Readable(letter_jump::kTextManagerPtr, 4)) return false;
  const uint32_t mgr = seats::U32(base, letter_jump::kTextManagerPtr);
  if (!seats::Plausible(mgr)) return false;

  scene_director::Caller call(ctx, base);
  std::vector<Pair> pairs(count);
  std::vector<std::string> names(count);
  for (uint32_t i = 0; i < count; ++i) {
    pairs[i].id = seats::U32(base, page + kPairsAt + 8 * i);
    pairs[i].cat = seats::U32(base, page + kPairsAt + 8 * i + 4);
    if (pairs[i].id < kMaxCount) names[i] = letter_jump::NameOf(base, call, pairs[i].id, mgr);  // >= 500: no character id, keeps its place
  }
  const std::vector<Pair> out = AbcPairs(pairs, names);
  bool changed = false;
  std::vector<uint32_t> now(count);
  for (uint32_t i = 0; i < count; ++i) {
    now[i] = out[i].id;
    if (out[i].id != pairs[i].id || out[i].cat != pairs[i].cat) changed = true;
  }
  if (changed) {
    for (uint32_t i = 0; i < count; ++i) {  // id AND category together
      seats::PutBe32(seats::P(base, page + kPairsAt + 8 * i), out[i].id);
      seats::PutBe32(seats::P(base, page + kPairsAt + 8 * i + 4), out[i].cat);
    }
  }
  if (now != g_last_order) {
    std::string first;
    uint32_t shown = 0;
    for (uint32_t i = 0; i < count && shown < 3; ++i) {
      for (uint32_t j = 0; j < count; ++j) {  // the name read for this id (the log only)
        if (pairs[j].id != out[i].id) continue;
        if (!names[j].empty()) {
          first += (shown ? ", '" : "'") + names[j] + "'";
          ++shown;
        }
        break;
      }
    }
    REXLOG_INFO("[wwe2k14][abc] my wwe list built: {} rows, {}; first {}", count, changed ? "reordered" : "already in order", first);
    g_last_order = now;
  }
  return changed;
}

}  // namespace wwe2k14::mywwe_abc

// ---------------------------------------------------------------------------------------------------------------- the hook
REX_HOOK_RAW(sub_82B32B38) {
  const uint32_t page = ctx.r3.u32;
  __imp__sub_82B32B38(ctx, base);
  if (wwe2k14::roster_abc::AbcOn()) wwe2k14::mywwe_abc::Reorder(ctx, base, page);  // Caller restores ctx after every guest call: r3 / f1 as returned
}
