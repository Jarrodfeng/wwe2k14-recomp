// S112 CROWDCULL-REC (docs\research\s112\CROWDCULL.md section 5, lane 2): the crowd latch's words and member set. Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// PURE: no game, SDK or renderer includes. `Mem` as crowd_latch_reader.h (u32, f32, words, fail).
//
// What the latch hands over for the stands and the cards (instead of one MemberObs per drawn member per frame):
//   * ClassWords: per type, the drawn half's flag and group words (n each, as the manager holds them; mem.words gives the host value of the big-endian word), the count and the card
//     gate word. 8 bytes a member, read with one words() call per array.
//   * MemberSet: the member rows (mgr::MemberConstants per member: the 12 VS constants) and the game's words they were made from (4 record words + 1 scale word a member), shared (a
//     shared_ptr) by every frame, record and reader of it. The source words are read at every latch and ARE the key: the set is rebuilt only when one of them (or a pointer or a count)
//     changes. A pointer / count key alone is not enough: the pointers are image words that never change (crowd_table_static_init sub_834C59D8), and the game rewrites a member's
//     record word +12 (its yaw) after the build: a face request (sub_8250CE70 stores the point at [node+560] and 1 at [node+576]; callers sub_82312540 / sub_8233CDE8, entrances and
//     story scenes) makes the node's slot-10 update sub_82513780 re-aim every member whose flag word has neither top bit (store +E4), with the pointers and counts unchanged. The
//     cache is also dropped on an arena change or a Reset (Contributor::SetArena / Reset). The two halves share one set (crowd.md Q7 bullet 3).
// The rule that picks the drawn members from the words is rows_crowd_words.h crowd_words::ForEachDrawn (one copy, used here, by the record's readers and, as a shader, by lane 3).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "crowd_mgr_reader.h"
#include "../renderer_scene/rows_crowd_words.h"

