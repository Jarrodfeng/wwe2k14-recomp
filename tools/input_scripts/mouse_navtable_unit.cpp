// S114 NAVTABLE: unit for Adapter::nav (src/mouse_mixin_page_rules.h: NavTable, NavDir, Next's row axis) on the one page found that
// moves its row by its own navigation table: the WWE Universe superstar SETTINGS page (page vt 0x82045228, mixin at +28), whose
// mixin slot 37 sub_828F1DA8 moves the row word (mixin + 20) through the 16-byte rows of 0x820450E0 (words: up, down, left, right)
// and, on row 5, toggles a flag with LEFT / RIGHT. Rows 2 and 3 sit side by side: UP / DOWN never land on row 3.
// Pure: planted guest words (the table as the image holds it, `q words 0x820450E0 28`), planted boxes keyed by (layout, element), no
// game, no SDK. The page's reaction models sub_828F1DA8 (+34..+E0 the table move; +13C..+21C the row-5 toggle).
//   mouse_navtable_unit                 run every case (exit 0 = all pass)
//   mouse_navtable_unit --plant NAME    NAME = linear (the rule's Adapter::nav taken away: the S114 UNIVBC2 linear UP / DOWN walk, which
//                                       never reaches row 3) | rows_missing (the SETTINGS row not in kRules): the checks must SEE the
//                                       plant, so it exits 1
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#define WWE2K14_MOUSE_RULES_HOST 1  // a family header's SDK code is left out of the host unit
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

static std::string g_plant;
static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

// The boxes the game drew, by (layout X, element number).
static std::map<std::pair<uint32_t, int32_t>, mr::Box> g_drawn;
struct Env {
  uint64_t frame = 100;
  bool scripted = false, busy = false;
  uint32_t Rd(uint32_t a) const { return rd(a); }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return scripted; }
  bool ScriptBusy() const { return busy; }
  mr::Box ElementBox(const mr::Rule& r, uint32_t page, int32_t element) const {
    const auto it = g_drawn.find({mr::LayoutOf(*this, r, page), element});
    return it == g_drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const { return mr::DrawnCellBox(*this, r, page, col, row); }
  mr::Box TabBox(const mr::Rule& r, uint32_t page, uint32_t, bool rb) const { return ElementBox(r, page, mr::TabElement(*this, r, page, rb)); }
  mr::Box ArrowBox(const mr::Rule& r, uint32_t page, uint32_t, bool right) const {
    return ElementBox(r, page, right ? r.cells.right_element : r.cells.left_element);
  }
};

// The game's words. The pad table row of slot 0 (0x8200F510: up, right, down, left masks) and the SETTINGS table 0x820450E0 (row k =
// 16 bytes: the up, down, left, right targets), both as the image holds them.
constexpr uint32_t kNav = 0x820450E0;
constexpr int kRows = 7;
constexpr int kTable[kRows][4] = {{6, 1, 0, 0}, {0, 2, 1, 1}, {1, 4, 3, 3}, {1, 4, 2, 2}, {2, 5, 4, 4}, {4, 6, 5, 5}, {5, 0, 6, 6}};
static void PlantWords() {
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
  for (int k = 0; k < kRows; ++k)
    for (int w = 0; w < 4; ++w) put(kNav + 16u * uint32_t(k) + 4u * uint32_t(w), uint32_t(kTable[k][w]));
}

