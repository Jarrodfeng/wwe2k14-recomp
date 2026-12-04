// S112 ATTCORE (docs\research\s112\ATTCORE.md): the game side of an imported superstar's ATTIRES: the attire select offers as many attires as his card names.
//
// The game's list of a character's attires (sub_82924028, ids 100..499) asks the COS holder [0x836F2D9C] (misc01_Start.pac leaf 5) through four finders:
// sub_822CE670 (slot k's {label, unlock}), sub_822CE7B0 (the slot count), sub_822CE610 (is slot k there), sub_822CE570 (slot k's label). A character with no
// record there gets ONE entry (attire 0). The holder keeps at most 100 records inline and every load replaces it, so ours are not added to it: when a
// finder is asked about a seat whose occupant's card names more than one attire (importer::attires::GameCount, from the card's `attire_ring` lines), the
// finder is handed a small holder-shaped table of our own instead (importer::attires::CosTableBE: that one record, count 1 at +8800) and runs as it is.
// sub_822BF2C8 (the slot's unlock gate) goes through sub_822CE670, so our slots answer "open" (unlock -1). Labels: slot 0 the game's "Original Attire"
// (text 9), slot k his seat's own text 80000 + seat x 10 + k (importer::attires::SeatLabelId), answered by the text find (src\seats.h OnTextFind ->
// LabelFor) with his card's name for that row (S112 ATTIRENAME: the importer's RENAME), else "Attire k+1".
// A seat with no occupant, an occupant whose card names one attire, a finder asked about another table: the original runs untouched.
// The model of attire k is `000<seat>k2` (entrance `000<seat>k4`) in his file (the importer writes them, src\importer\library_attires.h).
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>

#include "importer/attire_card.h"
#include "seat_occ.h"
#include "seats_core.h"
#include "superstars.h"

REX_EXTERN(__imp__sub_822CE570);  // COS: slot k's label text id (r3 holder, r4 id, r5 slot)
REX_EXTERN(__imp__sub_822CE610);  // COS: slot k exists (r3 holder, r4 id, r5 slot)
REX_EXTERN(__imp__sub_822CE670);  // COS: slot k's 8-byte {label, unlock} address (r3 holder, r4 id, r5 slot)
REX_EXTERN(__imp__sub_822CE7B0);  // COS: the slot count (r3 holder, r4 id, r5 0) / the open slots (r5 != 0)

namespace wwe2k14::seat_attires {

constexpr uint32_t kCosHolder = 0x836F2D9C;  // the global word holding the COS table (sub_822CEB50 creates / fills it)

inline std::mutex g_mx;
inline std::map<std::string, int> g_count;               // card key -> the attires the game offers (> 1 only)
inline std::map<std::string, std::array<std::string, importer::attires::kCosSlots>> g_names;  // S112 ATTIRENAME: card key -> his slots' labels (same cards)
inline bool g_counted = false;
inline std::map<std::pair<int, int>, uint32_t> g_tables;  // (seat, count) -> our guest table (8804 bytes, never freed: a finder may hold it)
inline std::set<int> g_said;                              // seats logged once

// The attires a card offers, by key: read once from the roster's cards (residents and library characters; a guest a bind seats is one of the latter).
inline int CountOfKey(const std::string& key) {
  std::lock_guard lock(g_mx);
  if (!g_counted) {
    for (const auto* list : {&seats::g_roster.res, &seats::g_roster.lib})
      for (const seats::Resident& r : *list) {
        const int n = importer::attires::GameCount(r.card.extra);
        if (n > 1) g_count[r.card.key] = n, g_names[r.card.key] = importer::attires::NamesOf(r.card.extra);
      }
    g_counted = true;
  }
  const auto it = g_count.find(key);
  return it == g_count.end() ? 1 : it->second;
}

inline uint32_t TableFor(int seat, int count) {
  std::lock_guard lock(g_mx);
  uint32_t& t = g_tables[{seat, count}];
  if (!t) {
    const std::vector<uint8_t> bytes = importer::attires::CosTableBE(seat, count);
    t = REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(bytes.size()));
    if (t) std::memcpy(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(t), bytes.data(), bytes.size());
  }
  return t;
}

// S112 ATTIRENAME: the text of one of our label ids (importer::attires::SeatLabelId): the name the seat's occupant's card gives that row, else "Attire k+1";
// nullptr = not ours (another id, an empty seat, a slot his card does not offer). (g_names is filled once, under g_mx, and never changed: the pointer stays valid.)
inline const std::string* LabelFor(int64_t text_id) {
  int seat = 0, k = 0;
  if (!importer::attires::SeatSlotOf(text_id, seat, k)) return nullptr;
  const seats::Occupant* o = seats::OccOf(seat);
  if (!o || CountOfKey(o->key) <= k) return nullptr;
  std::lock_guard lock(g_mx);
  const auto it = g_names.find(o->key);
  return it == g_names.end() ? nullptr : &it->second[size_t(k)];
}

// A finder's entry: r3 = the game's holder and r4 = a seat whose occupant offers more than one attire -> r3 = our table for him.
inline void Redirect(PPCContext& ctx, uint8_t* base) {
  if (!superstars::g_active || !seats::g_roster.loaded) return;
  const uint32_t id = ctx.r4.u32;
  if (id < uint32_t(seats::kFirstId) || id > uint32_t(seats::kLastId)) return;
  const seats::Occupant* o = seats::OccOf(int(id));
  if (!o) return;
  const int n = CountOfKey(o->key);
  if (n <= 1) return;
  const uint8_t* h = rex::memory::GuestPtr(base, kCosHolder);
  const uint32_t holder = uint32_t(h[0]) << 24 | uint32_t(h[1]) << 16 | uint32_t(h[2]) << 8 | h[3];
  if (!holder || ctx.r3.u32 != holder) return;
  const uint32_t t = TableFor(int(id), n);
  if (!t) return;
  ctx.r3.u64 = t;
  bool first = false;
  {
    std::lock_guard lock(g_mx);
    first = g_said.insert(int(id)).second;
  }
  if (first) REXLOG_INFO("[wwe2k14][seats] attires: seat {} ({}) offers {} attires (his card's rows; the game's COS table has no record of him)", id, o->key, n);
}

}  // namespace wwe2k14::seat_attires

// (pre hooks: each runs the original after; nothing changes for an id the redirect does not take)
REX_HOOK_RAW(sub_822CE570) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE570(ctx, base);
}
REX_HOOK_RAW(sub_822CE610) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE610(ctx, base);
}
REX_HOOK_RAW(sub_822CE670) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE670(ctx, base);
}
REX_HOOK_RAW(sub_822CE7B0) {
  wwe2k14::seat_attires::Redirect(ctx, base);
  __imp__sub_822CE7B0(ctx, base);
}
