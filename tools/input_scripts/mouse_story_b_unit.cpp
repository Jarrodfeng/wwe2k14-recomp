// S114 MS_STORY_B: unit for src/mouse_rules/story_b.h and the family's rows src/mouse_rules/story_b.inc (pure: planted guest words,
// no game, no SDK). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_story_b_unit.ps1; run .\out\tools\mouse_story_b_unit.exe
// (exit 0 = all pass). --plant cond_child: the conditions rows read child k + 17 (must FAIL).
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"
#include "../../src/mouse_rules/story_b.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

namespace wwe2k14::mouse_mixin_page_rules {
const Rule kStoryBRows[] = {
#include "../../src/mouse_rules/story_b.inc"
};
}  // namespace wwe2k14::mouse_mixin_page_rules

static int g_fail = 0;
static const char* g_plant = "";
#define CHECK(c, ...)                    \
  do {                                   \
    if (!(c)) {                          \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");                 \
      ++g_fail;                          \
    }                                    \
  } while (0)

struct Env {
  std::map<uint32_t, uint32_t> w;
  uint32_t Rd(uint32_t a) const {
    auto i = w.find(a);
    return i == w.end() ? 0 : i->second;
  }
};

static int RowIndex(const char* name) {
  const int n = int(sizeof(mr::kStoryBRows) / sizeof(mr::kStoryBRows[0]));
  for (int i = 0; i < n; ++i)
    if (std::strcmp(mr::kStoryBRows[i].name, name) == 0) return i;
  return -1;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  const mr::Rule* T = mr::kStoryBRows;
  const int N = int(sizeof(mr::kStoryBRows) / sizeof(mr::kStoryBRows[0]));
  CHECK(N == 6, "6 rows, got %d", N);

  // ---- Every row: a story object O (mixin at O + 28), the layout [O + 280], settled cells; each class found by its own vtable.
  struct Want {
    const char* name;
    uint32_t vt;
    bool col;       // the column word is the pointer axis (else the row word)
    int first, e1;  // the element of cell 0 and of cell 1 (-1 = the adapter answers)
  };
  const Want want[] = {
      {"story_b_list17_a", 0x8205A568, false, 307, 308},  // sub_82A56788 +4A4
      {"story_b_list17_b", 0x8205A9A0, false, 307, 308},  // sub_82A57010 +30C
      {"story_b_scene_rows", 0x8205A140, false, 307, 308},  // sub_82A544F8 +170
      {"story_b_gate_tabs", 0x8205AB08, true, 17, 18},     // sub_82A595A8 +178
      {"story_b_conditions", 0x8205B240, false, 18, 19},   // sub_82A69FC8 +188C (child numbers of record 276)
      {"story_b_casting", 0x82059FD8, false, -1, -1},      // sub_82A52768 +1140 (group adapter)
  };
  for (const Want& wv : want) {
    const int i = RowIndex(wv.name);
    CHECK(i >= 0, "row %s missing", wv.name);
    if (i < 0) continue;
    const mr::Rule& r = T[i];
    CHECK(r.page_vt == wv.vt && r.page_off == 28 && r.hook == mr::Hook::MixinFill && r.pad_table, "%s: class", wv.name);
    CHECK(r.cells.layout_off == 280 && r.cells.settled && r.cells.layout_via == 0 && r.cells.layout_global == 0, "%s: layout", wv.name);
    if (wv.col)
      CHECK(r.row.cur == 0 && r.col.cur == mr::kMCol && r.col.count_off == mr::kMCols && r.col.on_off == mr::kMColOn, "%s: column", wv.name);
    else
      CHECK(r.col.cur == 0 && r.row.cur == mr::kMRow && r.row.count_off == mr::kMRows && r.row.on_off == mr::kMRowOn, "%s: row", wv.name);
    if (wv.first >= 0) {
      CHECK(!r.adapter, "%s: no adapter", wv.name);
      CHECK(mr::ElementDefault(r, wv.col ? 0 : 0, 0) == wv.first, "%s: cell 0", wv.name);
      CHECK(mr::ElementDefault(r, wv.col ? 1 : 0, wv.col ? 0 : 1) == wv.e1, "%s: cell 1", wv.name);
    }
    Env e;
    const uint32_t O = 0x40000000u;
    e.w[O] = wv.vt;
    CHECK(mr::Find(e, O + 28, mr::Hook::MixinFill, T, N) == i, "%s: Find", wv.name);
    e.w[O] = 0x8205B3A0;  // the 12265 sibling with no draw: no row
    CHECK(mr::Find(e, O + 28, mr::Hook::MixinFill, T, N) < 0, "%s: a foreign class is found", wv.name);
  }

  // ---- No row shares a key with a shipped row (the shipped table holds these rows too: each once).
  for (int i = 0; i < N; ++i) {
    int seen = 0;
    for (int j = 0; j < mr::kRuleCount; ++j)
      seen += mr::kRules[j].page_vt == T[i].page_vt && mr::kRules[j].page_off == T[i].page_off && mr::kRules[j].hook == T[i].hook;
    CHECK(seen == 1, "%s: in kRules %d times", T[i].name, seen);
  }

  // ---- The conditions rows (S114 STORYREST: the core's record form): row k = child k + 18 of record 276 of [O + 280] (index layout,
  // then an id layout). The casting editor's group adapter is tested in mouse_story_groups_unit.
  {
    const int ci = RowIndex("story_b_conditions");
    if (ci >= 0) {
      const mr::Rule& C = T[ci];
      CHECK(!C.adapter && C.cells.group == 276 && C.cells.group_kind == mr::kGroupRecord, "conditions: record 276, no adapter");
      CHECK(!mr::HasValue(C), "conditions: no value cells (LEFT / RIGHT is not a per-row step: sub_82A67770)");
      Env e;
      const uint32_t X = 0x41000000u, recs = 0x42000000u, elems = 0x43000000u;
      e.w[X + 4] = recs, e.w[X + 8] = elems, e.w[X + 20] = 300, e.w[X + 24] = 900;
      const uint32_t rec = recs + 124 * 276;
      e.w[rec + 100] = elems + 192 * 500, e.w[rec + 76] = 40;  // the record's children start at element 500
      const int dk = std::strcmp(g_plant, "cond_child") == 0 ? -1 : 0;
      for (int k = 0; k < 11; ++k) {
        const int32_t got = mr::GroupChildIndex(e, X, C.cells.group, mr::ElementDefault(C, 0, k + dk), C.cells.group_kind);
        CHECK(got == 500 + 18 + k, "conditions: row %d element %d", k, int(got));
      }
      // An id layout: record 276 found by its id word (here at index 3).
      e.w[X + 40] = 1, e.w[X + 20] = 5;
      for (int k = 0; k < 5; ++k) e.w[recs + 124 * k] = k == 3 ? 276 : 9;
      e.w[recs + 124 * 3 + 100] = elems + 192 * 40, e.w[recs + 124 * 3 + 76] = 40;
      CHECK(mr::GroupChildIndex(e, X, 276, mr::ElementDefault(C, 0, 2), C.cells.group_kind) == 40 + 18 + 2, "conditions: id layout");
    }
  }

  std::printf("%s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
