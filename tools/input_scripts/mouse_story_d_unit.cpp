// S114 MS_STORY_D: unit for src/mouse_rules/story_d.h and the family's rows src/mouse_rules/story_d.inc (pure: planted guest words,
// no game, no SDK). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_story_d_unit.ps1; run .\out\tools\mouse_story_d_unit.exe
// (exit 0 = all pass). --plant cast_stride: the CAST rows read a 64-byte stride (must FAIL).
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace sd = wwe2k14::mouse_rules_story_d;

namespace wwe2k14::mouse_mixin_page_rules {
const Rule kStoryDRows[] = {
#include "../../src/mouse_rules/story_d.inc"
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

static const mr::Rule* Row(const char* name) {
  for (const mr::Rule& r : mr::kStoryDRows)
    if (std::strcmp(r.name, name) == 0) return &r;
  return nullptr;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  const int N = int(sizeof(mr::kStoryDRows) / sizeof(mr::kStoryDRows[0]));
  CHECK(N == 10, "10 rows, got %d", N);

  // ---- Every row: a story object found by its own object vtable, mixin at +28, layout +280, settled cells; each once in kRules.
  const uint32_t O = 0x40000000u;
  for (const mr::Rule& r : mr::kStoryDRows) {
    CHECK(r.page_off == 28 && r.hook == mr::Hook::MixinFill && r.pad_table, "%s: class", r.name);
    CHECK(r.cells.layout_off == 280 && r.cells.settled && r.cells.layout_via == 0 && r.cells.layout_global == 0, "%s: layout", r.name);
    CHECK((r.row.cur == mr::kMRow && r.row.count_off == mr::kMRows) || (r.col.cur == mr::kMCol && r.col.count_off == mr::kMCols),
          "%s: row or column axis", r.name);
    Env e;
    e.w[O] = r.page_vt;
    const int i = mr::Find(e, O + 28, mr::Hook::MixinFill, mr::kStoryDRows, N);
    CHECK(i >= 0 && &mr::kStoryDRows[i] == &r, "%s: Find", r.name);
    int seen = 0;
    for (int j = 0; j < mr::kRuleCount; ++j)
      seen += mr::kRules[j].page_vt == r.page_vt && mr::kRules[j].page_off == r.page_off && mr::kRules[j].hook == r.hook;
    CHECK(seen == 1, "%s: in kRules %d times", r.name, seen);
  }
  // mouse_story.h's own classes (object vtables of 0x8205D9D8 / 0x8205D160) are not taken here.
  for (const mr::Rule& r : mr::kStoryDRows) CHECK(r.page_vt != 0x8205DAB0 && r.page_vt != 0x8205D238, "%s: a mouse_story class", r.name);

  // ---- Fixed rules.
  if (const mr::Rule* r = Row("story_d_branch_rows")) {
    CHECK(!r->adapter && mr::ElementDefault(*r, 0, 0) == 357 && mr::ElementDefault(*r, 0, 1) == 368 && mr::ElementDefault(*r, 0, 2) == 379,
          "branch rows 357 / 368 / 379");
  } else CHECK(false, "story_d_branch_rows missing");
  if (const mr::Rule* r = Row("story_d_trigger_menu")) {
    CHECK(!r->adapter && mr::ElementDefault(*r, 0, 0) == 2355 && mr::ElementDefault(*r, 0, 2) == 2357, "trigger menu 2355 + k");
  } else CHECK(false, "story_d_trigger_menu missing");

  Env e;
  const mr::Reader rd = mr::Reader::Of(e);
  // ---- Group-form rows (S114 STORYREST): Moment / expression / chapter use story_groups.h (behaviour: mouse_story_groups_unit).
  {
    namespace sg = wwe2k14::mouse_rules_story_groups;
    const mr::Rule* ex = Row("story_d_expression");
    const mr::Rule* mo = Row("story_d_moment_setup");
    const mr::Rule* ch = Row("story_d_chapter");
    const mr::Rule* rp = Row("story_d_row_page");
    CHECK(ex && ex->adapter == &sg::kExpression && ex->cells.group >= 0 && ex->cells.first == 19, "expression: group form");
    CHECK(mo && mo->adapter == &sg::kMoment && mo->cells.group >= 0 && mo->cells.first == 19, "moment: record form");
    CHECK(ch && ch->adapter == &sg::kChapter && ch->cells.first == 2 && ch->row.cur == 0 && ch->col.cur == mr::kMCol,
          "chapter: columns, child 2");
    CHECK(rp && rp->adapter == &sg::kRowPage && rp->cells.group < 0, "row page: element adapter");
  }
  // ---- Trigger list: [O+428] + k, k < [O+416].
  {
    const mr::Rule& r = *Row("story_d_trigger_list");
    e.w[O + 428] = 2520, e.w[O + 416] = 4;
    CHECK(sd::TriggerListElement(rd, r, O, 0, 0) == 2520 && sd::TriggerListElement(rd, r, O, 0, 3) == 2523, "trigger list rows");
    CHECK(sd::TriggerListElement(rd, r, O, 0, 4) == -1, "trigger list past [O+416]");
    e.w[O + 428] = 0xFFFFFFFFu;
    CHECK(sd::TriggerListElement(rd, r, O, 0, 0) == -1, "trigger list base -1");
  }
  // ---- Trigger slots: line j of trigger i = [O+2268+100i+8j]; the last row 2239.
  {
    const mr::Rule& r = *Row("story_d_trigger_slots");
    e.w[O + 52] = 10;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) e.w[O + 2268 + 100 * i + 8 * j] = 3000 + 10 * i + j;
    CHECK(sd::TriggerSlotElement(rd, r, O, 0, 0) == 3000 && sd::TriggerSlotElement(rd, r, O, 0, 5) == 3012 &&
              sd::TriggerSlotElement(rd, r, O, 0, 8) == 3022,
          "trigger slot lines");
    CHECK(sd::TriggerSlotElement(rd, r, O, 0, 9) == 2239 && sd::TriggerSlotElement(rd, r, O, 0, 10) == -1, "trigger slot accept");
  }
  // ---- CAST: rows 0..5 = [O+460+68k], the last row = [O+848].
  {
    const mr::Rule& r = *Row("story_d_cast");
    e.w[O + 52] = 7, e.w[O + 848] = 777;
    const uint32_t stride = std::strcmp(g_plant, "cast_stride") == 0 ? 64 : 68;
    for (int k = 0; k < 6; ++k) e.w[O + 460 + stride * k] = 700 + k;
    for (int k = 0; k < 6; ++k) CHECK(sd::CastElement(rd, r, O, 0, k) == 700 + k, "cast row %d", k);
    CHECK(sd::CastElement(rd, r, O, 0, 6) == 777 && sd::CastElement(rd, r, O, 0, 7) == -1, "cast last row");
  }
  // ---- Speaker grid: cell 7 row + col = child 0 of group [cell].
  {
    const mr::Rule& r = *Row("story_d_speaker_grid");
    CHECK(r.col.cur == mr::kMCol && r.col.count_off == mr::kMCols, "speaker column axis");
    const uint32_t X = 0x41000000u, groups = 0x42000000u, elems = 0x43000000u;
    e.w[O + 280] = X, e.w[X + 8] = elems, e.w[X + 12] = groups, e.w[X + 24] = 900, e.w[X + 28] = 50;
    const uint32_t cell9 = O + 7192 + 24 * 9;  // row 1, col 2
    e.w[cell9] = 30, e.w[cell9 + 4] = 2;
    e.w[groups + 16 * 30 + 4] = elems + 192 * 640;
    CHECK(sd::SpeakerElement(rd, r, O, 2, 1) == 640, "speaker cell (2, 1)");
    CHECK(sd::SpeakerElement(rd, r, O, 1, 1) == -1, "speaker empty cell");
    CHECK(sd::SpeakerElement(rd, r, O, 7, 0) == -1 && sd::SpeakerElement(rd, r, O, 0, 2) == -1, "speaker out of grid");
    e.w[cell9] = 50;
    CHECK(sd::SpeakerElement(rd, r, O, 2, 1) == -1, "speaker group out of range");
  }

  std::printf("%s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
