// S114 TOURNEY: unit for the titles_b family's rows (src\mouse_rules\titles_b.h / titles_b.inc): the Tournament bracket pages 9918
// (match pick, page 0x8203E658) and 9923 (entrant pick, page 0x8203E790), and the created-title row popup (page 0x8203DB30). Pure:
// planted guest words (the bracket row table 0x8203DF28's frame words, the type-0 group tables of sub_828A5C48 and the TOUL
// layout's group table, as the image / layout hold them), no game, no SDK. The drawn-box Env models the game's draw: every entrant's
// frame is drawn (sub_828A6748 +F3C..+1078), the select_* highlight only for the current cell (+3B0 / +42C).
//   mouse_titles_b_unit                  run every case (exit 0 = all pass)
//   mouse_titles_b_unit --plant NAME     NAME = no_gate (the match pick holds in every page state: the game moves it only in state 6)
//                                        | one_per_match (the match pick has one cell a match: its lower entrant is no target)
//                                        | no_half (the second half of a 16 bracket uses the first half's frames)
//                                        | highlight (the cells are the select_* highlight elements, the S114 review's finding:
//                                        only the current cell has a box): the checks must SEE the plant, so it exits 1
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace tb = wwe2k14::mouse_mixin_page_rules::titles_b_rules;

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

struct Env {
  uint32_t Rd(uint32_t a) const { return rd(a); }
};

