// S112 CROWDCULL-REC: the offline proof of the crowd words (0 game runs). Built and run by tools\crowd\crowd_words_check.py.
//   1. The CPU lists from the words (src\scene_live\crowd_words.h: ReadClassWords + EnsureSet + PrependMembers, the rule rows_crowd_words.h crowd_words::ForEachDrawn) equal, member for
//      member (type, LOD, index, card, the 12 constants bit for bit), the list the pre-S112 latch made with mgr::MemberConstants per drawn member (OldList below: that loop, verbatim), on a
//      forged crowd with EVERY flag combination (the top three flag bits x group words 0..4 and 0xFFFFFFFF x gate 0 / 1), a full type (768), a one-member type and empty types.
//   2. Record version 3: the words written into a table (AppendRecord), SerializeRecord (version 3, sections 42-44), ParseRecord: the parsed objects equal ExpandCrowdRuns of the table, object
//      for object, and their ids / worlds / assets are the old list's in its order; floor runs written after the words keep their place. Bad words are refused (a set row short, an asset past).
//   3. Planted twin (--plant flip): one flag word bit flipped in the words the new path reads (the old list reads the true word): check 1 must FAIL.
// Usage: crowd_words_test [--plant flip]      Exit 0 = every check passed, 1 = a failure.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../src/renderer_scene/record_io.h"
#include "../../src/renderer_scene/record_all.h"
#include "../../src/renderer_scene/rows_crowd_words.h"
#include "../../src/scene_live/crowd_contrib.h"
#include "../../src/scene_live/crowd_words.h"

using namespace rdr_scene;
namespace crowd = rdr_scene::live::crowd;
namespace mgr = rdr_scene::live::crowd::mgr;

static int g_pass = 0, g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = {}) {
  if (ok) ++g_pass, std::printf("PASS %s\n", what);
  else ++g_fail, std::printf("FAIL %s%s%s\n", what, detail.empty() ? "" : ": ", detail.c_str());
}

// Forged guest memory (crowd_latch_reader.h's Mem: u32, f32, words, fail).
struct Forge {
  std::unordered_map<uint32_t, uint32_t> m;
  bool fail = false;
  uint32_t u32(uint32_t a) const { auto it = m.find(a); return it == m.end() ? 0u : it->second; }
  float f32(uint32_t a) const { const uint32_t w = u32(a); float f; std::memcpy(&f, &w, 4); return f; }
  void words(uint32_t a, uint32_t n, uint32_t* d) const { for (uint32_t i = 0; i < n; ++i) d[i] = u32(a + 4 * i); }
  void U(uint32_t a, uint32_t v) { m[a] = v; }
  void F(uint32_t a, float f) { uint32_t w; std::memcpy(&w, &f, 4); m[a] = w; }
};

constexpr uint32_t kCounts = 0x40000000u, kRecs = 0x41000000u, kScales = 0x42000000u;
constexpr uint32_t kE = mgr::kTable;   // ring 0
constexpr uint32_t kGateOff = 0x1E00Cu;   // crowd_latch_reader.h kCardGateOff

struct Crowd {
  Forge mem;
  uint32_t counts[mgr::kTypes] = {}, gate[mgr::kTypes] = {};
};

// Every flag combination: member k of type i takes the top-three-bit pattern (k + i) % 8 (plus low noise bits the rule ignores), the group word from {0, 1, 2, 3, 4, 0xFFFFFFFF}.
static Crowd MakeCrowd() {
  Crowd c;
  const uint32_t n[mgr::kTypes] = {40, 0, 768, 1, 0, 100, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 77};
  const uint32_t gates[mgr::kTypes] = {1, 0, 1, 1, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  const uint32_t groups[6] = {0, 1, 2, 3, 4, 0xFFFFFFFFu};
  uint32_t seed = 12345;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return seed; };
  for (uint32_t i = 0; i < mgr::kTypes; ++i) {
    c.counts[i] = n[i], c.gate[i] = gates[i];
    c.mem.U(kCounts + 4 * i, n[i]);
    c.mem.U(kE + kGateOff + 4 * i, gates[i]);
    for (uint32_t k = 0; k < n[i]; ++k) {
      const uint32_t combo = (k + i) % 8, grp = groups[(k / 8 + i) % 6];
      c.mem.U(kE + mgr::kFlagsOff + mgr::kFlagTypeStride * i + 4 * k, (combo << 29) | (rnd() & 0x00FF00FFu));
      c.mem.U(kE + mgr::kGroupOff + mgr::kFlagTypeStride * i + 4 * k, grp);
      const uint32_t r = kRecs + mgr::kTypeStride * i + mgr::kRecStride * k;
      c.mem.F(r + 0, float(int(rnd() % 20000) - 10000) * 0.37f);
      c.mem.F(r + 4, float(int(rnd() % 3000)) * 0.11f);
      c.mem.F(r + 8, float(int(rnd() % 20000) - 10000) * 0.29f);
      c.mem.U(r + 12, rnd());   // the angle word
      c.mem.F(kScales + mgr::kFlagTypeStride * i + 4 * k, 0.8f + float(rnd() % 400) / 1000.f);
    }
  }
  return c;
}

