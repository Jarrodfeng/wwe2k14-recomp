// S114 MS_FRONTEND: unit for src/mouse_rules/frontend.h and the family's rows src/mouse_rules/frontend.inc (pure: planted guest words,
// no game, no SDK). Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_frontend_unit.ps1; run out\tools\mouse_frontend_unit.exe
// (exit 0 = all pass).
#include <cstdio>
#include <cstring>
#include <map>
#include <string_view>

#include "../../src/mouse_mixin_page_rules.h"
#include "../../src/mouse_rules/frontend.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace mf = wwe2k14::mouse_frontend;

namespace wwe2k14::mouse_mixin_page_rules {
const Rule kFrontendRows[] = {
#include "../../src/mouse_rules/frontend.inc"
};
}  // namespace wwe2k14::mouse_mixin_page_rules

static int g_fail = 0;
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

// The game's keyboard cursor move (review, S114): the widget's generic move asks the cell one step away, then the keyboard model's
// setter sub_82933218 decides where the cursor goes. A step that stays inside the current key goes on until the next key (wide
// keys); in the clamp modes (its config word +88 == 1 with the kind word +16 in 1 / 2 / 4 / 16 / 32) a sideways step onto key 54 /
// 42 goes on to column 2 / 12, and (kind 1 / 2 / 4 / 32 only) a step down / up onto 42 / 54 to column 2 / 12; row 4 is never
// entered in the modes KeyReachable names (the walk is never asked to: its targets there are refused).
static bool GameMove(int& row, int& col, int dir, uint32_t kind, uint32_t flag) {
  const int rr = row + (dir == 2) - (dir == 0), rc = col + (dir == 1) - (dir == 3);
  if (rr < 0 || rr >= mf::kGridRows || rc < 0 || rc >= mf::kGridCols) return false;  // the walk never presses across an edge
  const bool listed = kind == 1 || kind == 2 || kind == 4 || kind == 32;
  const int req = mf::kGrid[rr][rc];
  if (mf::kGrid[row][col] == req && col != rc) {  // inside the current key: on to the next key
    const int step = rc > col ? 1 : -1;
    do {
      col += step;
      col = col < 0 ? mf::kGridCols - 1 : col >= mf::kGridCols ? 0 : col;
    } while (mf::kGrid[row][col] == req);
  } else {
    col = rc;
    if (flag == 1 && (listed || kind == 16)) {
      if (mf::kGrid[row][col] == 54) col = 2;
      if (mf::kGrid[row][col] == 42) col = 12;
    }
  }
  if (rr != row) {  // (no key spans two rows: the model's same-key row loop never runs)
    if (rr == 4 && (kind == 16 || (flag == 1 && listed))) return false;
    row = rr;
    if (kind != 16 && flag == 1 && listed) {
      if (mf::kGrid[row][col] == 54) col = 12;
      if (mf::kGrid[row][col] == 42) col = 2;
    }
  }
  return true;
}

static int RowIndex(const char* name) {
  const int n = int(sizeof(mr::kFrontendRows) / sizeof(mr::kFrontendRows[0]));
  for (int i = 0; i < n; ++i)
    if (std::strcmp(mr::kFrontendRows[i].name, name) == 0) return i;
  return -1;
}

