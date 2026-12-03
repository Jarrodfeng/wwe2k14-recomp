// S114 STORYEDIT1: unit for src/mouse_rules/story_e.h and the family's rows src/mouse_rules/story_e.inc (pure: planted guest words,
// no game, no SDK). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_story_e_unit.ps1; run .\out\tools\mouse_story_e_unit.exe
// (exit 0 = all pass). Plants (each must FAIL): --plant first_swap (the match list expects record 273's rows at base 10),
// --plant sub_cursor (the list object's cursor expected from the mixin row P+48 instead of the scroller P+416).
// S114 PARTGRID plants: --plant button_far (the shared button aims at slot 6 from slot 1, not the nearer 7), --plant no_variant (state 0
// with plain rule bytes keeps sub_82A5A040's type), --plant down_word (DOWN read from the slot's UP word +8 instead of +12),
// --plant health_gauge (the health row's cell expected on the gauge, child 3, which shrinks with the value, not the track, child 1),
// --plant broken_run_ok (a builder run with an instruction the decoder does not model expected to still give the grid its 8 cells).
// The grid's tables are decoded at run time from the instructions at sub_82A5A348 (story_e.h GridTables, src\mouse_rules\ppc_stack_run.h):
// the unit plants an INVENTED builder there (PlantGridCode: its own keys and neighbour graphs, never the game's).
#include <cstdio>
#include <cstring>
#include <map>

#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace se = wwe2k14::mouse_rules_story_e;