// The pre-S112 latch's list (crowd_latch_reader.h ReadSnapshot before S112, the two passes, verbatim but for the memory type and the sine): one MemberConstants per drawn member.
template <class M, class SinCos>
static std::vector<crowd::MemberObs> OldList(const M& mem, uint32_t e, uint32_t recs, uint32_t scales, const uint32_t counts[], const uint32_t gate[], SinCos sincos) {
  std::vector<crowd::MemberObs> out;
  static uint32_t fl[mgr::kMaxPerType], gr[mgr::kMaxPerType], sc[mgr::kMaxPerType], rc[mgr::kMaxPerType * 4];
  for (int pass_no = 0; pass_no < 2; ++pass_no) {
    for (uint32_t i = 0; i < mgr::kTypes; ++i) {
      const int32_t n = int32_t(counts[i]);
      if (n <= 0) continue;
      if (pass_no == 1 && gate[i] == 0) continue;
      mem.words(e + mgr::kFlagsOff + mgr::kFlagTypeStride * i, uint32_t(n), fl);
      if (pass_no == 0) mem.words(e + mgr::kGroupOff + mgr::kFlagTypeStride * i, uint32_t(n), gr);
      mem.words(scales + mgr::kFlagTypeStride * i, uint32_t(n), sc);
      mem.words(recs + mgr::kTypeStride * i, uint32_t(n) * 4, rc);
      auto emit = [&](uint32_t k, uint32_t group, bool card) {
        crowd::MemberObs o;
        o.block = i, o.lod = card ? crowd::kCardLayer : group, o.index = k, o.card = card;
        float scale;
        std::memcpy(&scale, &sc[k], 4);
        mgr::MemberConstants(&rc[k * 4], scale, sincos, o.c);
        out.push_back(o);
      };
      if (pass_no == 0) {
        for (uint32_t g = 0; g < mgr::kGroups; ++g)
          for (uint32_t k = 0; k < uint32_t(n); ++k)
            if (!(fl[k] & 0xC0000000u) && gr[k] == g) emit(k, g, false);
      } else {
        for (uint32_t k = 0; k < uint32_t(n); ++k)
          if (!(fl[k] & 0xA0000000u)) emit(k, 0, true);
      }
    }
  }
  return out;
}

static std::string FirstDiff(const std::vector<crowd::MemberObs>& a, const std::vector<crowd::MemberObs>& b) {
  char t[200];
  if (a.size() != b.size()) return std::snprintf(t, sizeof t, "%zu members, the old list %zu", a.size(), b.size()), t;
  for (size_t j = 0; j < a.size(); ++j) {
    const auto& x = a[j];
    const auto& y = b[j];
    if (x.block != y.block || x.lod != y.lod || x.index != y.index || x.card != y.card || x.floor != y.floor || std::memcmp(x.c, y.c, sizeof x.c) != 0)
      return std::snprintf(t, sizeof t, "member %zu: (%u %u %u card %d) vs the old (%u %u %u card %d)", j, x.block, x.lod, x.index, int(x.card), y.block, y.lod, y.index, int(y.card)), t;
  }
  return {};
}