int main() {
  const mr::Rule* T = mr::kFrontendRows;
  const int N = int(sizeof(mr::kFrontendRows) / sizeof(mr::kFrontendRows[0]));
  CHECK(N == 4, "4 rows, got %d", N);

  // ---- The YES / NO row: the box class, its mixin's column words, labels 146 + k of [box + 1960], gated on kinds 2 / 3.
  const int yi = RowIndex("message_box_yesno");
  CHECK(yi >= 0, "the YES / NO row is missing");
  if (yi >= 0) {
    const mr::Rule& Y = T[yi];
    CHECK(Y.page_vt == 0x82047548 && Y.page_off == 28 && Y.row.cur == 0 && Y.col.cur == mr::kMCol && Y.col.count_off == mr::kMCols &&
              Y.col.wrap_off == mr::kMColWrap && Y.col.on_off == mr::kMColOn && Y.pad_table,
          "YES / NO row: class and column words");
    CHECK(Y.cells.layout_off == 1960 && Y.cells.first == 146 && Y.cells.col_step == 1 && Y.cells.row_step == 0 && Y.cells.settled &&
              Y.cells.band_first == -1 && Y.cells.layout_via == 0,
          "YES / NO row: cells");
    CHECK(Y.gate_off == 1800 && Y.gate_states == ((1ull << 2) | (1ull << 3)), "YES / NO row: gate on the kind");
    // Find: a box of kind 2 / 3 takes the row; kinds 0 / 4 / 5 / 6 do not.
    Env e;
    const uint32_t box = 0x40000000u, m = box + 28;
    e.w[box] = 0x82047548;
    for (uint32_t kind = 0; kind < 8; ++kind) {
      e.w[box + 1800] = kind;
      const int i = mr::Find(e, m, mr::Hook::MixinFill, T, N);
      CHECK((i == yi) == (kind == 2 || kind == 3), "kind %u: Find %d", kind, i);
    }
    // The cells: two buttons (cols from the count word +40 = box +68), one row; button k's label element 146 + k.
    e.w[box + 1800] = 2, e.w[m + mr::kMCols] = 2;
    CHECK(mr::AskShown(e, Y, m, true) == 2 && mr::ElementDefault(Y, 1, 0) == 147, "YES / NO cells");
  }

  // ---- S114 SMALLS: the OK-only row: the box class, no axis, the whole screen = A, gated on kinds 0 / 1 (2..7 are other rows' or none).
  const int oi = RowIndex("message_box_ok");
  CHECK(oi >= 0, "the OK-only row is missing");
  if (oi >= 0) {
    const mr::Rule& O = T[oi];
    CHECK(O.page_vt == 0x82047548 && O.page_off == 28 && O.row.cur == 0 && O.col.cur == 0 && O.pad_table && O.whole_screen &&
              !O.accept_elsewhere && O.cells.first < 0 && !O.cells.settled,
          "OK-only row: class, no axis, whole screen");
    CHECK(O.gate_off == 1800 && O.gate_states == ((1ull << 0) | (1ull << 1)), "OK-only row: gate on kinds 0 / 1");
    Env e;
    const uint32_t box = 0x40000000u, m = box + 28;
    e.w[box] = 0x82047548;
    for (uint32_t kind = 0; kind < 8; ++kind) {
      e.w[box + 1800] = kind;
      const int i = mr::Find(e, m, mr::Hook::MixinFill, T, N);
      CHECK((i == oi) == (kind <= 1), "OK-only row: kind %u: Find %d", kind, i);
    }
  }

  // ---- The host rows: no axis, no cell; no row shares an ungated class with a shipped row.
  for (const char* n : {"frontend_keyboard", "frontend_controls_help"}) {
    const int i = RowIndex(n);
    CHECK(i >= 0 && T[i].row.cur == 0 && T[i].col.cur == 0 && T[i].cells.first < 0 && !T[i].cells.settled, "%s: host row", n);
  }
  for (int i = 0; i < N; ++i)
    for (int j = 0; j < mr::kRuleCount; ++j)
      // S114 MOUSECORE: kRules includes frontend.inc itself, so a row is skipped against its own copy (same name and class).
      CHECK((std::string_view(T[i].name) == mr::kRules[j].name && T[i].page_vt == mr::kRules[j].page_vt) ||
                !(T[i].page_vt == mr::kRules[j].page_vt && T[i].gate_states == 0 && mr::kRules[j].gate_states == 0),
            "%s shares an ungated class with %s", T[i].name, mr::kRules[j].name);
  {
    Env e;
    e.w[0x40100000u] = 0x82048B70;
    CHECK(mr::Find(e, 0x40100000u, mr::Hook::MixinFill, T, N) == RowIndex("frontend_keyboard"), "the keyboard widget is its own mixin");
    e.w[0x40200000u] = 0x8203C370;
    CHECK(mr::Find(e, 0x40200000u + 44, mr::Hook::MixinFill, T, N) == RowIndex("frontend_controls_help"), "the CONTROLS mixin at +44");
  }

  // ---- The keyboard's elements (sub_8292E860's rule against /MLYE/SKYL p40/7000: tools\menus\help_data.py --keyboard).
  CHECK(mf::KeyText(1) == 37 && mf::KeyText(2) == 39 && mf::KeyText(13) == 61 && mf::KeyText(14) == 63 && mf::KeyText(15) == 65 &&
            mf::KeyText(16) == 67 && mf::KeyText(28) == 91 && mf::KeyText(30) == 96 && mf::KeyText(40) == 116 &&
            mf::KeyText(43) == 128 && mf::KeyText(53) == 148 && mf::KeyText(55) == 156 && mf::KeyText(56) == 158,
        "key text elements");
  CHECK(mf::KeyOfElement(36) == 1 && mf::KeyOfElement(38) == 2 && mf::KeyOfElement(62) == 14 && mf::KeyOfElement(92) == 29 &&
            mf::KeyOfElement(94) == 29 && mf::KeyOfElement(95) == 30 && mf::KeyOfElement(117) == 41 && mf::KeyOfElement(119) == 41 &&
            mf::KeyOfElement(120) == 42 && mf::KeyOfElement(126) == 42 && mf::KeyOfElement(149) == 54 && mf::KeyOfElement(154) == 54 &&
            mf::KeyOfElement(155) == 55 && mf::KeyOfElement(158) == 56,
        "elements to keys");
  CHECK(mf::KeyOfElement(35) == 0 && mf::KeyOfElement(159) == 0 && mf::KeyOfElement(10) == 0, "non-key elements");
  for (int k = 1; k <= mf::kKeys; ++k) {
    bool on = false;
    for (auto& row : mf::kGrid)
      for (int v : row) on |= v == k;
    CHECK(on, "key %d not on the grid", k);
  }

  // ---- The walk: from every cell to every key, on a plain grid move (one cell a press, clamped), it lands within the budget.
  for (int target = 1; target <= mf::kKeys; ++target)
    for (int r0 = 0; r0 < mf::kGridRows; ++r0)
      for (int c0 = 0; c0 < mf::kGridCols; ++c0) {
        int r = r0, c = c0, n = 0;
        mf::KbdMove m;
        for (;;) {
          m = mf::KbdNext(r, c, target, true);
          if (m.done || ++n > mf::kMaxKeyPresses) break;
          if (m.dir == 0) r = r > 0 ? r - 1 : r;
          if (m.dir == 2) r = r < mf::kGridRows - 1 ? r + 1 : r;
          if (m.dir == 1) c = c < mf::kGridCols - 1 ? c + 1 : c;
          if (m.dir == 3) c = c > 0 ? c - 1 : c;
        }
        CHECK(m.done && m.accept && mf::kGrid[r][c] == target, "walk (%d,%d) -> key %d: at (%d,%d) after %d", r0, c0, target, r, c, n);
      }
  CHECK(!mf::KbdNext(1, 5, mf::kGrid[1][5], false).accept && mf::KbdNext(1, 5, mf::kGrid[1][5], false).done, "a hover on the key: no A");
  CHECK(mf::KbdNext(7, 0, 3, true).done && !mf::KbdNext(7, 0, 3, true).accept, "off the grid: nothing");

  // ---- The walk on the game's own move (sub_82933218: wide keys skip, the clamp modes): every key the mode lets the cursor land
  // on is reached from every cell the cursor can be on, within the budget; the keys it never lands on are no target (KeyReachable).
  struct Mode {
    uint32_t kind, flag;
  };
  for (const Mode md : {Mode{0, 0}, Mode{8, 1}, Mode{1, 1}, Mode{2, 1}, Mode{4, 1}, Mode{32, 1}, Mode{16, 0}, Mode{16, 1}}) {
    const bool listed = md.kind == 1 || md.kind == 2 || md.kind == 4 || md.kind == 32;
    const bool no_row4 = md.kind == 16 || (md.flag == 1 && listed), no_ends = md.flag == 1 && (listed || md.kind == 16);
    for (int k = 1; k <= mf::kKeys; ++k) {
      const bool want = !(no_row4 && (k == 55 || k == 56)) && !(no_ends && (k == 42 || k == 54));
      CHECK(mf::KeyReachable(k, md.kind, md.flag) == want, "mode %u/%u: key %d reachable %d", md.kind, md.flag, k,
            int(mf::KeyReachable(k, md.kind, md.flag)));
    }
    for (int target = 1; target <= mf::kKeys; ++target) {
      if (!mf::KeyReachable(target, md.kind, md.flag)) continue;
      for (int r0 = 0; r0 < mf::kGridRows; ++r0)
        for (int c0 = 0; c0 < mf::kGridCols; ++c0) {
          if (r0 == 4 && no_row4) continue;  // the cursor is never on row 4 there
          int r = r0, c = c0, n = 0;
          bool moved = true;
          mf::KbdMove m;
          for (;;) {
            m = mf::KbdNext(r, c, target, true);
            if (m.done || ++n > mf::kMaxKeyPresses) break;
            if (!(moved = GameMove(r, c, m.dir, md.kind, md.flag))) break;
          }
          CHECK(moved && m.done && m.accept && mf::kGrid[r][c] == target, "mode %u/%u: walk (%d,%d) -> key %d: at (%d,%d) after %d",
                md.kind, md.flag, r0, c0, target, r, c, n);
        }
    }
  }
  CHECK(mf::KeyReachable(1, 0, 0) && !mf::KeyReachable(0, 0, 0) && !mf::KeyReachable(57, 0, 0), "key range");

  // ---- Nearest key: a point between keys picks the nearer within 0.6 pitch.
  {
    mf::KeyCentre c[mf::kKeys + 1];
    for (int k = 2; k <= 13; ++k) c[k] = {100.f + 52.f * float(k - 2), 338.f, true};
    CHECK(mf::NearestKey(c, 100 + 52 * 3 + 20, 338) == 5, "between keys 5 and 6");
    CHECK(mf::NearestKey(c, 100 + 52 * 3, 338 + 40) == 0, "a pitch below the row: none");
  }

  // ---- The CONTROLS page's scroll gates.
  CHECK(!mf::CanScroll(17, 0, true) && !mf::CanScroll(30, 0, false) && mf::CanScroll(30, 0, true) && mf::CanScroll(30, 13, false) &&
            !mf::CanScroll(30, 13, true) && mf::CanScroll(30, 12, true),
        "scroll gates");

  if (g_fail) {
    std::printf("mouse_frontend_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("mouse_frontend_unit: all passed\n");
  return 0;
}