namespace rdr_scene::live::crowd::words {

inline constexpr uint32_t kTypes = mgr::kTypes;
static_assert(kTypes == kWordsTypes && mgr::kGroups == kWordsGroups && mgr::kMaxPerType == kWordsMaxPerType, "the words rule and the manager reader name the same table");

// The drawn half's words (latch r's read). valid = read whole this frame.
struct ClassWords {
  bool valid = false;
  uint32_t counts[kTypes] = {}, gate[kTypes] = {}, first[kTypes] = {};   // first: into fl / gr (type-major)
  std::vector<uint32_t> fl, gr;
  int plant = 0;   // test only (RDR_CROWD_SNAP_PLANTS builds set it from crowd_latch_reader.h g_latch_plant): 2 the card loop takes the block draw's mask; 4 the card gate is ignored
  void Clear() {
    valid = false, plant = 0;
    fl.clear(), gr.clear();
    for (uint32_t i = 0; i < kTypes; ++i) counts[i] = gate[i] = first[i] = 0;
  }
  uint32_t Members() const { return uint32_t(fl.size()); }
};

// The rows of one set of source words.
struct MemberSet {
  uint32_t recs = 0, counts_ptr = 0, scales = 0;     // the key, with counts and the source words
  uint32_t counts[kTypes] = {}, first[kTypes] = {};  // first: into rows (type-major, member k of type i at first[i] + k)
  std::vector<uint32_t> src_rec, src_scale;          // the key: the record words (4 a member, at 4 first[i] + 4 k) and the scale words (at first[i] + k) the rows were made from
  std::shared_ptr<const std::vector<CrowdSetRow>> rows;
  std::vector<uint32_t> nonfinite;                   // the rows (first[i] + k) with a non-finite constant, ascending (judged once, at the build; the verdict tests only drawn ones)
  uint32_t id = 0;
};
using SetPtr = std::shared_ptr<const MemberSet>;

// The contributor's kept set (one per Contributor). Used under the contributor's mutex (the latch and SetArena / Reset); the entry read (scope 2) never reads the stands.
struct MemberSetCache {
  SetPtr set;
  uint32_t next_id = 1;
  void Drop() { set.reset(); }
};

// The type rows of a snapshot's words for the rule.
inline size_t RowCount(const ClassWords& w, uint32_t* types) {
  size_t n = 0;
  for (uint32_t i = 0; i < kTypes; ++i)
    if (w.counts[i]) types[n++] = i;
  return n;
}
template <class Visit>
inline void ForEachDrawn(const ClassWords& w, Visit&& visit) {
  if (!w.valid) return;
  uint32_t types[kTypes];
  const size_t n = RowCount(w, types);
  uint32_t mask = kWordsCardMask;
  bool all_gates = false;
#ifdef RDR_CROWD_SNAP_PLANTS
  if (w.plant == 2) mask = kWordsBodyMask;   // planted: the block draw's mask on the cards
  if (w.plant == 4) all_gates = true;        // planted: the card gate is ignored
#endif
  crowd_words::ForEachDrawn(n, [&](size_t j) {
    const uint32_t i = types[j];
    return crowd_words::TypeWords{i, w.counts[i], w.gate[i], w.fl.data() + w.first[i], w.gr.data() + w.first[i]};
  }, visit, mask, all_gates);
}

// The words of the table entry `e` (kTable + ring * kRingStride) for the counts already read and the gate words. False = a count above 768 (the reader's TooMany).
template <class M>
inline bool ReadClassWords(const M& mem, uint32_t e, const uint32_t counts[kTypes], const uint32_t gate[kTypes], ClassWords& out) {
  out.Clear();
  uint32_t total = 0;
  for (uint32_t i = 0; i < kTypes; ++i) {
    const int32_t n = int32_t(counts[i]);
    if (n <= 0) continue;
    if (n > int32_t(mgr::kMaxPerType)) return false;
    out.counts[i] = uint32_t(n), out.gate[i] = gate[i], out.first[i] = total;
    total += uint32_t(n);
  }
  out.fl.resize(total), out.gr.resize(total);
  for (uint32_t i = 0; i < kTypes; ++i) {
    if (!out.counts[i]) continue;
    mem.words(e + mgr::kFlagsOff + mgr::kFlagTypeStride * i, out.counts[i], out.fl.data() + out.first[i]);
    mem.words(e + mgr::kGroupOff + mgr::kFlagTypeStride * i, out.counts[i], out.gr.data() + out.first[i]);
  }
  out.valid = true;
  return true;
}

// The member set for these pointers, counts and the source words read now (every member's 4 record words and scale word, one words() call per array and type, as the pre-S112 latch
// read them each frame): the cache's when all of them match, else built now (every member of every type: scale * Ry(angle), row 3 = x y z, exactly as the pre-S112 latch made each
// drawn member's constants) and kept. cache null = built every call (tools).
template <class M, class SinCos>
inline SetPtr EnsureSet(const M& mem, uint32_t recs, uint32_t counts_ptr, uint32_t scales, const ClassWords& w, SinCos sincos, MemberSetCache* cache) {
  static thread_local std::vector<uint32_t> rc, sc;
  const size_t total = w.Members();
  rc.assign(total * 4, 0u), sc.assign(total, 0u);
  for (uint32_t i = 0; i < kTypes; ++i) {
    const uint32_t n = w.counts[i];
    if (!n) continue;
    mem.words(scales + mgr::kFlagTypeStride * i, n, sc.data() + w.first[i]);
    mem.words(recs + mgr::kTypeStride * i, n * 4, rc.data() + size_t(w.first[i]) * 4);
  }
  if (mem.fail) return nullptr;   // a refused read: no set (the caller declines Unreadable; nothing kept)
  if (cache && cache->set) {
    const MemberSet& s = *cache->set;
    bool same = s.recs == recs && s.counts_ptr == counts_ptr && s.scales == scales;
    for (uint32_t i = 0; same && i < kTypes; ++i) same = s.counts[i] == w.counts[i] && s.first[i] == w.first[i];
    if (same && s.src_rec == rc && s.src_scale == sc) return cache->set;
  }
  auto set = std::make_shared<MemberSet>();
  set->recs = recs, set->counts_ptr = counts_ptr, set->scales = scales;
  auto rows = std::make_shared<std::vector<CrowdSetRow>>();
  rows->resize(total);
  for (uint32_t i = 0; i < kTypes; ++i) {
    const uint32_t n = w.counts[i];
    set->counts[i] = n, set->first[i] = w.first[i];
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t row = w.first[i] + k;
      float scale;
      std::memcpy(&scale, &sc[row], 4);
      CrowdSetRow& r = (*rows)[row];
      mgr::MemberConstants(&rc[size_t(row) * 4], scale, sincos, r.c);
      bool finite = true;
      for (float v : r.c) finite = finite && std::isfinite(v);
      if (!finite) set->nonfinite.push_back(row);
    }
  }
  set->src_rec = rc, set->src_scale = sc;
  set->rows = std::move(rows);
  if (cache) set->id = cache->next_id++, cache->set = set;
  return set;
}