namespace wwe2k14::mouse_mixin_page_rules {
const Rule kStoryERows[] = {
#include "../../src/mouse_rules/story_e.inc"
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
  for (const mr::Rule& r : mr::kStoryERows)
    if (std::strcmp(r.name, name) == 0) return &r;
  return nullptr;
}

// A layout X with 400 elements and records 0..299 (by index); record 272's children start at element 100, record 273's at 200.
static void PlantLayout(Env& e, uint32_t page, uint32_t X) {
  const uint32_t elems = X + 0x01000000u, recs = X + 0x02000000u;
  e.w[page + 280] = X;
  e.w[X + mr::kLayRecords] = recs;
  e.w[X + mr::kLayElems] = elems;
  e.w[X + mr::kLayRecordCount] = 300;
  e.w[X + mr::kLayElemCount] = 400;
  e.w[recs + 124 * 272 + mr::kNodeChildCount] = 40;
  e.w[recs + 124 * 272 + mr::kNodeChildren] = elems + 192 * 100;
  e.w[recs + 124 * 273 + mr::kNodeChildCount] = 40;
  e.w[recs + 124 * 273 + mr::kNodeChildren] = elems + 192 * 200;
}

// S114 PARTGRID review: an INVENTED table builder planted where the grid's builder sits (se::kGridFn; rule 1: never the game's values),
// in the instruction forms ppc_stack_run.h decodes: r30 = the object, the constants -1..8 in r14..r23, the button slots [O+400] / [O+404]
// in r24 / r25, a default key -1 stored first and replaced (the last store wins), then one stw per word of 11 records of 53 words at
// sp+304, nops to the lookup call, and the pick loop's shape after it (story_e.h GridShape). Word values: kA / kB = [O+400] / [O+404].
constexpr int kA = -100, kB = -101;
static uint32_t Li(uint32_t d, int32_t v) { return (14u << 26) | (d << 21) | (uint32_t(v) & 0xFFFFu); }
static uint32_t Addi(uint32_t d, uint32_t a, int32_t v) { return (14u << 26) | (d << 21) | (a << 16) | (uint32_t(v) & 0xFFFFu); }
static uint32_t Lwz(uint32_t d, uint32_t a, int32_t v) { return (32u << 26) | (d << 21) | (a << 16) | (uint32_t(v) & 0xFFFFu); }
static uint32_t Stw(uint32_t s, uint32_t a, int32_t v) { return (36u << 26) | (s << 21) | (a << 16) | (uint32_t(v) & 0xFFFFu); }
static uint32_t Mr(uint32_t a, uint32_t s) { return (31u << 26) | (s << 21) | (a << 16) | (s << 11) | (444u << 1); }
static uint32_t Bl(uint32_t pc, uint32_t t) { return 0x48000001u | ((t - pc) & 0x03FFFFFCu); }
constexpr uint32_t kNop = 0x60000000u, kAddR9 = (31u << 26) | (9u << 21) | (9u << 16) | (10u << 11) | (266u << 1);
// Table A (key 40, cells child 4, button child 3): slots 0 / 1 cells, 6 / 7 the button. Table B (key 43, cells child 8). Keys 50..58: empty.
static void GridRecordWords(int k, int32_t* w) {
  static const int32_t a[8][6] = {{0, 0, kA, 1, 1, 1}, {1, 1, 0, kB, 0, 0}, {-1, 3, 0, 0, 0, 0}, {-1, 3, 0, 0, 0, 0},
                                  {-1, 3, 0, 0, 0, 0}, {-1, 3, 0, 0, 0, 0}, {-1, 3, 1, 0, kA, kA}, {-1, 3, 1, 0, kB, kB}};
  static const int32_t b[8][6] = {{0, 0, 2, kA, 1, 1}, {2, 1, 3, kB, 0, 0}, {1, 0, 0, kA, 3, 3}, {3, 1, 1, kB, 2, 2},
                                  {-1, 3, 0, 0, 0, 0}, {-1, 3, 0, 0, 0, 0}, {-1, 3, 0, 2, kA, kA}, {-1, 3, 1, 3, kB, kB}};
  const int32_t head[3][5] = {{40, 4, 3, 2, 0}, {43, 8, 5, 4, 1}, {48 + k, 4, 3, 2, 0}};
  const int h = k < 2 ? k : 2;
  for (int i = 0; i < 5; ++i) w[i] = head[h][i];
  for (int s = 0; s < 8; ++s)
    for (int i = 0; i < 6; ++i) w[5 + 6 * s + i] = k == 0 ? a[s][i] : k == 1 ? b[s][i] : (i == 0 ? -1 : i == 1 ? 3 : 0);
}
static void PlantGridCode(Env& e) {
  uint32_t pc = se::kGridFn;
  const auto put = [&](uint32_t ins) { e.w[pc] = ins, pc += 4; };
  put(Mr(30, 3));
  for (int v = -1; v <= 8; ++v) put(Li(uint32_t(15 + v), v));  // r14 = -1 .. r23 = 8
  put(Lwz(24, 30, 400)), put(Lwz(25, 30, 404));
  put(Stw(14, 1, 304));  // record 0's key: a default -1 first (replaced below)
  for (int k = 0; k < 11; ++k) {
    int32_t w[53];
    GridRecordWords(k, w);
    put(Li(11, w[0]));
    for (int i = 0; i < 53; ++i) {
      const uint32_t reg = i == 0 ? 11u : w[i] == kA ? 24u : w[i] == kB ? 25u : uint32_t(15 + w[i]);
      put(Stw(reg, 1, 304 + 212 * k + 4 * i));
    }
  }
  while (pc < se::kGridLookupCall) put(kNop);
  put(Bl(pc, 0x822BB808u)), put(Lwz(10, 3, 52)), put(Addi(11, 1, 304)), put(Lwz(9, 0 + 11, 0));
  put(kNop), put(kNop), put(kNop), put(Addi(11, 11, 212)), put((10u << 26) | (6u << 23) | (31u << 16) | 11u);
}

// S114 PARTGRID: the grid page O (0x8205ACB8) with its story match record (type 1, state 1), the type table (type 0 -> key 40, type 2 ->
// key 43), the planted builder above, and the layout tree: record 274 child 4 -> record 234 (cells 200 / 201, button child 3 = 203); cell 200
// -> record 219, sets 300..302 with set 2 shown -> record 213, frame 400; cell 201 -> record 222, set 500 shown -> record 204, frame 600;
// child 8 -> record 230.
static uint32_t GridRecord() { return 0x51000000u + 21248u; }  // s + 21248 + 4112 x entry 0 (sub_82A271F0)
static void PlantGrid(Env& e, uint32_t O, uint32_t X) {
  e.w[O] = 0x8205ACB8u, e.w[O + 280] = X, e.w[O + 288] = 274, e.w[O + 400] = 6, e.w[O + 404] = 7, e.w[O + 408] = 1, e.w[O + 420] = 1;
  e.w[O + 1148] = 0, e.w[O + 28 + mr::kMPadSlot] = 0;
  const uint32_t pad[4] = {1, 8, 2, 4};  // the pad table's row 0: up, right, down, left (0x8200F510)
  for (uint32_t i = 0; i < 4; ++i) e.w[mr::kPadTable + 4 * i] = pad[i];
  e.w[0x839295CCu] = 0x50000000u, e.w[0x50000000u + 40] = 0x51000000u;  // the story data S (sub_82A266C0)
  e.w[0x51000000u + 88] = 0, e.w[0x51000000u + 1248] = 0;               // link 0 -> entry 0 (u16 words)
  e.w[GridRecord() + 8] = 1u << 16, e.w[GridRecord() + 708] = 0;         // type 1; rule bytes 0 (sub_822CF028 holds)
  e.w[0x836F2C1Cu] = 0x52000000u, e.w[0x52000000u + 52] = 40, e.w[0x52000000u + 88 * 2 + 52] = 43;
  PlantGridCode(e);
  const uint32_t E = X + 0x01000000u, Rb = X + 0x02000000u;
  e.w[X + mr::kLayRecords] = Rb, e.w[X + mr::kLayElems] = E, e.w[X + mr::kLayRecordCount] = 300, e.w[X + mr::kLayElemCount] = 1000;
  const auto node = [&](uint32_t key, uint32_t first, uint32_t count) {
    e.w[Rb + 124 * key + mr::kNodeChildCount] = count, e.w[Rb + 124 * key + mr::kNodeChildren] = E + 192 * first;
  };
  const auto link = [&](uint32_t el, uint32_t key) { e.w[E + 192 * el + 140] = Rb + 124 * key; };
  node(274, 100, 12);
  link(104, 234), node(234, 200, 4);
  link(108, 230), node(230, 700, 6);
  link(200, 219), node(219, 300, 3);
  e.w[E + 192 * 300 + 144] = 1, e.w[E + 192 * 301 + 144] = 1, e.w[E + 192 * 302 + 144] = 0;
  link(302, 213), node(213, 400, 10);
  link(201, 222), node(222, 500, 3);
  e.w[E + 192 * 500 + 144] = 0, e.w[E + 192 * 501 + 144] = 1, e.w[E + 192 * 502 + 144] = 1;
  link(500, 204), node(204, 600, 27);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  const int N = int(sizeof(mr::kStoryERows) / sizeof(mr::kStoryERows[0]));
  CHECK(N == 4, "4 rows, got %d", N);

  // ---- Every row: a story object found by its own object vtable, mixin at +28, layout +280, settled cells, each once in kRules; the
  // STORYEDIT1 rows hold only in page state [page+408] == 0, the PARTGRID rows have no gate (their post-moves read no state word).
  for (const mr::Rule& r : mr::kStoryERows) {
    const bool gated = std::strncmp(r.name, "story_e_match", 13) == 0;
    CHECK(r.page_off == 28 && r.hook == mr::Hook::MixinFill && r.pad_table, "%s: class", r.name);
    CHECK(r.row.cur == mr::kMRow && r.col.cur == 0, "%s: row axis only", r.name);
    CHECK(r.cells.layout_off == 280 && r.cells.first == 0 && r.cells.settled && r.cells.group < 0, "%s: cells", r.name);
    CHECK(gated ? (r.gate_off == 408 && r.gate_states == 1ull) : (r.gate_off == 0 && r.gate_states == 0ull), "%s: gate", r.name);
    CHECK(r.adapter && r.adapter->element, "%s: element adapter", r.name);
    int seen = 0;
    for (int j = 0; j < mr::kRuleCount; ++j)
      seen += mr::kRules[j].page_vt == r.page_vt && mr::kRules[j].page_off == r.page_off && mr::kRules[j].hook == r.hook;
    CHECK(seen == 1, "%s: in kRules %d times", r.name, seen);
    Env e;
    const uint32_t P = 0x40000000u;
    e.w[P] = r.page_vt;
    for (uint32_t s = 0; s < 3; ++s) {
      e.w[P + 408] = s;
      const int i = mr::Find(e, P + 28, mr::Hook::MixinFill, mr::kStoryERows, N);
      CHECK((s == 0 || !gated) == (i >= 0 && &mr::kStoryERows[i] == &r), "%s: Find in state %u -> %d", r.name, s, i);
    }
  }

  // ---- story_e_match_list (0x8205B7C8): row k = child 10 / 11 + k of record 272 / 273.
  if (const mr::Rule* r = Row("story_e_match_list")) {
    CHECK(r->page_vt == 0x8205B7C8u && r->row.count_off == mr::kMRows && r->adapter == &se::kMatchList, "match list: vt / count / adapter");
    Env e;
    const uint32_t O = 0x40000000u;
    PlantLayout(e, O, 0x41000000u);
    const mr::Reader rd = mr::Reader::Of(e);
    auto el = [&](int row) { return r->adapter->element(rd, *r, O, 0, row); };
    e.w[O + 288] = 272;  // story byte 255: base 10
    CHECK(el(0) == 110 && el(7) == 117, "match list 272: rows 110..117, got %d / %d", el(0), el(7));
    CHECK(el(8) == -1 && el(-1) == -1, "match list: row 8 / -1 none");
    e.w[O + 288] = 273;  // story byte != 255: base 11
    const int want0 = std::strcmp(g_plant, "first_swap") == 0 ? 210 : 211;
    CHECK(el(0) == want0 && el(7) == 218, "match list 273: rows 211..218, got %d / %d (want %d)", el(0), el(7), want0);
    e.w[O + 288] = 5;
    CHECK(el(0) == -1, "match list: another key none");
    e.w[O + 288] = 272;
    e.w[0x41000000u + mr::kLayById] = 1;  // the id remap: refused (story_groups Layout)
    e.w[0x41000000u + mr::kLayRemap] = 1;
    CHECK(el(0) == -1, "match list: remap layout refused");
  } else CHECK(false, "story_e_match_list missing");

  // ---- story_e_match_sublist (0x8205B668): cursor [P+416], rows min(shown, total, 13, total - scroll), row k = child 19 / 20 + k.
  if (const mr::Rule* r = Row("story_e_match_sublist")) {
    CHECK(r->page_vt == 0x8205B668u && r->adapter == &se::kSubList && r->adapter->cursor && r->adapter->count, "sublist: vt / adapter");
    CHECK(!r->row.wrap_off && !r->row.wrap_fixed, "sublist: no wrap (a direct walk)");
    Env e;
    const uint32_t P = 0x40000000u, mix = P + 28;
    PlantLayout(e, P, 0x41000000u);
    const mr::Reader rd = mr::Reader::Of(e);
    e.w[P + 48] = 0;   // the mixin row stays 0 (rows word 1: sub_82A6D090)
    e.w[P + 416] = 4;  // the scroller's cursor
    e.w[P + 424] = 272;  // shown (sub_82A6D090 +9C)
    e.w[P + 428] = 9;    // total
    const int wantCur = std::strcmp(g_plant, "sub_cursor") == 0 ? 0 : 4;
    CHECK(r->adapter->cursor(rd, *r, mix, false) == wantCur, "sublist cursor [P+416] = 4, got %d (want %d)",
          r->adapter->cursor(rd, *r, mix, false), wantCur);
    CHECK(r->adapter->count(rd, *r, mix, false) == 9, "sublist count min(272, 9) = 9, got %d", r->adapter->count(rd, *r, mix, false));
    e.w[P + 428] = 30;
    CHECK(r->adapter->count(rd, *r, mix, false) == 13, "sublist count capped at 13");
    e.w[P + 420] = 25;
    CHECK(r->adapter->count(rd, *r, mix, false) == 5, "sublist count total - scroll = 5");
    e.w[P + 420] = 0;
    e.w[P + 428] = 9;
    auto el = [&](int row) { return r->adapter->element(rd, *r, P, 0, row); };
    e.w[P + 288] = 272;
    CHECK(el(0) == 119 && el(8) == 127 && el(9) == -1, "sublist 272: rows 119..127, row 9 none (got %d / %d / %d)", el(0), el(8), el(9));
    e.w[P + 288] = 273;
    CHECK(el(0) == 220 && el(8) == 228, "sublist 273: rows 220..228 (got %d / %d)", el(0), el(8));
  } else CHECK(false, "story_e_match_sublist missing");

  // ---- S114 PARTGRID: story_e_part_grid (0x8205ACB8): cursor [O+1148], 8 slots, the move table of sub_82A5A348 (nav), the cell frames.
  if (const mr::Rule* r = Row("story_e_part_grid")) {
    CHECK(r->page_vt == 0x8205ACB8u && r->adapter == &se::kPartGrid && r->row.fixed == 8 && !r->row.count_off, "grid: vt / adapter / 8");
    CHECK(r->adapter->cursor && r->adapter->count && r->adapter->target && r->adapter->nav, "grid: cursor / count / target / nav");
    Env e;
    const uint32_t O = 0x40000000u, mix = O + 28, X = 0x41000000u;
    PlantGrid(e, O, X);
    const mr::Reader rd = mr::Reader::Of(e);
    se::ForgetGridTables();  // the tables are read from this Env's planted builder
    // The run-time decode of the planted builder: 11 records, the last store of the key wins (40, not the default -1), the button
    // words stay page fields [O+400] / [O+404].
    const se::GridTable* all = se::GridTables(rd);
    CHECK(all && all[0].key() == 40 && all[1].key() == 43 && all[10].key() == 58 && all[0].cells_child() == 4 && all[0].button_child() == 3,
          "grid: decoded 11 records, keys 40 / 43 / .. 58, record 0 child 4 / button 3");
    CHECK(all && all[0].slot(0, 2).field == 400 && all[0].slot(1, 3).field == 404 && all[0].slot(0, 3).field == 0 && all[0].slot(0, 3).v == 1,
          "grid: slot words: up of slot 0 = [O+400], down of slot 1 = [O+404], down of slot 0 = 1");
    // Story record type 1, page state 1 (no variant): sub_82A5A040(1) = 0 -> key [types + 88 x 0 + 52] = 40.
    CHECK(r->adapter->count(rd, *r, mix, false) == 8 && r->adapter->cursor(rd, *r, mix, false) == 0, "grid: count 8, cursor [O+1148] 0");
    CHECK(se::GridOf(rd, O) && se::GridOf(rd, O)->key() == 40, "grid: type 1 in state 1 -> key 40");
    auto nav = [&](int row, int dir) { return r->adapter->nav(rd, *r, mix, row, dir); };
    CHECK(nav(0, 0) == 6 && nav(0, 1) == 1 && nav(0, 2) == 1 && nav(0, 3) == 1, "grid table A slot 0: up 6 ([O+400]), right 1, down 1, left 1");
    CHECK(nav(1, 0) == 0 && nav(1, 2) == 7 && nav(6, 0) == 1 && nav(6, 3) == 6 && nav(7, 2) == 0, "grid table A: 1 up 0 / down 7, 6 up 1 / left 6, 7 down 0");
    auto el = [&](int row) { return r->adapter->element(rd, *r, O, 0, row); };
    CHECK(el(0) == 400 && el(1) == 600, "grid: slot 0 = the shown set's frame 400, slot 1 = 600 (got %d / %d)", el(0), el(1));
    CHECK(el(2) == -1 && el(5) == -1 && el(8) == -1, "grid: empty slots 2..5 and slot 8 none");
    CHECK(el(6) == 203 && el(7) == 203, "grid: slots 6 / 7 = the button child 3 = 203 (got %d / %d)", el(6), el(7));
    e.w[X + 0x01000000u + 192 * 302 + 144] = 1;  // every set hidden: no frame
    CHECK(el(0) == -1, "grid: a cell with no shown set has no box");
    e.w[X + 0x01000000u + 192 * 302 + 144] = 0;
    // The walk: from slot 1 to 6 the first press is UP (1 -> up 0 -> up 6); to 7 it is DOWN; to 0 the core presses UP (the pad row).
    e.w[O + 1148] = 1;
    CHECK(mr::NavDir(e, *r, mix, 1, 6, 8) == 0 && mr::NavDir(e, *r, mix, 1, 7, 8) == 2, "grid: 1 -> 6 UP first, 1 -> 7 DOWN");
    bool arrived = false;
    const uint32_t bits = mr::Next(e, *r, mix, mr::Want{true, true, -1, 0}, arrived);
    CHECK(bits == mr::kUp && !arrived, "grid: Next from 1 to 0 presses UP (got 0x%X)", bits);
    // A click on the shared button element aims at the nearer button slot.
    const int far = std::strcmp(g_plant, "button_far") == 0 ? 6 : 7;
    CHECK(r->adapter->target(rd, *r, mix, 0, 6, false) == far, "grid: from slot 1 the button aims at 7 (want %d)", far);
    e.w[O + 1148] = 0;
    CHECK(r->adapter->target(rd, *r, mix, 0, 7, false) == 6 && r->adapter->target(rd, *r, mix, 0, 2, false) == 2,
          "grid: from slot 0 the button aims at 6; a plain slot is itself");
    // State 0 with plain rule bytes at record + 700: sub_82A59F68(1) = 2 -> key 43 (table B slot 0: up 2, down [O+400] = 6).
    e.w[O + 408] = 0;
    const int wantKey = std::strcmp(g_plant, "no_variant") == 0 ? 40 : 43;
    CHECK(se::GridOf(rd, O) && se::GridOf(rd, O)->key() == wantKey, "grid: state 0, plain bytes -> key 43 (want %d)", wantKey);
    const int wantDown = std::strcmp(g_plant, "down_word") == 0 ? 2 : 6;
    CHECK(nav(0, 2) == wantDown && nav(0, 0) == 2, "grid table B: slot 0 down = word +12 = 6 (want %d), up 2", wantDown);
    e.w[GridRecord() + 708] = 0x01000000u;  // byte +0 of the rule bytes set: sub_822CF028 false -> no variant
    CHECK(se::GridOf(rd, O) && se::GridOf(rd, O)->key() == 40, "grid: state 0, byte +0 set -> key 40");
    e.w[GridRecord() + 708] = 0;
    // No cells: a Rumble type held in [O+420], a type of no table (key 12), a type out of range.
    e.w[O + 420] = 21;
    CHECK(r->adapter->count(rd, *r, mix, false) == 0 && nav(0, 0) == -1, "grid: Rumble -> no cells");
    e.w[O + 420] = 1;
    e.w[0x52000000u + 88 * 2 + 52] = 12;
    CHECK(r->adapter->count(rd, *r, mix, false) == 0, "grid: key 12 (no table) -> no cells");
    e.w[0x52000000u + 88 * 2 + 52] = 43;
    e.w[GridRecord() + 8] = 200u << 16;
    CHECK(r->adapter->count(rd, *r, mix, false) == 0, "grid: type 200 -> no cells");
    e.w[GridRecord() + 8] = 1u << 16, e.w[O + 408] = 1;
    // Fail closed: a builder run the decoder cannot read whole (an `add` it does not model), or a pick loop of another shape (10
    // records), gives no tables, so no cells for any type.
    const uint32_t mid = se::kGridFn + 4 * 300, bound = se::kGridLookupCall + 32, keep = e.w[mid], keepBound = e.w[bound];
    e.w[mid] = kAddR9;
    se::ForgetGridTables();
    const int wantBroken = std::strcmp(g_plant, "broken_run_ok") == 0 ? 8 : 0;
    CHECK(r->adapter->count(rd, *r, mix, false) == wantBroken && !se::GridTables(rd), "grid: a broken run -> no tables, no cells (want %d)",
          wantBroken);
    e.w[mid] = keep, e.w[bound] = keepBound - 1;
    se::ForgetGridTables();
    CHECK(!se::GridTables(rd) && r->adapter->count(rd, *r, mix, false) == 0, "grid: a pick loop of 10 records -> no tables, no cells");
    e.w[bound] = keepBound;
    se::ForgetGridTables();
    CHECK(r->adapter->count(rd, *r, mix, false) == 8, "grid: the run restored -> 8 cells again");
  } else CHECK(false, "story_e_part_grid missing");

  // ---- S114 PARTGRID: story_e_health (0x8205AE18): 4 rows, value bytes [O+416+k] 0..100, cell = bar = the track of set 4 + k.
  if (const mr::Rule* r = Row("story_e_health")) {
    CHECK(r->page_vt == 0x8205AE18u && r->adapter == &se::kHealth && r->row.count_off == mr::kMRows, "health: vt / adapter / rows word");
    CHECK(r->value.word == 416 && r->value.size == 1 && r->value.word_step == 1 && r->value.min == 0 && r->value.max == 100 &&
              r->value.bar >= 0 && r->value.left < 0 && r->value.right < 0 && r->value.rows == 0xFull,
          "health: value bytes [O+416+k] 0..100, a bar, no arrows");
    Env e;
    const uint32_t O = 0x40000000u, X = 0x41000000u, E = X + 0x01000000u, Rb = X + 0x02000000u;
    e.w[O] = 0x8205AE18u, e.w[O + 280] = X;
    e.w[X + mr::kLayRecords] = Rb, e.w[X + mr::kLayElems] = E, e.w[X + mr::kLayRecordCount] = 300, e.w[X + mr::kLayElemCount] = 4000;
    e.w[E + 192 * 3057 + 140] = Rb + 124 * 196;  // health_Set -> record 196, children 2197..2216
    e.w[Rb + 124 * 196 + mr::kNodeChildCount] = 20, e.w[Rb + 124 * 196 + mr::kNodeChildren] = E + 192 * 2197;
    for (uint32_t k = 0; k < 4; ++k) {  // child 4 + k (element 2201 + k) -> record 197 + k, children 2181 + 4k .. (4)
      e.w[E + 192 * (2201 + k) + 140] = Rb + 124 * (197 + k);
      e.w[Rb + 124 * (197 + k) + mr::kNodeChildCount] = 4, e.w[Rb + 124 * (197 + k) + mr::kNodeChildren] = E + 192 * (2181 + 4 * k);
    }
    const mr::Reader rd = mr::Reader::Of(e);
    const int track = std::strcmp(g_plant, "health_gauge") == 0 ? 2184 : 2182;
    CHECK(r->adapter->element(rd, *r, O, 0, 0) == track && r->adapter->element(rd, *r, O, 0, 3) == 2194,
          "health: row 0 = the track 2182 (want %d), row 3 = 2194", track);
    CHECK(r->adapter->value_element(rd, *r, O, 0, 2, mr::kValuePartBar) == 2190 &&
              r->adapter->value_element(rd, *r, O, 0, 2, mr::kValuePartLeft) == -1 &&
              r->adapter->value_element(rd, *r, O, 0, 2, mr::kValuePartRight) == -1,
          "health: the bar is the track, no arrows");
    CHECK(r->adapter->element(rd, *r, O, 0, 4) == -1 && r->adapter->element(rd, *r, O, 0, -1) == -1, "health: rows 4 / -1 none");
    e.w[O + 416] = 0x2A000000u;  // row 0's byte 42
    int v = -1;
    CHECK(mr::ValueNow(e, *r, O, 0, v) && v == 42, "health: row 0 value 42 (got %d)", v);
  } else CHECK(false, "story_e_health missing");

  if (g_fail) {
    std::printf("mouse_story_e_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_story_e_unit: all pass\n");
  return 0;
}
