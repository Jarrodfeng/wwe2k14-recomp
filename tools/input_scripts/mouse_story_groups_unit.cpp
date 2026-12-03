// S114 STORYREST: unit for src/mouse_rules/story_groups.h (the Create-a-Story group / record adapters) and the story rows that use them
// (pure: planted guest words, no game, no SDK). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_story_groups_unit.ps1;
// run .\out\tools\mouse_story_groups_unit.exe (exit 0 = all pass). --plant pair_order: the scene pair's columns swapped (must FAIL).
// S114 STORYMISS: the pair's cell is the tile picture (child 1 + c), its label (child 5 + c) joined; column 0 is the left tile (SCENE).
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace sg = wwe2k14::mouse_rules_story_groups;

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

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}

// The element INDEX of cell (col, row) of a group-form rule, as PartBox resolves it (AskGroup, then the rule's child number).
static int32_t Cell(Env& e, const mr::Rule& r, uint32_t page, int col, int row) {
  const uint32_t X = e.Rd(page + 280);
  return mr::GroupChildIndex(e, X, mr::AskGroup(e, r, page, col, row), mr::ElementDefault(r, col, row), r.cells.group_kind);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  struct Want {
    const char* name;
    uint32_t vt;
    const mr::Adapter* adapter;
    uint8_t kind;
    int first;
    bool col;
  };
  const Want want[] = {
      {"story_b_conditions", 0x8205B240, nullptr, mr::kGroupRecord, 18, false},
      {"story_b_casting", 0x82059FD8, &sg::kCasting, mr::kGroupTable, 19, false},
      {"story_scene_menu", 0x8205C038, &sg::kSceneMenu, mr::kGroupRecord, 0, false},
      {"story_scene_list", 0x8205BBF8, &sg::kSceneList, mr::kGroupRecord, 62, false},
      {"story_scene_rows", 0x8205C4E0, &sg::kSceneRows, mr::kGroupRecord, 8, false},
      {"story_scene_pair", 0x8205C648, &sg::kScenePair, mr::kGroupRecord, 1, true},
      {"story_d_moment_setup", 0x8205B928, &sg::kMoment, mr::kGroupRecord, 19, false},
      {"story_d_expression", 0x8205D508, &sg::kExpression, mr::kGroupTable, 19, false},
      {"story_d_chapter", 0x8205CDE0, &sg::kChapter, mr::kGroupRecord, 2, true},
  };
  for (const Want& wv : want) {
    const mr::Rule* r = Row(wv.name);
    CHECK(r, "row %s missing", wv.name);
    if (!r) continue;
    CHECK(r->page_vt == wv.vt && r->page_off == 28 && r->hook == mr::Hook::MixinFill && r->pad_table, "%s: class", wv.name);
    CHECK(r->cells.layout_off == 280 && r->cells.settled && r->cells.group >= 0 && r->cells.group_kind == wv.kind, "%s: group form",
          wv.name);
    CHECK(r->adapter == wv.adapter && r->cells.first == wv.first, "%s: adapter / first child", wv.name);
    if (wv.col)
      CHECK(r->row.cur == 0 && r->col.cur == mr::kMCol && r->col.count_off == mr::kMCols, "%s: column axis", wv.name);
    else
      CHECK(r->col.cur == 0 && r->row.cur == mr::kMRow && r->row.count_off == mr::kMRows, "%s: row axis", wv.name);
    int seen = 0;
    for (int j = 0; j < mr::kRuleCount; ++j)
      seen += mr::kRules[j].page_vt == r->page_vt && mr::kRules[j].page_off == r->page_off && mr::kRules[j].hook == r->hook;
    CHECK(seen == 1, "%s: in kRules %d times", wv.name, seen);
  }
  if (const mr::Rule* r = Row("story_d_row_page")) {
    CHECK(r->page_vt == 0x8205D3A0 && r->page_off == 28 && r->adapter == &sg::kRowPage && r->cells.group < 0 &&
              r->row.cur == mr::kMRow && r->cells.settled,
          "12290 row page: element adapter");
  } else CHECK(false, "story_d_row_page missing");
  if (g_fail) {
    std::printf("FAIL (%d failures)\n", g_fail);
    return 1;
  }

  // ---- A planted story layout X of page O: records (124 B) at recs, elements (192 B) at elems, groups (16 B) at groups.
  Env e;
  const uint32_t O = 0x40000000u, X = 0x41000000u, recs = 0x42000000u, elems = 0x43000000u, groups = 0x44000000u;
  auto el = [&](uint32_t i) { return elems + 192u * i; };
  auto rec = [&](uint32_t k) { return recs + 124u * k; };
  e.w[O + 280] = X;
  e.w[X + 4] = recs, e.w[X + 8] = elems, e.w[X + 12] = groups, e.w[X + 20] = 300, e.w[X + 24] = 4000, e.w[X + 28] = 60;
  auto node = [&](uint32_t k, uint32_t first_el, uint32_t count) { e.w[rec(k) + 100] = el(first_el), e.w[rec(k) + 76] = count; };

  // 12271: element 1993's record 10 (children from 100): child 24 -> record 42, child 23 -> record 43.
  e.w[el(1993) + 140] = rec(10), node(10, 100, 40);
  e.w[el(124) + 140] = rec(42), node(42, 700, 10);
  e.w[el(123) + 140] = rec(43), node(43, 900, 80);
  // element 1980's record 11 (children from 200): child 17 -> record 44, child 16 -> record 45.
  e.w[el(1980) + 140] = rec(11), node(11, 200, 40);
  e.w[el(217) + 140] = rec(44), node(44, 1100, 20);
  e.w[el(216) + 140] = rec(45), node(45, 1300, 10);
  const mr::Rule& menu = *Row("story_scene_menu");
  for (int k = 0; k < 5; ++k) CHECK(Cell(e, menu, O, 0, k) == 700 + k, "scene menu row %d = %d", k, Cell(e, menu, O, 0, k));
  const mr::Rule& list = *Row("story_scene_list");
  for (int k = 0; k < 6; ++k) CHECK(Cell(e, list, O, 0, k) == 962 + k, "scene list row %d = %d", k, Cell(e, list, O, 0, k));
  const mr::Rule& rows = *Row("story_scene_rows");
  for (int k = 0; k < 5; ++k) CHECK(Cell(e, rows, O, 0, k) == 1108 + k, "five-row menu row %d", k);
  const mr::Rule& pair = *Row("story_scene_pair");
  const bool swap = std::strcmp(g_plant, "pair_order") == 0;
  CHECK(Cell(e, pair, O, 0, 0) == (swap ? 1302 : 1301) && Cell(e, pair, O, 1, 0) == (swap ? 1301 : 1302),
        "scene pair: column 0 = picture child 1 (SCENE), column 1 = child 2 (MATCH)");
  CHECK(pair.adapter && pair.adapter->join && pair.adapter->join(mr::Reader::Of(e), pair, O, 0, 0) == 5 &&
            pair.adapter->join(mr::Reader::Of(e), pair, O, 1, 0) == 6 && pair.adapter->join(mr::Reader::Of(e), pair, O, 2, 0) == -1,
        "scene pair: the labels joined, child 5 + c");
  // The cursor words do not enter: the rows stay put while O+48 / O+312 move.
  e.w[O + 48] = 3, e.w[O + 312] = 12345;
  CHECK(Cell(e, menu, O, 0, 2) == 702, "scene menu row 2 with the cursor moved");

  // 12269 Moment: record [O+288] = 46, rows = children 19 + k; [O+288] = -1 = no record.
  const mr::Rule& moment = *Row("story_d_moment_setup");
  node(46, 1500, 30);
  e.w[O + 288] = 46;
  for (int k = 0; k < 5; ++k) CHECK(Cell(e, moment, O, 0, k) == 1519 + k, "moment row %d", k);

  // 12290 chapter: record [O+288] = 47 (children from 1600); child c + 1 -> record 50 + c; column c = child 2 of it.
  const mr::Rule& chapter = *Row("story_d_chapter");
  e.w[O + 288] = 47, node(47, 1600, 12);
  for (int c = 0; c < 8; ++c) e.w[el(1601 + c) + 140] = rec(50 + c), node(50 + c, 2000 + 10 * c, 5);
  for (int c = 0; c < 8; ++c) CHECK(Cell(e, chapter, O, c, 0) == 2002 + 10 * c, "chapter column %d", c);
  CHECK(Cell(e, chapter, O, 8, 0) == -1, "chapter: 8 columns at most");
  e.w[O + 288] = 0xFFFFFFFFu;
  CHECK(Cell(e, moment, O, 0, 0) == -1 && Cell(e, chapter, O, 0, 0) == -1, "no page record: no cell");

  // 12246 casting: group 43 + [O+496] (1..6), rows = children 19 + k (group table: {count, first child}).
  const mr::Rule& casting = *Row("story_b_casting");
  e.w[groups + 16 * 46] = 40, e.w[groups + 16 * 46 + 4] = el(2500);
  e.w[O + 496] = 3;
  for (int k = 0; k < 6; ++k) CHECK(Cell(e, casting, O, 0, k) == 2519 + k, "casting row %d", k);
  e.w[O + 496] = 0;
  CHECK(Cell(e, casting, O, 0, 0) == -1, "casting: set 0 = no group");
  e.w[O + 496] = 7;
  CHECK(Cell(e, casting, O, 0, 0) == -1, "casting: set 7 = no group");

  // 12291 expression: group table{51..56}[byte - 1], the byte = [sub_82A3F100() + 5]: S = [[0x839295CC] + 40], link u16 [S + 88],
  // entry u16 [S + 1248 + 8 link], byte at S + 21248 + 4112 entry + 8 + 5 (S114 STORYREST review: the game's own chain; the recorded
  // element [O+312] and the cursor do not enter).
  const mr::Rule& expr = *Row("story_d_expression");
  e.w[groups + 16 * 52] = 30, e.w[groups + 16 * 52 + 4] = el(3000);
  e.w[groups + 16 * 53] = 30, e.w[groups + 16 * 53 + 4] = el(2600);
  const uint32_t root = 0x45000000u, S = 0x46000000u, link = 2, entry = 5, rec5 = S + 21248 + 4112 * entry;
  e.w[0x839295CCu] = root, e.w[root + 40] = S;
  e.w[S + 88] = link << 16;                         // u16 [S + 88] (the high half of the word)
  e.w[S + 1248 + 8 * link] = entry << 16;           // u16 [S + 1248 + 8 link]
  e.w[rec5 + 12] = 3u << 16;                        // byte [rec + 13] = 3 -> group table[2] = 53
  e.w[O + 312] = 3000 + 19 + 1, e.w[O + 48] = 1;    // a recorded element of group 52 must not choose the group
  for (int k = 0; k < 7; ++k) CHECK(Cell(e, expr, O, 0, k) == 2619 + k, "expression row %d = %d", k, Cell(e, expr, O, 0, k));
  e.w[O + 312] = 0xFFFFFFFFu, e.w[O + 48] = 5;      // nothing recorded yet, cursor moved: the rows stand
  CHECK(Cell(e, expr, O, 0, 0) == 2619, "expression row 0 with nothing recorded");
  e.w[rec5 + 12] = 7u << 16;
  CHECK(Cell(e, expr, O, 0, 0) == -1, "expression: byte 7 = outside the table, no cell");
  e.w[rec5 + 12] = 3u << 16, e.w[S + 88] = 0xFFFFu << 16;
  CHECK(Cell(e, expr, O, 0, 0) == -1, "expression: link 0xFFFF = no story record, no cell");
  e.w[S + 88] = link << 16, e.w[root + 40] = 0;
  CHECK(Cell(e, expr, O, 0, 0) == -1, "expression: no story data = no cell");
  e.w[root + 40] = S;

  // 12265 conditions: fixed record 276, rows = children 18 + k.
  const mr::Rule& cond = *Row("story_b_conditions");
  node(276, 3200, 40);
  for (int k = 0; k < 11; ++k) CHECK(Cell(e, cond, O, 0, k) == 3218 + k, "conditions row %d", k);

  // A remapping layout: the story chains are refused (no box).
  e.w[X + 40] = 1, e.w[X + 48] = 1;
  CHECK(sg::SceneMenuGroup(mr::Reader::Of(e), menu, O, 0, 0) == -1, "remap layout refused");
  e.w[X + 40] = 0, e.w[X + 48] = 0;

  // 12290 row page: rows 0 / 1 = [O+1128] / [O+1120], 2..4 = [O+1140 + 4 k], 5 = element 120.
  {
    const mr::Rule& rp = *Row("story_d_row_page");
    const mr::Reader rd = mr::Reader::Of(e);
    e.w[O + 1128] = 31, e.w[O + 1120] = 32, e.w[O + 1148] = 33, e.w[O + 1152] = 34, e.w[O + 1156] = 35;
    const int want_rows[6] = {31, 32, 33, 34, 35, 120};
    for (int k = 0; k < 6; ++k) CHECK(sg::RowPageElement(rd, rp, O, 0, k) == want_rows[k], "row page row %d", k);
    CHECK(sg::RowPageElement(rd, rp, O, 0, 6) == -1 && sg::RowPageElement(rd, rp, 0, 0, 0) == -1, "row page out of range");
    e.w[O + 1120] = 0xFFFFFFFFu;
    CHECK(sg::RowPageElement(rd, rp, O, 0, 1) == -1, "row page: -1 = no element");
  }

  std::printf("%s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