// The CPU list: the drawn members as MemberObs (block, lod, index, card, c), in the walk's order, put IN FRONT of `out` (the latch's stands and cards came before the floor seats).
// For the paths that still want one entry per member (the plain and cached record paths, the walked-frame compare). Member: crowd_contrib.h MemberObs.
template <class Member>
inline void PrependMembers(const ClassWords& w, const MemberSet* set, std::vector<Member>& out, uint32_t card_layer) {
  if (!w.valid || !set || !set->rows) return;
  std::vector<Member> front;
  front.reserve(w.Members() + out.size());
  const std::vector<CrowdSetRow>& rows = *set->rows;
  ForEachDrawn(w, [&](uint32_t type, uint32_t k, uint32_t lod, bool card) {
    Member o;
    o.block = type, o.lod = card ? card_layer : lod, o.index = k, o.card = card;
    std::memcpy(o.c, rows[set->first[type] + k].c, sizeof o.c);
    front.push_back(o);
  });
  front.insert(front.end(), out.begin(), out.end());
  out.swap(front);
}

// What the snapshot verdict needs of the words (crowd_snapshot_core.h ExtraMembers): how many members draw, a DRAWN member's non-finite row (the pre-S112 verdict tested the drawn
// members' constants only), a drawn (type, LOD) with no palette.
template <class Palettes>
inline void Judge(const ClassWords& w, const MemberSet* set, const Palettes& palettes, uint32_t& drawn, bool& bad_world, bool& no_palette) {
  drawn = 0, bad_world = false, no_palette = false;
  if (!w.valid) return;
  ForEachDrawn(w, [&](uint32_t type, uint32_t, uint32_t lod, bool card) {
    ++drawn;
    const size_t slot = size_t(card ? 0u : lod) * kTypes + type;
    if (slot >= palettes.size() || palettes[slot].empty()) no_palette = true;
  });
  if (!drawn) return;
  if (!set || !set->rows) {
    bad_world = true;
    return;
  }
  if (set->nonfinite.empty()) return;
  ForEachDrawn(w, [&](uint32_t type, uint32_t k, uint32_t, bool) {
    if (std::binary_search(set->nonfinite.begin(), set->nonfinite.end(), set->first[type] + k)) bad_world = true;
  });
}

// The record's version 3 tables for the words (EmitRuns): one CrowdClassWords per type with members, the words copied as they are, the set shared (no copy). `asset(card, type, lod)` and
// `palette(type, lod, first, count)` are EmitRuns' own makers, called for each bucket on its FIRST drawn member in the walk's order (the order EmitRuns called them per run, so the assets and
// palettes land in the same table order). Returns the members drawn; `no_palette` += the drawn members whose (type, LOD) has no palette; used[type] = a member of the type is drawn.
template <class Asset, class Palette>
inline uint32_t AppendRecord(SceneTables& t, const ClassWords& w, const SetPtr& set, uint32_t at, Asset&& asset, Palette&& palette, uint32_t& no_palette, bool* used) {
  if (!w.valid || !set || !set->rows || w.Members() == 0) return 0;
  const size_t row0 = t.crowd_words.size();
  uint32_t row_of[kTypes];
  for (uint32_t i = 0; i < kTypes; ++i) {
    row_of[i] = 0xFFFFFFFFu;
    if (!w.counts[i]) continue;
    CrowdClassWords r;
    r.type = uint8_t(i), r.count = w.counts[i], r.gate = w.gate[i];
    r.words_first = uint32_t(t.crowd_word_pool.size());
    r.set_first = set->first[i];
    r.at = at;
    r.set_id = set->id;
    t.crowd_word_pool.insert(t.crowd_word_pool.end(), w.fl.begin() + w.first[i], w.fl.begin() + w.first[i] + w.counts[i]);
    t.crowd_word_pool.insert(t.crowd_word_pool.end(), w.gr.begin() + w.first[i], w.gr.begin() + w.first[i] + w.counts[i]);
    row_of[i] = uint32_t(t.crowd_words.size());
    t.crowd_words.push_back(r);
  }
  uint32_t drawn = 0;
  bool pal_ok[kTypes][4] = {};
  ForEachDrawn(w, [&](uint32_t type, uint32_t, uint32_t lod, bool card) {
    CrowdClassWords& r = t.crowd_words[row_of[type]];
    const uint32_t b = card ? 3u : lod;
    if (r.asset[b] == kNoWordAsset) {
      r.asset[b] = asset(card, type, card ? 0u : lod);
      uint32_t first = 0, count = 0;
      pal_ok[type][b] = palette(type, card ? 0u : lod, first, count);
      const uint32_t pl = card ? 0u : lod;
      if (pal_ok[type][b] && r.bones_count[pl] == 0) r.bones_first[pl] = first, r.bones_count[pl] = count;
    }
    if (!pal_ok[type][b]) ++no_palette;
    used[type] = true;
    ++drawn;
  });
  if (t.crowd_words.size() > row0) t.crowd_set = set->rows;
  return drawn;
}

}  // namespace rdr_scene::live::crowd::words