// The page after each fill: sub_828F1DA8. The first of the slot's up (+0), down (+8), left (+12), right (+4) masks in the press word
// picks the table word 0 / 1 / 2 / 3 of the row; a target other than the row is stored (+34..+E0). Then, on row 5, a LEFT or RIGHT
// press toggles the row's flag (+13C..+21C): counted.
static int g_toggles = 0;
static bool g_frozen = false;  // the page takes no move (sub_828F1DA8 +1C: [mixin + 21892] != 0 returns before the table)
static void PageReacts(uint32_t obj) {
  const uint32_t press = rd(obj + mr::kMPressWord), slot = rd(obj + mr::kMPadSlot);
  const uint32_t row_masks = mr::kPadTable + mr::kPadRowBytes * slot;
  const uint32_t up = rd(row_masks + 0), right = rd(row_masks + 4), down = rd(row_masks + 8), left = rd(row_masks + 12);
  const int word = (press & up) ? 0 : (press & down) ? 1 : (press & left) ? 2 : (press & right) ? 3 : -1;
  const int cur = int(rd(obj + mr::kMRow));
  if (word >= 0 && !g_frozen) {
    const uint32_t t = rd(kNav + 16u * uint32_t(cur) + 4u * uint32_t(word));
    if (int(t) != cur) put(obj + mr::kMRow, t);
  }
  if (int(rd(obj + mr::kMRow)) == 5 && (press & (left | right))) ++g_toggles;
}

struct Walk {
  int fills = 0, presses = 0, accepts = 0;
  bool done = false;
};
static Walk RunFills(mr::State& s, Env& e, uint32_t obj, int max_fills) {
  Walk w;
  for (int f = 0; f < max_fills && !w.done; ++f) {
    e.frame++;
    put(obj + mr::kMPressWord, 0), put(obj + mr::kMHeldWord, 0);
    mr::NoteFill(s, e, obj);
    const mr::StepResult st = mr::Step(s, e, obj);
    put(obj + mr::kMPressWord, st.bits), put(obj + mr::kMHeldWord, st.held);
    ++w.fills;
    if ((st.bits | st.held) & (mr::kUp | mr::kDown | mr::kLeft | mr::kRight)) ++w.presses;
    if (st.bits & mr::kAccept) ++w.accepts;
    PageReacts(obj);
    w.done = st.done;
  }
  return w;
}

// The fewest presses from row a to row b on the planted table (Floyd-Warshall: not the core's breadth-first search), -1 = none.
static int g_dist[kRows][kRows];
static void Distances() {
  constexpr int kInf = 1000;
  for (int a = 0; a < kRows; ++a)
    for (int b = 0; b < kRows; ++b) g_dist[a][b] = a == b ? 0 : kInf;
  for (int a = 0; a < kRows; ++a)
    for (int w = 0; w < 4; ++w) {
      const int t = int(rd(kNav + 16u * uint32_t(a) + 4u * uint32_t(w)));
      if (t != a && t >= 0 && t < kRows) g_dist[a][t] = 1;
    }
  for (int k = 0; k < kRows; ++k)
    for (int a = 0; a < kRows; ++a)
      for (int b = 0; b < kRows; ++b)
        if (g_dist[a][k] + g_dist[k][b] < g_dist[a][b]) g_dist[a][b] = g_dist[a][k] + g_dist[k][b];
  for (int a = 0; a < kRows; ++a)
    for (int b = 0; b < kRows; ++b)
      if (g_dist[a][b] >= kInf) g_dist[a][b] = -1;
}

// kRules as the stepper sees it (planted): `linear` takes the SETTINGS row's nav away.
static mr::Rule g_rules[mr::kRuleCount];
static mr::Adapter g_linear{};
static int g_si = -1;
static void PlantTable() {
  g_si = -1;
  for (int i = 0; i < mr::kRuleCount; ++i) {
    g_rules[i] = mr::kRules[i];
    if (g_rules[i].page_vt == 0x82045228u && g_rules[i].page_off == 28 && g_plant != "rows_missing") g_si = i;
  }
  if (g_si >= 0 && g_plant == "linear" && g_rules[g_si].adapter) {
    g_linear = *g_rules[g_si].adapter;
    g_linear.nav = nullptr;
    g_rules[g_si].adapter = &g_linear;
  }
  if (g_plant == "rows_missing")
    for (int i = 0; i < mr::kRuleCount; ++i)
      if (g_rules[i].page_vt == 0x82045228u) g_rules[i].page_vt = 0;
}