// The words path, as the latch and the contributor run it.
static std::vector<crowd::MemberObs> NewList(const Crowd& c, crowd::words::ClassWords* keep = nullptr, crowd::words::SetPtr* keep_set = nullptr, bool flip = false) {
  crowd::words::ClassWords w;
  Check(crowd::words::ReadClassWords(c.mem, kE, c.counts, c.gate, w), flip ? "words read (flip arm)" : "words read");
  if (flip) w.fl[w.first[0] + 9] ^= 0x40000000u;   // planted: one flag word bit flipped in the copy (member 9 of type 0)
  const crowd::words::SetPtr set = crowd::words::EnsureSet(c.mem, kRecs, kCounts, kScales, w, mgr::LibmSinCos, nullptr);
  std::vector<crowd::MemberObs> out;
  crowd::words::PrependMembers(w, set.get(), out, crowd::kCardLayer);
  if (keep) *keep = w;
  if (keep_set) *keep_set = set;
  return out;
}

static void ListArms(bool plant_flip) {
  const Crowd c = MakeCrowd();
  const auto old_list = OldList(c.mem, kE, kRecs, kScales, c.counts, c.gate, mgr::LibmSinCos);
  uint32_t combos[8][7][2] = {};   // (top-bit pattern, group class, gated) seen
  for (uint32_t i = 0; i < mgr::kTypes; ++i)
    for (uint32_t k = 0; k < c.counts[i]; ++k) {
      const uint32_t f = c.mem.u32(kE + mgr::kFlagsOff + mgr::kFlagTypeStride * i + 4 * k), g = c.mem.u32(kE + mgr::kGroupOff + mgr::kFlagTypeStride * i + 4 * k);
      ++combos[f >> 29][g > 4 ? 5 : g][c.gate[i] != 0];
    }
  uint32_t covered = 0;
  for (auto& a : combos) for (auto& b : a) for (uint32_t v : b) covered += v != 0;
  Check(covered == 8 * 6 * 2, "the forged crowd holds every flag combination (8 top-bit patterns x 6 group words x gate 0 / 1)", std::to_string(covered) + " of 96");
  uint32_t bodies = 0, cards = 0;
  for (const auto& m : old_list) (m.card ? cards : bodies)++;
  Check(bodies > 100 && cards > 100, "the old list draws bodies and cards", std::to_string(bodies) + " bodies, " + std::to_string(cards) + " cards");
  const auto new_list = NewList(c, nullptr, nullptr, plant_flip);
  const std::string d = FirstDiff(new_list, old_list);
  Check(d.empty(), "the CPU list from the words equals the old MemberConstants list, member for member (order, type, LOD, index, card, constants bit for bit)", d);
  // the flipped-bit twin, always run in-process too: it must differ
  if (!plant_flip) {
    const auto twin = NewList(c, nullptr, nullptr, true);
    Check(!FirstDiff(twin, old_list).empty(), "planted twin: a flipped flag bit in the words is caught (the lists differ)");
  }
  // the floor seats stay behind the words' members
  std::vector<crowd::MemberObs> withfloor(2);
  withfloor[0].floor = withfloor[1].floor = true, withfloor[0].index = 5, withfloor[1].index = 6, withfloor[0].block = withfloor[1].block = 3, withfloor[0].lod = withfloor[1].lod = 0;
  for (auto& m : withfloor) for (float& v : m.c) v = 1.f;
  crowd::words::ClassWords w;
  crowd::words::SetPtr set;
  NewList(c, &w, &set);
  crowd::words::PrependMembers(w, set.get(), withfloor, crowd::kCardLayer);
  Check(withfloor.size() == old_list.size() + 2 && withfloor[old_list.size()].floor && withfloor[old_list.size() + 1].index == 6, "the floor seats stay behind the words' members");
  // the set cache: same key = the same set (no rebuild), another count = a new set with a new id
  crowd::words::MemberSetCache cache;
  const auto s1 = crowd::words::EnsureSet(c.mem, kRecs, kCounts, kScales, w, mgr::LibmSinCos, &cache);
  const auto s2 = crowd::words::EnsureSet(c.mem, kRecs, kCounts, kScales, w, mgr::LibmSinCos, &cache);
  crowd::words::ClassWords w2 = w;
  w2.counts[3] = 0;
  const auto s3 = crowd::words::EnsureSet(c.mem, kRecs, kCounts, kScales, w2, mgr::LibmSinCos, &cache);
  Check(s1 && s1 == s2 && s3 && s3 != s1 && s3->id == s1->id + 1, "the member set is kept while its key holds (same pointers, counts and source words = the kept set; another count = a new set, a new id)");
  // S112 CROWDCULL-REC review: the game rewrites a member's record word +12 (its yaw) after the build with the pointers and counts unchanged (the face request: sub_8250CE70 sets
  // [node+560] / [node+576]; the node's slot-10 update sub_82513780 then re-aims every member whose flag word has neither top bit, store +E4). The kept set must follow the words.
  {
    Crowd turned = MakeCrowd();
    crowd::words::MemberSetCache tc;
    crowd::words::ClassWords tw;
    Check(crowd::words::ReadClassWords(turned.mem, kE, turned.counts, turned.gate, tw), "words read (face request arm)");
    const auto before = crowd::words::EnsureSet(turned.mem, kRecs, kCounts, kScales, tw, mgr::LibmSinCos, &tc);
    const uint32_t a = kRecs + 12;   // type 0 member 0 draws (flag pattern 0, group 0): its yaw byte re-aimed as sub_82513780 stores it (low 24 bits kept, bit 31 clear)
    const uint32_t w0 = turned.mem.u32(a);
    turned.mem.U(a, (w0 & 0xFFFFFFu) + ((((w0 >> 24) + 37u) & 0x7Fu) << 24));
    const auto after = crowd::words::EnsureSet(turned.mem, kRecs, kCounts, kScales, tw, mgr::LibmSinCos, &tc);
    std::vector<crowd::MemberObs> got;
    crowd::words::PrependMembers(tw, after.get(), got, crowd::kCardLayer);
    const auto want = OldList(turned.mem, kE, kRecs, kScales, turned.counts, turned.gate, mgr::LibmSinCos);
    const std::string dd = FirstDiff(got, want);
    Check(before && after && after != before && after->id == before->id + 1 && dd.empty(),
          "a record word rewritten after the build (the face request's yaw, same pointers and counts) gives a new set, and its list is the old MemberConstants list", dd);
    const auto again = crowd::words::EnsureSet(turned.mem, kRecs, kCounts, kScales, tw, mgr::LibmSinCos, &tc);
    Check(again == after, "unchanged source words keep the set (no rebuild)");
  }
  // S112 CROWDCULL-REC review: the pre-S112 verdict judged the DRAWN members' constants only (EvaluateSnapshot's BadWorld loop); a non-finite row of a member the game does not draw is not BadWorld.
  {
    Crowd bad = MakeCrowd();
    const float q = std::nanf("");
    bad.mem.F(kScales + 4 * 4, q);   // type 0 member 4: flag pattern 4 (the cull bit): never drawn
    crowd::words::ClassWords bw;
    Check(crowd::words::ReadClassWords(bad.mem, kE, bad.counts, bad.gate, bw), "words read (non-finite arm)");
    auto bs = crowd::words::EnsureSet(bad.mem, kRecs, kCounts, kScales, bw, mgr::LibmSinCos, nullptr);
    crowd::PaletteSet full;
    for (auto& p : full) p.assign(16, 1.f);
    uint32_t nd = 0;
    bool nbad = true, npal = true;
    crowd::words::Judge(bw, bs.get(), full, nd, nbad, npal);
    Check(bs && nd == old_list.size() && !nbad && !npal, "Judge: a non-finite row of a member the game does not draw is not BadWorld");
    bad.mem.F(kScales + 0, q);   // type 0 member 0 draws
    bs = crowd::words::EnsureSet(bad.mem, kRecs, kCounts, kScales, bw, mgr::LibmSinCos, nullptr);
    crowd::words::Judge(bw, bs.get(), full, nd, nbad, npal);
    Check(bs && nbad, "Judge: a drawn member's non-finite row is BadWorld");
  }
  // the verdict's view: every member counted, the palettes judged per drawn (type, LOD)
  crowd::PaletteSet pal;
  for (auto& p : pal) p.assign(16, 1.f);
  uint32_t drawn = 0;
  bool bad_world = true, no_pal = true;
  crowd::words::Judge(w, set.get(), pal, drawn, bad_world, no_pal);
  Check(drawn == old_list.size() && !bad_world && !no_pal, "Judge counts the drawn members (palettes present: whole)");
  pal[2 * crowd::kTypes + 0].clear();   // type 0's LOD 2 palette missing
  crowd::words::Judge(w, set.get(), pal, drawn, bad_world, no_pal);
  bool type0_lod2 = false;
  for (const auto& m : old_list) type0_lod2 |= !m.card && m.block == 0 && m.lod == 2;
  Check(no_pal == type0_lod2 && type0_lod2, "Judge: a drawn (type, LOD) with no palette is NoPalette");
}

