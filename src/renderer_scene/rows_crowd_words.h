// S112 CROWDCULL-REC (docs\research\s112\CROWDCULL.md section 5, lane 2): the scene record's version 3 crowd tables, and THE rule that turns them into the stands / card members.
// The crowd's stands members are carried as the game's own per-member words (8 bytes a member: the flag word and the group word of the drawn half, as the manager holds them), plus the
// member rows (12 floats a member: the world's VS constants c76-c78, a new set only when the game's record / scale words change: crowd_words.h EnsureSet), instead of one row per drawn member per frame. The game's classifier
// (sub_8250E110, our port src\nf\frustum_cull.h) stays where it is: the words ARE its decision, so this rule is integer tests only.
// Lane 3 (CROWDCULL-GPU) runs ForEachDrawn's rule in a compute pass; until then the CPU builds the same draw lists from the words (WordRuns, ForEachWordMember).
// Pure: our record tables only. Header-only (no build list changes).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "record_io.h"
#include "rows_crowd.h"

namespace rdr_scene {

// Section ids (the crowd's own neighbourhood: 40 / 41 are the run markers this replaces for the stands; 42-44 were lane C's unused reservation, docs\renderer\STAGE_LIGHTING.md).
inline constexpr uint32_t kSceneVersionWords = 3;     // a record that carries crowd words is written as version 3 (runs alone: 2; neither: 1, byte for byte as before)
inline constexpr uint32_t kScCrowdClassWords = 42;    // CrowdClassWords[]: one row per person type with members (counts[type] > 0), in type order. Version 3 only
inline constexpr uint32_t kScCrowdWordPool = 43;      // uint32[]: per row, count flag words then count group words (host order: the values the game's big-endian words hold)
inline constexpr uint32_t kScCrowdMemberSet = 44;     // CrowdSetRow[]: per row, count rows (member k of the type at set_first + k)
inline constexpr uint8_t kCrowdWordsLayout = 1;
inline constexpr uint32_t kNoWordAsset = 0xFFFFFFFFu;
inline constexpr uint32_t kWordsTypes = 20, kWordsGroups = 3, kWordsMaxPerType = 768, kWordsCardLayer = 3;
inline constexpr uint32_t kWordsBodyMask = 0xC0000000u;   // the block draw sub_82518340: a member with bit 0 or 1 set is not drawn (0x825184B0)
inline constexpr uint32_t kWordsCardMask = 0xA0000000u;   // the card loop sub_82512F70: bit 0 or 2 (0x82513010 / 0x82513014)

struct CrowdClassWords {
  uint8_t type = 0;                  // the person type 0..19
  uint8_t layout = kCrowdWordsLayout;
  uint16_t pad = 0;
  uint32_t count = 0;                // the type's member count (the manager's counts[type], 1..768)
  uint32_t gate = 0;                 // the card gate word [T + 0x1E00C + 4 type]: the card loop runs for the type when != 0 (0x82518778-98)
  uint32_t words_first = 0;          // into kScCrowdWordPool: flag words [words_first, + count), group words [words_first + count, + count)
  uint32_t set_first = 0;            // into kScCrowdMemberSet
  uint32_t at = 0;                   // the index in the expanded Objects[] where the stands / cards go (the same in every row)
  uint32_t asset[4] = {kNoWordAsset, kNoWordAsset, kNoWordAsset, kNoWordAsset};   // into kScAssets: the body of LOD group 0..2, the card; kNoWordAsset = no member of that bucket is drawn
  uint32_t bones_first[3] = {}, bones_count[3] = {};   // into kScBones: the (type, LOD group) palette; count 0 = the stored pose (a card takes LOD 0's)
  uint32_t set_id = 0;               // the member set's build id (a new id = new rows: what a GPU copy re-uploads)
};
static_assert(sizeof(CrowdClassWords) == 68, "CrowdClassWords is a flat POD table");
struct CrowdSetRow {
  float c[12];                       // the member's VS constants c76-c78 (CrowdMember::c's form: row r is column r of the world matrix)
};
static_assert(sizeof(CrowdSetRow) == 48, "CrowdSetRow is a flat POD table");

namespace crowd_words {

// One type's words, as the rule reads them.
struct TypeWords {
  uint32_t type = 0, count = 0, gate = 0;
  const uint32_t* fl = nullptr;
  const uint32_t* gr = nullptr;
};

// THE RULE (crowd_latch_reader.h ReadSnapshot's walk before S112, the game's two loops): visit(type, k, lod, card) for every member the game draws, in the walk's order:
// pass 1 the stands (type, group g 0..2, member k): drawn when !(fl & kWordsBodyMask) && gr == g (0x825184B0-0x825184C4); pass 2 the cards (type, member k), only for a type whose
// gate word is not 0: drawn when !(fl & card_mask). `rows(j)` gives the j-th type's TypeWords (types in ascending order). card_mask / all_gates exist for the planted twins only.
template <class Rows, class Visit>
inline void ForEachDrawn(size_t nrows, Rows&& rows, Visit&& visit, uint32_t card_mask = kWordsCardMask, bool all_gates = false) {
  for (size_t j = 0; j < nrows; ++j) {
    const TypeWords w = rows(j);
    for (uint32_t g = 0; g < kWordsGroups; ++g)
      for (uint32_t k = 0; k < w.count; ++k)
        if (!(w.fl[k] & kWordsBodyMask) && w.gr[k] == g) visit(w.type, k, g, false);
  }
  for (size_t j = 0; j < nrows; ++j) {
    const TypeWords w = rows(j);
    if (w.gate == 0 && !all_gates) continue;
    for (uint32_t k = 0; k < w.count; ++k)
      if (!(w.fl[k] & card_mask)) visit(w.type, k, 0u, true);
  }
}

// "" when the words tables can be expanded: known layout, ascending types below 20, counts 1..768, words and set rows inside their tables, the same `at` in every row, inside the
// objects; and every bucket a member is drawn in names an asset inside the table and a palette inside the bones.
inline std::string Problem(const SceneTables& t) {
  char b[200];
  const size_t set_n = t.crowd_set ? t.crowd_set->size() : 0;
  int last_type = -1;
  for (size_t i = 0; i < t.crowd_words.size(); ++i) {
    const CrowdClassWords& r = t.crowd_words[i];
    if (r.layout != kCrowdWordsLayout) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: layout %u", i, unsigned(r.layout)), b;
    if (r.type >= kWordsTypes || int(r.type) <= last_type) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: type %u (types ascend, below %u)", i, unsigned(r.type), kWordsTypes), b;
    last_type = r.type;
    if (r.count == 0 || r.count > kWordsMaxPerType) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: count %u", i, r.count), b;
    if (uint64_t(r.words_first) + 2ull * r.count > t.crowd_word_pool.size()) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: words %u+2x%u past the %zu pool words", i, r.words_first, r.count, t.crowd_word_pool.size()), b;
    if (uint64_t(r.set_first) + r.count > set_n) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: set rows %u+%u past the %zu member rows", i, r.set_first, r.count, set_n), b;
    if (r.at != t.crowd_words[0].at || r.at > t.objects.size()) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: insertion index %u (first row %u, %zu objects)", i, r.at, t.crowd_words[0].at, t.objects.size()), b;
    for (int l = 0; l < 3; ++l)
      if (r.bones_count[l] && uint64_t(r.bones_first[l]) + r.bones_count[l] > t.bones.size()) return std::snprintf(b, sizeof b, "CrowdClassWords %zu: LOD %d bones %u+%u past the %zu palette matrices", i, l, r.bones_first[l], r.bones_count[l], t.bones.size()), b;
  }
  std::string bad;
  size_t row_of[kWordsTypes] = {};
  for (size_t i = 0; i < t.crowd_words.size(); ++i) row_of[t.crowd_words[i].type] = i;
  ForEachDrawn(t.crowd_words.size(), [&](size_t j) {
    const CrowdClassWords& r = t.crowd_words[j];
    return TypeWords{r.type, r.count, r.gate, t.crowd_word_pool.data() + r.words_first, t.crowd_word_pool.data() + r.words_first + r.count};
  }, [&](uint32_t type, uint32_t, uint32_t lod, bool card) {
    const CrowdClassWords& r = t.crowd_words[row_of[type]];
    if (bad.empty() && r.asset[card ? 3 : lod] >= t.assets.size()) {
      std::snprintf(b, sizeof b, "CrowdClassWords type %u: a drawn %s member names asset %u, but there are %zu assets", type, card ? "card" : "body", r.asset[card ? 3 : lod], t.assets.size());
      bad = b;
    }
  });
  return bad;
}

// Every drawn member of the words tables, in the walk's order: f(row, k, lod (0..2, or kWordsCardLayer for a card), card, c12). The tables must pass Problem.
template <class F>
inline void ForEachWordMember(const SceneTables& t, F&& f) {
  if (t.crowd_words.empty() || !t.crowd_set) return;
  const std::vector<CrowdSetRow>& set = *t.crowd_set;
  size_t at_row = 0;   // the rows are in type order and the visit is type-major in each pass: find the row by a forward scan, restarted per pass
  ForEachDrawn(t.crowd_words.size(), [&](size_t j) {
    const CrowdClassWords& r = t.crowd_words[j];
    return TypeWords{r.type, r.count, r.gate, t.crowd_word_pool.data() + r.words_first, t.crowd_word_pool.data() + r.words_first + r.count};
  }, [&](uint32_t type, uint32_t k, uint32_t lod, bool card) {
    if (at_row >= t.crowd_words.size() || t.crowd_words[at_row].type > type) at_row = 0;
    while (t.crowd_words[at_row].type != type) ++at_row;
    const CrowdClassWords& r = t.crowd_words[at_row];
    f(r, k, card ? kWordsCardLayer : lod, card, set[size_t(r.set_first) + k].c);
  });
}

// The CPU draw lists: the run markers EmitRuns would have written for the same members (a run per (kind, type, layer) in the walk's order, index = k), then the table's own runs (the floor
// seats) with their member indices moved behind. The result passes CrowdRunsProblemOf when the tables pass Problem and CrowdRunsProblem.
inline void MergedRuns(const SceneTables& t, std::vector<CrowdRun>& runs, std::vector<CrowdMember>& members) {
  runs.clear(), members.clear();
  members.reserve(t.crowd_members.size() + 1024);
  ForEachWordMember(t, [&](const CrowdClassWords& r, uint32_t k, uint32_t layer, bool card, const float* c) {
    const uint8_t kind = card ? uint8_t(kRunCard) : uint8_t(kRunBlock);
    if (runs.empty() || runs.back().kind != kind || runs.back().block != r.type || runs.back().layer != layer) {
      CrowdRun run;
      run.at = r.at;
      run.first_member = uint32_t(members.size());
      run.count = 0;
      run.asset = r.asset[card ? 3 : layer];
      const uint32_t pl = card ? 0u : layer;
      if (r.bones_count[pl]) run.skinned = 1, run.bones_first = r.bones_first[pl], run.bones_count = r.bones_count[pl];
      run.kind = kind, run.block = r.type, run.layer = uint8_t(layer);
      runs.push_back(run);
    }
    ++runs.back().count;
    CrowdMember m;
    for (int q = 0; q < 12; ++q) m.c[q] = c[q];
    m.index = k;
    members.push_back(m);
  });
  const uint32_t shift = uint32_t(members.size());
  for (CrowdRun r : t.crowd_runs) r.first_member += shift, runs.push_back(r);
  members.insert(members.end(), t.crowd_members.begin(), t.crowd_members.end());
}

}  // namespace crowd_words
}  // namespace rdr_scene