static mr::Box BoxAt(float x, float y, float w, float h) { return mr::Box{x, y, x + w, y + h, true}; }
static float Cx(const mr::Box& b) { return (b.x0 + b.x1) * 0.5f; }
static float Cy(const mr::Box& b) { return (b.y0 + b.y1) * 0.5f; }

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];
  PlantWords();
  PlantTable();
  Distances();
  Env env;

  CHECK(g_si >= 0, "the SETTINGS row (page vt 0x82045228, mixin +28) not in kRules");
  if (g_si >= 0) {
    const mr::Rule& R = g_rules[g_si];
    const mr::Rule& K = mr::kRules[g_si];
    // ---- (1) the row's facts: the row axis is the mixin's +20 over +24 rows; the table answers through Adapter::nav (no target refusal).
    CHECK(K.row.cur == mr::kMRow && K.row.count_off == mr::kMRows && !K.col.cur && K.pad_table && K.cells.layout_off == 280 &&
              K.value.left == 260 && K.value.right == 261 && K.value.rows == (1ull << 5),
          "(facts) the SETTINGS row's words");
    CHECK(K.adapter && K.adapter->nav && !K.adapter->target, "(facts) the SETTINGS adapter: nav set, no target refusal");
    if (K.adapter && K.adapter->nav) {
      const mr::Reader rdr = mr::Reader::Of(env);
      static constexpr int kWordOfDir[4] = {0, 3, 1, 2};  // direction (up, right, down, left) -> the table's word (up, down, left, right)
      for (int k = 0; k < kRows; ++k)
        for (int d = 0; d < 4; ++d)
          CHECK(K.adapter->nav(rdr, K, 0, k, d) == kTable[k][kWordOfDir[d]], "(nav) row %d dir %d: %d (want %d)", k, d,
                K.adapter->nav(rdr, K, 0, k, d), kTable[k][kWordOfDir[d]]);
      CHECK(K.adapter->nav(rdr, K, 0, 7, 0) == -1 && K.adapter->nav(rdr, K, 0, -1, 0) == -1 && K.adapter->nav(rdr, K, 0, 0, 4) == -1,
            "(nav) out of range answers -1");
    }

    // The page: layout X at [page + 280]; the row plates (sub_828F0EA0's entries; rows 2 and 3 side by side) and row 5's arrows.
    const uint32_t page = 0x48000000u, obj = page + 28, X = 0x49000000u;
    put(page, 0x82045228u), put(page + 280, X);
    put(obj + mr::kMPadSlot, 0), put(obj + mr::kMRow, 0), put(obj + mr::kMRows, kRows), put(obj + mr::kMRowWrap, 1), put(obj + mr::kMRowOn, 0);
    constexpr int kPlates[kRows] = {6, 115, 196, 211, 223, 254, 262};
    mr::Box plate[kRows];
    plate[0] = BoxAt(464, 100, 672, 40), plate[1] = BoxAt(464, 150, 672, 40), plate[2] = BoxAt(464, 200, 334, 40);
    plate[3] = BoxAt(802, 200, 334, 40), plate[4] = BoxAt(464, 250, 672, 40), plate[5] = BoxAt(464, 300, 672, 40);
    plate[6] = BoxAt(464, 350, 672, 40);
    g_drawn.clear();
    for (int k = 0; k < kRows; ++k) g_drawn[{X, kPlates[k]}] = plate[k];
    g_drawn[{X, 260}] = BoxAt(400, 300, 30, 40), g_drawn[{X, 261}] = BoxAt(1150, 300, 30, 40);

    mr::State s;
    s.table = g_rules, s.table_count = mr::kRuleCount;
    CHECK(mr::NoteFill(s, env, obj) == g_si, "(page) the filled SETTINGS mixin's rule %d (want %d)", s.rule.load(), g_si);

    // ---- (2) every row pair, a click: the walk follows the table (the fewest presses), lands on the row, then A once; no toggle.
    // S114 ARROWS: row 5 is a value row (its arrows 260 / 261), so a click on its plate selects it only: no A there.
    for (int a = 0; a < kRows; ++a)
      for (int b = 0; b < kRows; ++b) {
        put(obj + mr::kMRow, uint32_t(a));
        g_toggles = 0;
        mr::NoteFill(s, env, obj);
        const bool took = mr::Click(s, env, Cx(plate[b]), Cy(plate[b]));
        const Walk w = RunFills(s, env, obj, 40);
        CHECK(took && int(rd(obj + mr::kMRow)) == b && w.accepts == (b == 5 ? 0 : 1) && w.presses == g_dist[a][b] && g_toggles == 0 && w.done,
              "(click %d -> %d) took %d, row %u, %d accepts, %d presses (want %d), %d toggles", a, b, took, rd(obj + mr::kMRow), w.accepts,
              w.presses, g_dist[a][b], g_toggles);
      }
    // ---- (3) every row pair, a hover: the same walk, no A.
    for (int a = 0; a < kRows; ++a)
      for (int b = 0; b < kRows; ++b) {
        put(obj + mr::kMRow, uint32_t(a));
        g_toggles = 0;
        mr::NoteFill(s, env, obj);
        const bool took = mr::Hover(s, env, Cx(plate[b]), Cy(plate[b]));
        const Walk w = RunFills(s, env, obj, 40);
        CHECK(took && int(rd(obj + mr::kMRow)) == b && w.accepts == 0 && w.presses == g_dist[a][b] && g_toggles == 0 && w.done,
              "(hover %d -> %d) row %u, %d accepts, %d presses (want %d), %d toggles", a, b, rd(obj + mr::kMRow), w.accepts, w.presses,
              g_dist[a][b], g_toggles);
      }
    // ---- (4) row 5's LEFT arrow: one LEFT, the row stays, its flag toggles once (S114 ARROWS: the value arrow on the cursor row).
    {
      put(obj + mr::kMRow, 5);
      g_toggles = 0;
      mr::NoteFill(s, env, obj);
      const bool took = mr::Click(s, env, 410, 320);
      const Walk w = RunFills(s, env, obj, 10);
      CHECK(took && rd(obj + mr::kMRow) == 5 && g_toggles == 1 && w.accepts == 0, "(arrow) row 5 LEFT: row %u, %d toggles, %d accepts",
            rd(obj + mr::kMRow), g_toggles, w.accepts);
    }
    // ---- (5) a row the table cannot reach (row 2's LEFT / RIGHT planted to stay): the walk to row 3 presses nothing and no A.
    if (R.adapter && R.adapter->nav) {
      put(kNav + 16u * 2 + 8, 2), put(kNav + 16u * 2 + 12, 2);
      put(obj + mr::kMRow, 0);
      g_toggles = 0;
      mr::NoteFill(s, env, obj);
      mr::Click(s, env, Cx(plate[3]), Cy(plate[3]));
      const Walk w = RunFills(s, env, obj, 40);
      CHECK(rd(obj + mr::kMRow) == 0 && w.presses == 0 && w.accepts == 0 && w.done, "(unreachable) row %u, %d presses, %d accepts",
            rd(obj + mr::kMRow), w.presses, w.accepts);
      put(kNav + 16u * 2 + 8, 3), put(kNav + 16u * 2 + 12, 3);
    }
    // ---- (6) the page takes no move (its slot 37 returns at +1C): the walk to row 3 presses up to its budget (rows + kPressSlack),
    // then ends with no A (the row never reached).
    {
      g_frozen = true;
      put(obj + mr::kMRow, 0);
      g_toggles = 0;
      mr::NoteFill(s, env, obj);
      const bool took = mr::Click(s, env, Cx(plate[3]), Cy(plate[3]));
      const Walk w = RunFills(s, env, obj, 40);
      CHECK(took && rd(obj + mr::kMRow) == 0 && w.presses == kRows + mr::kPressSlack && w.accepts == 0 && g_toggles == 0 && w.done,
            "(frozen) row %u, %d presses (want %d), %d accepts, done %d", rd(obj + mr::kMRow), w.presses, kRows + mr::kPressSlack,
            w.accepts, w.done);
      g_frozen = false;
    }
  }

  if (g_fail) {
    std::printf("mouse_navtable_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_navtable_unit: all passed\n");
  return 0;
}