// ---- record version 3 ----
static void RecordArms() {
  const Crowd c = MakeCrowd();
  crowd::words::ClassWords w;
  crowd::words::SetPtr set;
  const auto old_list = NewList(c, &w, &set);
  SceneTables t;
  // two plain objects before the crowd (the members go at `at`)
  for (int q = 0; q < 2; ++q) {
    AssetRef a;
    a.kind = uint8_t(AssetKind::Model), a.pac = t.AddString("pac\\x.pac"), a.entry = t.AddString(q ? "b" : "a");
    t.assets.push_back(a);
    Object o;
    o.asset = uint32_t(q), o.world = IdentityMat4(), o.id = t.AddString(q ? "arena:slot:2" : "arena:slot:1");
    t.objects.push_back(o);
  }
  const uint32_t pac = t.AddString("pac\\bg\\bg05.pac");
  uint32_t asset_of[2][3][20];
  std::memset(asset_of, 0xFF, sizeof asset_of);
  auto asset = [&](bool card, uint32_t type, uint32_t lod) {
    uint32_t& s = asset_of[card][lod][type];
    if (s != 0xFFFFFFFFu) return s;
    AssetRef a;
    a.kind = uint8_t(AssetKind::Model), a.pac = pac;
    char e[32];
    if (card) std::snprintf(e, sizeof e, "card:%02u", type);
    else std::snprintf(e, sizeof e, "%u", 20000u + 40u * lod + type);
    a.entry = t.AddString(e);
    t.assets.push_back(a);
    return s = uint32_t(t.assets.size() - 1);
  };
  auto palette = [&](uint32_t type, uint32_t lod, uint32_t& first, uint32_t& count) {
    if (type == 5 && lod == 1) return false;   // one (type, LOD) with no palette: drawn at the stored pose
    first = uint32_t(t.bones.size()), count = 3;
    for (int q = 0; q < 3; ++q) { Mat4 m = IdentityMat4(); m.m[12] = float(type * 10 + lod); t.bones.push_back(m); }
    return true;
  };
  const uint32_t at = uint32_t(t.objects.size());
  uint32_t no_pal = 0;
  bool used[20] = {};
  const uint32_t drawn = crowd::words::AppendRecord(t, w, set, at, asset, palette, no_pal, used);
  Check(drawn == old_list.size(), "AppendRecord writes every drawn member", std::to_string(drawn) + " vs " + std::to_string(old_list.size()));
  uint32_t members = 0;
  for (const auto& r : t.crowd_words) members += r.count;
  Check(t.crowd_word_pool.size() == 2ull * members && t.crowd_set && t.crowd_set.get() == set->rows.get(), "the record carries 8 bytes of words a member and SHARES the member set (no copy)");
  // a floor run after the words (EmitRuns' order), then the pose-like object after the crowd
  CrowdRun fr;
  fr.at = at, fr.first_member = 0, fr.count = 2, fr.asset = asset(false, 3, 0), fr.kind = kRunFloor, fr.block = 3, fr.layer = 0;
  t.crowd_runs.push_back(fr);
  for (int q = 0; q < 2; ++q) { CrowdMember m; for (float& v : m.c) v = float(q + 1); m.index = uint32_t(5 + q); t.crowd_members.push_back(m); }
  Object pose;
  pose.asset = asset(false, 0, 0), pose.world = IdentityMat4(), pose.flags = kObjSkinned, pose.id = t.AddString("crowd:pose:00");
  t.objects.push_back(pose);
  Check(CrowdWordsProblem(t).empty() && CrowdRunsProblem(t).empty(), "the words tables and the floor runs are valid", CrowdWordsProblem(t) + CrowdRunsProblem(t));
  const std::vector<uint8_t> bytes = SerializeRecord(t);
  SceneHeader h;
  std::memcpy(&h, bytes.data(), sizeof h);
  bool s42 = false, s43 = false, s44 = false;
  for (uint32_t i = 0; i < h.section_count; ++i) {
    SectionEntry e;
    std::memcpy(&e, bytes.data() + sizeof(SceneHeader) + i * sizeof(SectionEntry), sizeof e);
    s42 |= e.id == kScCrowdClassWords && e.element_size == sizeof(CrowdClassWords) && e.count == t.crowd_words.size();
    s43 |= e.id == kScCrowdWordPool && e.element_size == 4 && e.count == t.crowd_word_pool.size();
    s44 |= e.id == kScCrowdMemberSet && e.element_size == sizeof(CrowdSetRow) && e.count == set->rows->size();
  }
  Check(h.version == kSceneVersionWords && s42 && s43 && s44, "a record with the words is version 3 with sections 42 / 43 / 44 (the set written whole)", "version " + std::to_string(h.version));
  SceneTables parsed;
  std::string err;
  const bool ok = ParseRecord(bytes.data(), bytes.size(), parsed, err);
  const SceneTables want = ExpandCrowdRuns(t);
  Check(ok, "ParseRecord reads version 3", err);
  bool same = ok && parsed.objects.size() == want.objects.size() && parsed.crowd_words.empty() && parsed.crowd_runs.empty();
  std::string why;
  for (size_t i = 0; same && i < want.objects.size(); ++i) {
    const Object& a = parsed.objects[i];
    const Object& b = want.objects[i];
    same = parsed.Str(a.id) == want.Str(b.id) && a.asset < parsed.assets.size() && parsed.Str(parsed.assets[a.asset].entry) == want.Str(want.assets[b.asset].entry) && a.layer == b.layer && a.flags == b.flags &&
           a.bones_first == b.bones_first && a.bones_count == b.bones_count && std::memcmp(&a.world, &b.world, sizeof a.world) == 0;
    if (!same) why = "object " + std::to_string(i) + " " + std::string(parsed.Str(a.id)) + " vs " + std::string(want.Str(b.id));
  }
  Check(same, "round trip: the parsed version 3 record equals ExpandCrowdRuns of the table, object for object", why);
  // the expansion is the old list: ids, LOD layers, worlds in its order, between the plain objects and the floor
  bool order = want.objects.size() == 2 + old_list.size() + 2 + 1;
  for (size_t j = 0; order && j < old_list.size(); ++j) {
    const auto& m = old_list[j];
    const Object& o = want.objects[2 + j];
    char id[64];
    if (m.card) std::snprintf(id, sizeof id, "crowd:card:%u:%u", m.block, m.index);
    else std::snprintf(id, sizeof id, "crowd:block:%u:member:%u", m.block, m.index);
    const Mat4 wm = crowd::WorldFromConstants(m.c);
    order = want.Str(o.id) == id && o.layer == m.lod && std::memcmp(&o.world, &wm, sizeof wm) == 0 && ((o.flags & kObjSkinned) != 0) == !(m.block == 5 && m.lod == 1 && !m.card);
    if (!order) why = "member " + std::to_string(j) + " " + std::string(want.Str(o.id)) + " vs " + id;
  }
  order = order && want.Str(want.objects[2 + old_list.size()].id) == "crowd:floor:3:member:5" && want.Str(want.objects.back().id) == "crowd:pose:00";
  Check(order, "the expanded words are the old list (ids, layers, worlds, palettes), the floor seats and the pose object after them", why);
  // refusals
  {
    SceneTables bad = t;
    auto short_set = std::make_shared<std::vector<CrowdSetRow>>(*set->rows);
    short_set->pop_back();
    bad.crowd_set = short_set;
    SceneTables p;
    std::string e;
    Check(!CrowdWordsProblem(bad).empty() && !ParseRecord(SerializeRecord(bad).data(), SerializeRecord(bad).size(), p, e), "a member set one row short is refused (validator and parser)", e);
    SceneTables bad2 = t;
    bad2.crowd_words[0].asset[0] = uint32_t(bad2.assets.size()) + 7;
    Check(!CrowdWordsProblem(bad2).empty(), "a drawn bucket's asset past the table is refused");
    SceneTables v2 = t;
    v2.crowd_words.clear(), v2.crowd_word_pool.clear(), v2.crowd_set.reset();
    const auto b2 = SerializeRecord(v2);
    SceneHeader h2;
    std::memcpy(&h2, b2.data(), sizeof h2);
    Check(h2.version == kSceneVersionRuns, "a record with runs and no words stays version 2");
  }
}

int main(int argc, char** argv) {
  bool flip = false;
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc && std::string(argv[i + 1]) == "flip") flip = true, ++i;
  ListArms(flip);
  if (!flip) RecordArms();
  std::printf("[crowd_words_test] %d passed, %d failed%s\n", g_pass, g_fail, flip ? " (planted: flip)" : "");
  if (!g_fail) std::printf("all checks passed\n");
  return g_fail ? 1 : 0;
}