// The game's draw: element INDEX i has a box (i, 0)..(i + 1, 1) when it is an entrant frame (drawn for every entrant) or the one
// lit highlight element (g_lit).
static int g_frame_lo = 0, g_frame_hi = -1, g_lit = -1;
struct BoxEnv {
  uint32_t Rd(uint32_t a) const { return rd(a); }
  static mr::Box At(int i) { return mr::Box{float(i), 0.f, float(i) + 1.f, 1.f, true}; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t el) const { return el == g_lit ? At(el) : mr::Box{}; }
  mr::Box IndexBox(const mr::Rule&, uint32_t, int32_t i) const {
    return (i >= g_frame_lo && i <= g_frame_hi) || i == g_lit ? At(i) : mr::Box{};
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int c, int w) { return mr::DrawnCellBox(*this, r, page, c, w); }
};

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (mr::kRules[i].name && std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

// The planted adapters.
// one_per_match: one cell a match (no entrant split): the lower entrant has no cell.
static int OnePerShown(mr::Reader r, const mr::Rule&, uint32_t obj, bool col) {
  return col ? int(int32_t(r(obj + mr::kMCols))) : tb::MatchRows(r, obj);
}
static int OnePerTarget(mr::Reader, const mr::Rule&, uint32_t, int col, int row, bool col_axis) { return col_axis ? col : row; }
static int OnePerElement(mr::Reader r, const mr::Rule&, uint32_t page, int col, int row) {
  const tb::Bracket b = tb::BracketOf(r, tb::MatchT(r, page));
  return tb::EntrantFrame(r, b, 2 * (tb::Rows(b) * col + row));
}
static int OnePerGroup(mr::Reader r, const mr::Rule&, uint32_t page, int col, int row) {
  const tb::Bracket b = tb::BracketOf(r, tb::MatchT(r, page));
  return tb::EntrantGroup(r, b, 2 * (tb::Rows(b) * col + row));
}
static const mr::Adapter kOnePer{nullptr, &tb::MatchCount, &OnePerShown, &OnePerTarget, &OnePerElement, &OnePerGroup};
// no_half: the second half of a 16 bracket takes the first half's frame word.
static int NoHalfElement(mr::Reader r, const mr::Rule&, uint32_t page, int col, int row) {
  tb::Bracket b = tb::BracketOf(r, r(page + tb::kSeatPickT));
  const int s = tb::SeatSlot(b, col, row), half = tb::kRoundSlots[b.round] / 2;
  return tb::EntrantFrame(r, b, s >= half && tb::SizeClass(b.size) == 2 ? s % half : s);
}
static const mr::Adapter kNoHalf{nullptr, nullptr, nullptr, nullptr, &NoHalfElement, &tb::SeatGroup};
// highlight: the select_* element of the slot (Gold_select: 775 + the slot), plain element cells (no group).
static int HighlightElement(mr::Reader r, const mr::Rule&, uint32_t page, int col, int row) {
  const tb::Bracket b = tb::BracketOf(r, r(page + tb::kSeatPickT));
  const int s = tb::SeatSlot(b, col, row);
  return s >= 8 ? 790 + s - 8 : 775 + s;
}
static const mr::Adapter kHighlight{nullptr, nullptr, nullptr, nullptr, &HighlightElement, nullptr};

constexpr uint32_t kPage = 0x40000000, kT = 0x50000000, kD = 0x60000000;
constexpr uint32_t kHolder = 0x70000000, kX = 0x71000000, kArr = 0x72000000, kGroups = 0x7F000000;

// The row table's frame words (+28 / +32) of rows 0..8 (q words 0x8203DF28 / 0x8203DF4C 99), the type-0 group tables of
// sub_828A5C48 used here (q words 0x8203DB90 64), and the TOUL layout's groups 41..70, 87, 92 (q layout +128).
static void PlantTables() {
  const int w[9][2] = {{0, -1}, {0, -1}, {0, -1}, {6, -1}, {14, -1}, {30, 45}, {7, -1}, {16, -1}, {-1, -1}};
  for (int i = 0; i < 9; ++i) {
    put(tb::kRowTable + tb::kRowBytes * uint32_t(i) + tb::kRowFrame, uint32_t(w[i][0]));
    put(tb::kRowTable + tb::kRowBytes * uint32_t(i) + tb::kRowFrameB, uint32_t(w[i][1]));
  }
  const int r0[16] = {41, 42, 43, 44, 45, 46, 47, 48, 56, 57, 58, 59, 60, 61, 62, 63};
  for (int s = 0; s < 16; ++s) put(0x8203DB90u + 4u * uint32_t(s), uint32_t(r0[s]));
  for (int s = 0; s < 4; ++s) put(0x8203DC28u + 4u * uint32_t(s), uint32_t(35 + s));
  put(tb::kBracketLayoutHolder, kHolder);
  put(kHolder + tb::kBracketLayoutOff, kX);
  put(kX + mr::kLayElems, kArr), put(kX + mr::kLayElemCount, 1250);
  put(kX + mr::kLayGroups, kGroups), put(kX + mr::kLayGroupCount, 124);
  const auto group = [](int g, int first, int count) {
    put(kGroups + mr::kLayGroupStride * uint32_t(g), uint32_t(count));
    put(kGroups + mr::kLayGroupStride * uint32_t(g) + 4, kArr + mr::kLayElemStride * uint32_t(first));
  };
  for (int g = 27; g <= 70; ++g) group(g, 74 + 6 * (g - 27), 6);  // KOTRx8_set_01.. / KOTRx16_setA / _setB: 6 elements each
  group(87, 507, 30);
  group(92, 775, 126);
}
// A page of vtable vt with the tournament t at page + t_off, record 2 of D: size / round / type, T+15880 = flag; mixin cursor
// (row, col) of rows x cols, both wrapping and on (sub_828AA528 / sub_828AAC38).
static void PlantBracket(uint32_t vt, uint32_t t_off, int size, int round, int type, uint32_t flag, int rows, int cols, int row,
                         int col) {
  g_mem.clear();
  PlantTables();
  put(mr::kPadTable + 0, mr::kUp), put(mr::kPadTable + 4, mr::kRight), put(mr::kPadTable + 8, mr::kDown), put(mr::kPadTable + 12, mr::kLeft);
  put(kPage, vt);
  put(kPage + t_off, kT);
  put(kT + tb::kTData, kD);
  put(kT + tb::kTMatchFlag, flag);
  put(kD + tb::kDIndex, 2u << 16);
  const uint32_t r = kD + 2 * tb::kRecordBytes;
  put(r + 4, (uint32_t(size) << 16) | uint32_t(round));
  put(r + 8, uint32_t(type) << 8);
  const uint32_t m = kPage + 28;
  put(m + mr::kMPadSlot, 0);
  put(m + mr::kMRow, uint32_t(row)), put(m + mr::kMRows, uint32_t(rows)), put(m + mr::kMRowWrap, 1), put(m + mr::kMRowOn, 1);
  put(m + mr::kMCol, uint32_t(col)), put(m + mr::kMCols, uint32_t(cols)), put(m + mr::kMColWrap, 1), put(m + mr::kMColOn, 1);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  Env e;
  BoxEnv be;
  const uint32_t m = kPage + 28;
  const int mi = RuleIndex("tourney_match_pick"), si = RuleIndex("tourney_seat_pick"), pi = RuleIndex("title_row_popup");
  CHECK(mi >= 0 && si >= 0 && pi >= 0, "titles_b rows missing (%d %d %d)", mi, si, pi);
  if (mi < 0 || si < 0 || pi < 0) return 1;
  mr::Rule match = mr::kRules[mi], seat = mr::kRules[si];
  if (g_plant == "no_gate") match.gate_states = 0;
  if (g_plant == "one_per_match") match.adapter = &kOnePer;
  if (g_plant == "no_half") seat.adapter = &kNoHalf;
  if (g_plant == "highlight") seat.adapter = &kHighlight, seat.cells.group = -1;

  // The facts of the rows: mixin +28, both axes, group-form cells of the layout [[0x839294B4] + 128].
  CHECK(match.page_off == 28 && seat.page_off == 28 && match.cells.layout_off == 128 && match.cells.layout_global == 0x839294B4u &&
            seat.cells.layout_global == 0x839294B4u && match.cells.first >= 0 && match.cells.settled &&
            match.cells.group >= 0 && match.cells.group_kind == mr::kGroupTable,
        "bracket rows' cells differ (group-form cells of [[0x839294B4] + 128], an element adapter, first >= 0)");

  // 9918, 16 entrants, round 0, type 0 (KOTR): 4 rows x 2 columns of matches (sub_828A5818 / sub_828A5948 with T+15880 = 1).
  // The page moves only in state 6 (sub_828A9DC8).
  PlantBracket(tb::kMatchPickVt, tb::kMatchPickT, 16, 0, 0, 1, 4, 2, 0, 0);
  put(kPage + tb::kMatchPickState, 5);
  CHECK(!mr::GateOpen(e, match, kPage), "the match pick holds in state 5 (the game's move gate is closed there)");
  put(kPage + tb::kMatchPickState, 6);
  CHECK(mr::GateOpen(e, match, kPage) && mr::Find(e, m) == mi, "the match pick not found in state 6");
  CHECK(mr::AskShown(e, match, m, false) == 8 && mr::AskCount(e, match, m, false) == 4, "shown / count not 8 entrants / 4 matches");
  // Screen row 3 of column 1 = the lower entrant of match 4 x 1 + 1 = 5 = slot 11: its own group (table 0x8203DB90 word 11 = 59,
  // KOTRx16_setB_04), child 0 (KingWaku: row word +28 = 0) = element #158 + 6 x 18 = #266.
  CHECK(mr::AskGroup(e, match, kPage, 1, 3) == 59 && mr::AskElement(e, match, kPage, 1, 3) == 0, "col 1 row 3 group %d child %d, want 59 / 0",
        mr::AskGroup(e, match, kPage, 1, 3), mr::AskElement(e, match, kPage, 1, 3));
  g_frame_lo = 158, g_frame_hi = 337, g_lit = 158;  // every KOTRx16 frame drawn; the current cell's highlight
  mr::Cell c = mr::Aim(be, match, m, mr::CellAt(be, match, m, 266.5f, 0.5f));
  CHECK(c.ok && c.row == 1 && c.col == 1, "the frame of slot 11 aims (%d, %d) ok %d, want match (1, 1)", c.col, c.row, int(c.ok));
  {
    mr::Want w;
    w.valid = true, w.row = c.row, w.col = c.col;
    bool arrived = false, unreachable = false;
    const uint32_t bits = mr::Next(e, match, m, w, arrived, unreachable);
    CHECK(!unreachable && bits == mr::kRight, "the first press toward (1, 1) from (0, 0) is 0x%X, want RIGHT", bits);
  }

  // 9918, 8 entrants, round 2 (the 4-entrant round), type 0: 2 matches x 1 column; slot 3 = table 0x8203DC28 word 3 (38).
  PlantBracket(tb::kMatchPickVt, tb::kMatchPickT, 8, 2, 0, 1, 2, 1, 0, 0);
  put(kPage + tb::kMatchPickState, 6);
  CHECK(mr::AskGroup(e, match, kPage, 0, 3) == 38 && mr::AskElement(e, match, kPage, 0, 3) == 0, "8-bracket semi slot 3 group %d, want 38",
        mr::AskGroup(e, match, kPage, 0, 3));

  // 9918, 16 entrants, round 2 (no rows: sub_828A5818 is 0; the column picks the match): row k stays, column 1 = match 1.
  PlantBracket(tb::kMatchPickVt, tb::kMatchPickT, 16, 2, 1, 1, 0, 2, 0, 0);
  put(kPage + tb::kMatchPickState, 6);
  c = mr::Aim(e, match, m, mr::Cell{1, 1, true});
  CHECK(c.ok && c.col == 1 && c.row == 0, "16-bracket round 2 aims (%d, %d), want (1, 0)", c.col, c.row);
  // Gold, match 1's lower entrant = slot 3 of round 2, the second half (3 >= 2): frame 45 + 3 % 2 + 16 / 2 + 8 / 2 = 58.
  CHECK(mr::AskGroup(e, match, kPage, 1, 1) == 92 && mr::AskElement(e, match, kPage, 1, 1) == 58,
        "16-bracket round 2 group %d child %d, want 92 / 58", mr::AskGroup(e, match, kPage, 1, 1), mr::AskElement(e, match, kPage, 1, 1));

  // 9923, 16 entrants, round 0, type 1 (Gold, group 92), T+15880 = 0: 8 rows x 2 columns of entrants. Col 1 row 1 = entrant 9, the
  // second half: frame 45 + 9 % 8 = 46 = #821 (Gold_waku|_17); col 0 row 2: 30 + 2 = 32.
  PlantBracket(tb::kSeatPickVt, tb::kSeatPickT, 16, 0, 1, 0, 8, 2, 0, 0);
  CHECK(mr::Find(e, m) == si, "the entrant pick not found");
  CHECK(mr::AskGroup(e, seat, kPage, 1, 1) == 92 && mr::AskElement(e, seat, kPage, 1, 1) == 46,
        "entrant pick col 1 row 1 group %d child %d, want 92 / 46", mr::AskGroup(e, seat, kPage, 1, 1), mr::AskElement(e, seat, kPage, 1, 1));
  CHECK(mr::AskElement(e, seat, kPage, 0, 2) == 32, "entrant pick col 0 row 2 child %d, want 32", mr::AskElement(e, seat, kPage, 0, 2));
  g_frame_lo = 805, g_frame_hi = 834, g_lit = 775;  // the Gold_waku frames drawn; the cursor (0, 0)'s Gold_select|_01 lit
  c = mr::Aim(be, seat, m, mr::CellAt(be, seat, m, 821.5f, 0.5f));
  CHECK(c.ok && c.col == 1 && c.row == 1, "a point on entrant 9's frame aims (%d, %d) ok %d, want (1, 1)", c.col, c.row, int(c.ok));
  // 9923, 16 entrants, round 1 (8 entrants, 4 rows x 2): entrant 6 (col 1 row 2) = 45 + 6 % 4 + 16 / 2 = 55.
  PlantBracket(tb::kSeatPickVt, tb::kSeatPickT, 16, 1, 1, 0, 4, 2, 0, 0);
  CHECK(mr::AskElement(e, seat, kPage, 1, 2) == 55, "round 1 entrant 6 child %d, want 55", mr::AskElement(e, seat, kPage, 1, 2));
  // 9923, Gold 4 (group 87, frame 6): entrant 2 of round 2 = 6 + 2 = 8.
  PlantBracket(tb::kSeatPickVt, tb::kSeatPickT, 4, 2, 1, 0, 4, 1, 0, 0);
  CHECK(mr::AskGroup(e, seat, kPage, 0, 2) == 87 && mr::AskElement(e, seat, kPage, 0, 2) == 8, "Gold 4 entrant 2 group %d child %d",
        mr::AskGroup(e, seat, kPage, 0, 2), mr::AskElement(e, seat, kPage, 0, 2));

  // A type with no 16 bracket (Tag: sub_828A5C48 answers -1) has no group.
  PlantBracket(tb::kSeatPickVt, tb::kSeatPickT, 16, 0, 2, 0, 8, 2, 0, 0);
  CHECK(mr::AskGroup(e, seat, kPage, 0, 0) < 0, "a type-2 16 bracket gave a group");

  // The row popup: found by its object vtable at the mixin - 28, 3 rows, text line 24 + k of [[page + 272] + 16].
  g_mem.clear();
  put(kPage, tb::kRowPopupVt);
  put(m + mr::kMRow, 0), put(m + mr::kMRows, 3), put(m + mr::kMRowWrap, 1), put(m + mr::kMRowOn, 1);
  put(kPage + 272, 0x70000000), put(0x70000000 + 16, 0x71000000);
  CHECK(mr::Find(e, m) == pi, "the row popup not found");
  const mr::Rule& pr = mr::kRules[pi];
  CHECK(mr::LayoutOf(e, pr, kPage) == 0x71000000u && mr::AskElement(e, pr, kPage, 0, 2) == 26, "popup layout / row 2 element wrong");

  std::printf("%s (%d fail)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
