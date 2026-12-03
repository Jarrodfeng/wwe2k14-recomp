// S110 DLCRANK (docs\research\s110\DLCRANK.md), widened by S112 ABCTABS (docs\research\s112\ABCTABS.md): EVERY list tab of the SELECT SUPERSTAR screen
// (DIVAS, CUSTOM, DOWNLOADED, MANAGERS) and the list-only select screens in ONE alphabetical order. The roster GRID (tab 0) is not a list: its cells come
// from the game's layout file by id (sub_8293A180 / sub_8293A1F8), so its picture does not change. The owner's decisions: 2026-11-24 01:00 (the DOWNLOADED
// tab) and 2026-12-03 21:5x (every tab). Additive and toggled: --wwe2k14_roster_abc (default ON), read through AbcOn().
//
// Hook: sub_82924E00, the derive step every select-list build calls right after its rank sort (r4 = the six lists; its 4 call sites are in
// sub_82927390 / sub_82927550 / sub_82927728). Before the original runs, list 4 (r4 + 16016: count u32, ids at +4 + 4 i, flag words at +2004 + 4 i) has
// every character entry with a name (roster_abc_core.h Moves(): an id below 500 without bit 31: the created superstars, the stock, DLC and imported rows)
// put in alphabetical order inside the positions they already hold; the id word and the flag word of an entry move together. The original then copies
// list 4 into lists 0 / 1 / 2 and re-sorts list 3, and every tab is list 4 walked through its filter (sub_828584F0), so every tab inherits the order; the
// letter jump and the strip (src\letter_jump.h) walk the same list in list order and follow it unchanged. NO roster row is written and nothing outside
// list 4 (UI memory, never the save): off = the stock order at the next list build. The pure half (which entries move, the permutation) is
// src\roster_abc_core.h (unit: tools\roster_abc\roster_abc_unit.cpp).
// Logs: one line at boot (on / off), one `[abc]` line when a build's resulting order differs from the previous build's; nothing per frame.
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
#include "roster_abc_core.h"
#include "seats.h"

REXCVAR_DECLARE(bool, wwe2k14_roster_abc);

REX_EXTERN(__imp__sub_82924E00);

namespace wwe2k14::roster_abc {

constexpr uint32_t kList4 = 16016;      // r4 + 16016: list 4 (count, then the ids at +4, the flag words at +2004)
constexpr uint32_t kFlagsAt = 2004;     // the flag word of entry i: list + 2004 + 4 i
constexpr uint32_t kMaxCount = 500;

inline bool AbcOn() { return REXCVAR_GET(wwe2k14_roster_abc); }

inline std::vector<uint32_t> g_last_order;  // the moving ids of the previous build, in the order they were left (the log only)

// Reorders list 4 at `lists` (= r4). true = the words were rewritten.
inline bool Reorder(PPCContext& ctx, uint8_t* base, uint32_t lists) {
  if (!seats::Plausible(lists)) return false;
  const uint32_t L = lists + kList4;
  if (!seats::Readable(L, 4)) return false;
  const uint32_t count = seats::U32(base, L);
  if (count < 1 || count > kMaxCount) return false;
  if (!seats::Readable(L, kFlagsAt + 4 * count)) return false;
  uint32_t mgr = 0;
  if (!seats::Readable(letter_jump::kTextManagerPtr, 4)) return false;
  mgr = seats::U32(base, letter_jump::kTextManagerPtr);
  if (!seats::Plausible(mgr)) return false;

  scene_director::Caller call(ctx, base);
  std::vector<uint32_t> ids(count), flags(count);
  std::vector<AbcItem> items(count);
  uint32_t moving = 0;
  for (uint32_t i = 0; i < count; ++i) {
    ids[i] = seats::U32(base, L + 4 + 4 * i);
    flags[i] = seats::U32(base, L + kFlagsAt + 4 * i);
    const uint32_t id = ids[i];
    if ((id & 0x80000000u) || id >= kMaxCount) continue;  // a pool index / no character id: keeps its place, no name read (Moves())
    items[i].name = letter_jump::NameOf(base, call, id, mgr);  // the letter jump's own getter: the order and the strip's letters read one string
    items[i].moves = Moves(id, items[i].name);
    if (items[i].moves) ++moving;
  }
  if (moving < 2) return false;

  const std::vector<int> perm = AbcOrder(items);
  std::vector<uint32_t> now;  // the moving ids as the list now reads
  for (uint32_t i = 0; i < count; ++i)
    if (items[i].moves) now.push_back(ids[perm[i]]);
  const bool identity = IsIdentity(perm);
  if (!identity) {
    for (uint32_t i = 0; i < count; ++i) {  // id AND flag words together
      seats::PutBe32(seats::P(base, L + 4 + 4 * i), ids[perm[i]]);
      seats::PutBe32(seats::P(base, L + kFlagsAt + 4 * i), flags[perm[i]]);
    }
  }
  if (now != g_last_order) {
    uint32_t moved = 0;
    std::string first;
    int shown = 0;
    for (uint32_t i = 0; i < count; ++i) {
      if (perm[i] != int(i)) ++moved;
      if (items[i].moves && shown < 3) {
        first += (shown ? ", '" : "'") + items[perm[i]].name + "'";
        ++shown;
      }
    }
    REXLOG_INFO("[wwe2k14][abc] list built: {} named rows, {} moved; first {}", moving, moved, first);
    g_last_order = now;
  }
  return !identity;
}

inline void Install() {
  REXLOG_INFO("[wwe2k14][abc] select lists alphabetical (every tab): {} (--wwe2k14_roster_abc)", AbcOn() ? "on" : "off");
}

}  // namespace wwe2k14::roster_abc

// ---------------------------------------------------------------------------------------------------------------- the hook
REX_HOOK_RAW(sub_82924E00) {
  if (wwe2k14::roster_abc::AbcOn()) wwe2k14::roster_abc::Reorder(ctx, base, ctx.r4.u32);
  __imp__sub_82924E00(ctx, base);
}
