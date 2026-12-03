// wwe2k14 - S114 MS_STORY_C unit: the story_c rows of kRules (src\mouse_rules\story_c.inc) and their adapters (story_c.h) on planted
// guest words. docs\research\s114\MS_STORY_C.md. Host only: no game, no SDK.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_story_c_unit.ps1 ; .\out\tools\mouse_story_c_unit.exe
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace sc = wwe2k14::mouse_rules_story_c;

static int g_fail = 0;
#define CHECK(c, ...)                \
  do {                               \
    if (!(c)) {                      \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");             \
      ++g_fail;                      \
    }                                \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t ReadMem(const void*, uint32_t a) {
  const auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static mr::Reader Rd() { return mr::Reader{nullptr, &ReadMem}; }

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}

int main() {
  // The rows: each class's object vtable, the mixin at +28, its axis and its element rule.
  const mr::Rule* opt = Row("story_flow_options");
  const mr::Rule* end = Row("story_end_logo");
  const mr::Rule* plan = Row("story_show_planner_ops");
  const mr::Rule* paged = Row("story_paged_list");
  const mr::Rule* sa = Row("story_scene_menu");
  const mr::Rule* sb = Row("story_scene_list");
  const mr::Rule* sr = Row("story_scene_rows");
  const mr::Rule* sub = Row("story_paged_sublist");
  CHECK(opt && end && plan && paged && sa && sb && sr && sub, "a story_c row is missing");
  if (g_fail) return 1;
  CHECK(opt->page_vt == 0x82059578 && opt->page_off == 28 && opt->row.cur == mr::kMRow && opt->col.cur == 0 &&
            opt->cells.layout_off == 280 && opt->cells.first == 109 && opt->cells.row_step == 1 && opt->cells.settled,
        "12234 options: rows 109 + k of [O+280]");
  CHECK(end->page_vt == 0x8205DC18 && end->row.cur == 0 && end->col.cur == mr::kMCol && end->cells.first == 22 &&
            end->cells.col_step == 1 && end->cells.row_step == 0 && end->cells.settled,
        "12307 end-of-show: columns 22 + k");
  CHECK(plan->page_vt == 0x8205CC78 && plan->row.cur == 0 && plan->col.cur == mr::kMCol && plan->cells.first == 35 &&
            plan->cells.col_step == 1 && plan->cells.settled,
        "12282 show planner: columns 35 + k");
  CHECK(paged->page_vt == 0x8205DDA8 && paged->row.cur == mr::kMRow && paged->cells.first == 285 && paged->adapter == &sc::kPaged,
        "12313 paged list: cells 285 + j, the paged adapter");
  // S114 LODGE: the paged lists' sub-list 0x8205DF10: entry r on element 307 + r, the mixin row, the page turned by LEFT / RIGHT (arrows
  // 5 / 6), no column axis walked (every page draws its entries on the same elements).
  CHECK(sub->page_vt == 0x8205DF10 && sub->page_off == 28 && sub->row.cur == mr::kMRow && sub->row.count_off == mr::kMRows &&
            sub->col.cur == 0 && sub->cells.layout_off == 280 && sub->cells.first == 307 && sub->cells.row_step == 1 &&
            sub->cells.col_step == 0 && sub->cells.settled && sub->cells.left_element == 5 && sub->cells.right_element == 6 &&
            sub->adapter == nullptr && sub->value.bar < 0,
        "12313 sub-list: entries 307 + r of [O+280], arrows 5 / 6");
  int subs = 0;
  for (int i = 0; i < mr::kRuleCount; ++i) subs += mr::kRules[i].page_vt == 0x8205DF10;
  CHECK(subs == 1, "one row holds the sub-list page (%d)", subs);
  // S114 STORYREST: the 12271 scene pages are group-form rows (their record adapters: mouse_story_groups_unit).
  namespace sg = wwe2k14::mouse_rules_story_groups;
  CHECK(sa->page_vt == 0x8205C038 && sa->adapter == &sg::kSceneMenu && sa->cells.first == 0 && sa->cells.group >= 0 &&
            sa->cells.group_kind == mr::kGroupRecord && sa->cells.settled,
        "12271 scene menu: record children 0..4");
  CHECK(sb->page_vt == 0x8205BBF8 && sb->adapter == &sg::kSceneList && sb->cells.first == 62 && sb->cells.group >= 0 &&
            sb->cells.group_kind == mr::kGroupRecord && sb->cells.settled,
        "12271 scene list: record children 62 + k");
  CHECK(sr->page_vt == 0x8205C4E0 && sr->adapter == &sg::kSceneRows && sr->cells.first == 8 && sr->cells.group >= 0 &&
            sr->cells.group_kind == mr::kGroupRecord && sr->cells.settled,
        "12271 five-row menu: record children 8 + k");
  const uint32_t O = 0x40000000;

  // Paged list: 18 cells per page; cell j of the cursor's page = item (cursor / 18) x 18 + j; the last page shows what is left.
  const uint32_t M = O + 28;
  g_mem[M + 20] = 20, g_mem[M + 24] = 20;
  CHECK(sc::PagedTarget(Rd(), *paged, M, 0, 1, false) == 19, "page 2 cell 1 = item 19");
  CHECK(sc::PagedShown(Rd(), *paged, M, false) == 2, "page 2 shows 2");
  g_mem[M + 20] = 3;
  CHECK(sc::PagedTarget(Rd(), *paged, M, 0, 17, false) == 17, "page 1 cell 17 = item 17");
  CHECK(sc::PagedShown(Rd(), *paged, M, false) == 18, "page 1 shows 18");
  g_mem[M + 24] = 0;
  CHECK(sc::PagedShown(Rd(), *paged, M, false) == 0, "an empty list shows nothing");

  std::printf(g_fail ? "mouse_story_c_unit: %d FAILED\n" : "mouse_story_c_unit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
