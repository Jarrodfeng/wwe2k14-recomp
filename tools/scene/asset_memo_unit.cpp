// asset_memo_unit (S112 SMALLREPEATS 8c, docs\research\s112\SMALLREPEATS.md): BuildFrame's asset infos come from the memo (src\renderer_scene\asset_info_memo.h AssetInfoFor)
// exactly as from a fresh parse, and the memo parses again on every change of a kind or a text (a shifted pac / entry boundary, a count change, a kind change).
//   pwsh -NoProfile -File tools\scene\build_asset_memo_unit.ps1 ; out\tools\asset_memo_unit.exe      exit 0 = every check passed
#include "../../src/renderer_scene/asset_info_memo.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace rdr_scene;
using namespace rdr_scene::rf;

static int g_fail = 0;
static void Check(bool ok, const char* name) {
  std::printf("%s %s\n", ok ? "OK  " : "FAIL", name);
  if (!ok) ++g_fail;
}

struct A { uint8_t kind; const char* pac; const char* entry; };

static SceneTables Make(const std::vector<A>& rows) {
  SceneTables t;
  for (const A& r : rows) {
    AssetRef a;
    a.kind = r.kind;
    a.pac = t.AddString(r.pac);
    a.entry = t.AddString(r.entry);
    t.assets.push_back(a);
  }
  return t;
}

static bool Equal(const std::vector<AssetInfo>& x, const std::vector<AssetInfo>& y) {
  if (x.size() != y.size()) return false;
  for (size_t i = 0; i < x.size(); ++i)
    if (x[i].kind != y[i].kind || x[i].arena != y[i].arena || x[i].slot != y[i].slot) return false;
  return true;
}

// The memo's answer for t equals a fresh parse of t.
static bool MatchesFresh(const SceneTables& t, const std::vector<AssetInfo>& info) {
  std::vector<AssetInfo> fresh;
  ParseAssetInfo(t, fresh);
  return Equal(fresh, info);
}

int main() {
  const uint8_t M = uint8_t(AssetKind::Model), T = uint8_t(AssetKind::Texture);
  const std::vector<A> base = {
      {M, "pac\\bg\\bg05.pac", "slot 12"}, {M, "pac/bg/bg05.pac", "20003"}, {M, "pac\\bg\\bg05.pac", "card:7"},
      {T, "pac\\bg\\bg05.pac", "slot 3"},  {M, "pac\\ch\\ch001.pac", ""},   {M, "", "slot 4"}};
  AssetNamesMemo memo;
  std::vector<AssetInfo> info;

  const SceneTables t1 = Make(base);
  Check(AssetInfoFor(t1, memo, info), "first.parses");
  Check(MatchesFresh(t1, info), "first.equals_fresh");
  Check(info.size() == 6 && info[0].kind == AssetInfo::ArenaSlot && info[0].arena == 5 && info[0].slot == 12, "first.slot_read");
  Check(info[1].kind == AssetInfo::Crowd && info[2].kind == AssetInfo::Crowd && info[3].kind == AssetInfo::Other && info[4].kind == AssetInfo::Other && info[5].kind == AssetInfo::Other, "first.kinds");

  const SceneTables t2 = Make(base);   // a new record, the same names (the live case: new every frame)
  Check(!AssetInfoFor(t2, memo, info), "same_names.no_parse");
  Check(MatchesFresh(t2, info), "same_names.equals_fresh");

  std::vector<A> r = base;
  r[0].entry = "slot 13";
  const SceneTables t3 = Make(r);
  Check(AssetInfoFor(t3, memo, info) && info[0].slot == 13 && MatchesFresh(t3, info), "entry_changed.parses");

  r = base;
  r[3].kind = M;   // the texture becomes a model: its slot now counts
  const SceneTables t4 = Make(r);
  Check(AssetInfoFor(t4, memo, info) && info[3].kind == AssetInfo::ArenaSlot && MatchesFresh(t4, info), "kind_changed.parses");

  r = base;
  r.pop_back();
  const SceneTables t5 = Make(r);
  Check(AssetInfoFor(t5, memo, info) && info.size() == 5 && MatchesFresh(t5, info), "count_changed.parses");

  const SceneTables s1 = Make({{M, "pac\\bg\\bg05.pacslot 1", "2"}});
  const SceneTables s2 = Make({{M, "pac\\bg\\bg05.pac", "slot 12"}});   // the same bytes run together, the boundary moved
  AssetInfoFor(s1, memo, info);
  Check(AssetInfoFor(s2, memo, info) && info[0].kind == AssetInfo::ArenaSlot && MatchesFresh(s2, info), "boundary_moved.parses");

  std::vector<AssetInfo> other(3);   // a caller whose vector is not the memo's last answer
  Check(AssetInfoFor(s2, memo, other) && MatchesFresh(s2, other), "foreign_vector.parses");

  const SceneTables empty;
  Check(AssetInfoFor(empty, memo, info) && info.empty(), "empty.parses");
  Check(!AssetInfoFor(empty, memo, info), "empty_again.no_parse");

  memo.Clear();
  Check(AssetInfoFor(t1, memo, info) && MatchesFresh(t1, info), "cleared.parses");

  std::printf("asset_memo_unit: %s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
