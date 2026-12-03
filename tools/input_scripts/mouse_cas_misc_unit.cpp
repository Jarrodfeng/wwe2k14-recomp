// S114 CASMISC: the cas_misc family's rows and adapters (src\mouse_rules\cas_misc.h / .inc) on planted guest words, and the logo
// placement tool's aimed drag (S114 LOGODRAG: cas_misc.h LogoDrag / AimBits / SizePick / WheelSize; the SDK side is cas_misc_sdk.h).
// Compile only: no game, no SDK.   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_misc_unit.ps1
// `--plant no_adapter` runs the row checks on copies of the rows without their adapters: it must FAIL (the checks see the adapters).
// `--plant queue` drives the logo drags through the removed press queue: the arrival checks must FAIL.
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cm = wwe2k14::mouse_mixin_page_rules::cas_misc;

static std::map<uint32_t, uint32_t> g_mem;
struct FakeEnv {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++g_fail;
  }
}

static const mr::Rule* Find(const char* name) {
  for (const mr::Rule& r : mr::kRules)
    if (r.name && std::strcmp(r.name, name) == 0) return &r;
  return nullptr;
}

static FakeEnv g_env;
static int El(const mr::Rule& r, uint32_t page, int col, int row) {
  const mr::Reader rd = mr::Reader::Of(g_env);
  return r.adapter && r.adapter->element ? r.adapter->element(rd, r, page, col, row) : mr::ElementDefault(r, col, row);
}
static int Tgt(const mr::Rule& r, uint32_t obj, int col, int row, bool col_axis) {
  const mr::Reader rd = mr::Reader::Of(g_env);
  return r.adapter && r.adapter->target ? r.adapter->target(rd, r, obj, col, row, col_axis) : (col_axis ? col : row);
}
static int Shown(const mr::Rule& r, uint32_t obj, bool col) {
  const mr::Reader rd = mr::Reader::Of(g_env);
  return r.adapter && r.adapter->shown ? r.adapter->shown(rd, r, obj, col) : -1;
}

int main(int argc, char** argv) {
  const bool plant = argc > 2 && std::strcmp(argv[1], "--plant") == 0 && std::strcmp(argv[2], "no_adapter") == 0;
  const bool plant_queue = argc > 2 && std::strcmp(argv[1], "--plant") == 0 && std::strcmp(argv[2], "queue") == 0;

  // The lettering style page: 12 items (rows 0..2 of the grid, row 2 holds 2), rows = 12 / 5 rounded up + 2 = 5: DELETE row 3,
  // CONTINUE row 4; cells = sprite 1225 + 5 row + col.
  if (const mr::Rule* found = Find("cas_lettering_style")) {
    mr::Rule r = *found;
    if (plant) r.adapter = nullptr;
    const uint32_t P = 0x40001000, M = P + 28;
    g_mem[P + 52] = 5, g_mem[P + 10592] = 12;
    g_mem[M + mr::kMRows] = 5, g_mem[M + mr::kMCol] = 3;
    Check(r.page_vt == 0x821C0AF8 && r.page_off == 28 && r.cells.layout_off == 948 && r.cells.settled, "style page shape");
    Check(r.row.cur == mr::kMRow && r.col.cur == mr::kMCol, "style page: mixin row and column");
    Check(El(r, P, 0, 0) == 1225 && El(r, P, 4, 1) == 1234 && El(r, P, 1, 2) == 1236, "style cells = 1225 + 5 row + col");
    Check(El(r, P, 2, 2) == -1, "style: no cell past the count");
    Check(El(r, P, 5, 0) == -1, "style: five columns");
    Check(El(r, P, 0, 3) == 1265 && El(r, P, 1, 3) == -1, "style: DELETE one cell");
    Check(El(r, P, 0, 4) == 1266 && El(r, P, 2, 4) == -1, "style: CONTINUE one cell");
    Check(El(r, P, 0, 5) == -1, "style: no row past CONTINUE");
    Check(Tgt(r, M, 0, 3, true) == 3 && Tgt(r, M, 0, 4, true) == 3, "style: the buttons keep the cursor column");
    Check(Tgt(r, M, 1, 2, true) == 1 && Tgt(r, M, 1, 2, false) == 2, "style: item targets");
  } else {
    Check(false, "cas_lettering_style");
  }

  // The lettering part page: 23 parts (rows 0..4), top row 1: rows 1..4 drawn, VISIBLE row v (the core's CellAt numbering, 0 ..
  // Shown - 1) = row top + v, cell = sprite 1316 + 5 v + col (sub_83402B08: selected index 5 (row - top) + col).
  if (const mr::Rule* found = Find("cas_lettering_parts")) {
    mr::Rule r = *found;
    if (plant) r.adapter = nullptr;
    const uint32_t P = 0x40002000, M = P + 28;
    g_mem[P + 17776] = 23, g_mem[P + 17780] = 1, g_mem[P + 948] = 7;
    g_mem[M + mr::kMRows] = 5, g_mem[M + mr::kMCols] = 5;
    Check(r.page_vt == 0x821C0C88 && r.page_off == 28 && r.cells.layout_off == 940 && r.cells.settled, "part page shape");
    Check(El(r, P, 0, 0) == 1316 && El(r, P, 2, 2) == 1328, "part cells from the top row (visible rows)");
    Check(Tgt(r, M, 0, 0, false) == 1 && Tgt(r, M, 2, 2, true) == 2, "part: visible row 0 = row top");
    Check(El(r, P, 2, 3) == 1333 && El(r, P, 3, 3) == -1, "part: no cell past the count");
    Check(Shown(r, M, false) == 7 && Shown(r, M, true) == 5, "part: seven rows shown");
    g_mem[P + 17780] = 3, g_mem[P + 17776] = 64;
    Check(El(r, P, 0, 6) == 1316 + 30 && El(r, P, 0, 7) == -1 && El(r, P, 4, 6) == 1350, "part: the seven-row window");
    Check(El(r, P, 0, 4) == 1336 && Tgt(r, M, 0, 4, false) == 7, "part: visible row 4 of top 3 = row 7 (every shown row has its cell)");
    g_mem[P + 948] = 53, g_mem[M + mr::kMRows] = 2;
    Check(El(r, P, 0, 0) == 1414 && El(r, P, 4, 1) == 1423 && El(r, P, 0, 2) == -1, "part kind 53: fixed 2 x 5 = 1414 + k");
    Check(Shown(r, M, false) == 2 && Tgt(r, M, 0, 1, false) == 1, "part kind 53: no scrolling");
  } else {
    Check(false, "cas_lettering_parts");
  }

  // Unit 25943's CAS list page: the list subclasses' rule (bar [P+948] + k).
  if (const mr::Rule* found = Find("cas_list_25943")) {
    mr::Rule r = *found;
    if (plant) r.adapter = nullptr;
    const uint32_t P = 0x40003000;
    g_mem[P + 948] = 97;
    Check(r.page_vt == 0x821BB7C8 && r.page_off == 28 && r.cells.layout_off == 656 && r.cells.settled, "25943 list shape");
    Check(El(r, P, 0, 0) == 97 && El(r, P, 0, 4) == 101, "25943 list: bar base + k");
  } else {
    Check(false, "cas_list_25943");
  }

  // Unit 26175's 13-row pick page: text 2417 + k, the wheel turns its page.
  if (const mr::Rule* r = Find("cas_pick13")) {
    Check(r->page_vt == 0x821C1BB8 && r->cells.first == 2417 && r->cells.row_step == 1 && r->cells.settled, "pick13 shape");
    Check(r->wheel_pages && r->col.cur == 0 && mr::ElementDefault(*r, 0, 12) == 2429, "pick13: page turns on the wheel, row 12 = 2429");
  } else {
    Check(false, "cas_pick13");
  }

  // Unit 25958's count page and the logo placement tool: registrations without cells.
  if (const mr::Rule* r = Find("cas_points_columns"))
    Check(r->page_vt == 0x821BBD90 && r->wheel_pages && r->cells.first < 0 && !r->row.cur && !r->col.cur, "count page: wheel only");
  else
    Check(false, "cas_points_columns");
  if (const mr::Rule* r = Find("cas_logo_place"))
    Check(r->page_vt == cm::kLogoPage && r->page_off == cm::kLogoMixinOff && r->cells.first < 0 && !r->wheel_pages, "logo tool row");
  else
    Check(false, "cas_logo_place");

  // S114 CASPAGES2: the layer list page (unit 26079): window row v = record top + v, its element by the record's kind; its target =
  // the cursor row whose post-move (sub_833E62C8) selects that record, in the three row modes.
  if (const mr::Rule* found = Find("cas_layer_list")) {
    mr::Rule r = *found;
    if (plant) r.adapter = nullptr;
    const uint32_t P = 0x40004000, M = P + 28;
    const auto rec = [&](int j, uint32_t kind, uint32_t value) {
      g_mem[P + 2524 + 24 * uint32_t(j)] = kind, g_mem[P + 2528 + 24 * uint32_t(j)] = value;
    };
    g_mem[P + 2520] = 20, g_mem[P + 5600] = 2, g_mem[M + mr::kMRows] = 5;
    for (int j = 0; j < 20; ++j) rec(j, 3, 100 + uint32_t(j));
    rec(3, 0, 103), rec(4, 1, 104), rec(5, 2, 105), rec(6, 5, 106), rec(7, 6, 103), rec(8, 9, 108);
    Check(r.page_vt == 0x821BEC70 && r.page_off == 28 && r.cells.layout_off == 656 && r.cells.settled && r.gate_off == 960 &&
              r.gate_states == 1 && r.row.cur == mr::kMRow && !r.col.cur,
          "layer list shape: mixin row, mode 0 only");
    Check(El(r, P, 0, 0) == 1463 && El(r, P, 0, 1) == 1881 && El(r, P, 0, 2) == 1767 && El(r, P, 0, 3) == 1830,
          "layer rows by kind 3 / 0 / 1 / 2");
    Check(El(r, P, 0, 4) == 1583 && El(r, P, 0, 5) == 1688 && El(r, P, 0, 15) == 1463 + 75, "layer rows by kind 5 / 6 / 3 at row 15");
    // sub_833E31F0 +694: a kind past 6 jumps to the row's end, nothing drawn (S114 CASPAGES2 review).
    Check(El(r, P, 0, 6) == -1, "layer: a record of kind 7 or more is not drawn, no cell");
    Check(El(r, P, 0, 16) == -1 && El(r, P, 1, 0) == -1, "layer: 16 rows, one column");
    Check(Shown(r, M, false) == 16, "layer: 16 rows shown");
    g_mem[P + 5600] = 10;
    Check(Shown(r, M, false) == 10 && El(r, P, 0, 10) == -1 && El(r, P, 0, 9) == 1463 + 45, "layer: the window ends with the records");
    g_mem[P + 5600] = 2;
    const uint32_t listA[5] = {105, 103, 102, 110, 999};  // list A (P+1976 = 0): the cursor rows' values at P+1204 + 4 k
    for (int k = 0; k < 5; ++k) g_mem[P + 1204 + 4 * uint32_t(k)] = listA[k];
    Check(Tgt(r, M, 0, 0, false) == 2 && Tgt(r, M, 0, 1, false) == 1 && Tgt(r, M, 0, 3, false) == 0,
          "layer list A: a row means the cursor row of its record");
    Check(Tgt(r, M, 0, 4, false) == -1, "layer list A: a record no cursor row selects is no target");
    Check(Tgt(r, M, 0, 5, false) == -1, "layer list A: a later record with an earlier record's value is never selected");
    g_mem[P + 1976] = 1, g_mem[P + 1984] = 104;
    Check(Tgt(r, M, 0, 2, false) == 0 && Tgt(r, M, 0, 0, false) == -1, "layer list B (P+1976 set): the list at P+1984");
    g_mem[P + 2504] = 1, g_mem[P + 2508] = 100, g_mem[P + 2516] = 7;  // direct: cursor row = value - P+2508
    Check(Tgt(r, M, 0, 0, false) == 2 && Tgt(r, M, 0, 2, false) == 4 && Tgt(r, M, 0, 3, false) == -1,
          "layer direct: value - base, within the rows");
    g_mem[P + 2516] = 1;
    Check(Tgt(r, M, 0, 2, false) == 4 && Tgt(r, M, 0, 0, false) == -1, "layer direct: the record's kind must be P+2516");
  } else {
    Check(false, "cas_layer_list");
  }

  // Unit 26175's third page: row k = the kind's base word (0x821C190C) + k; kinds 2 / 3 page 16 items (none past the count).
  if (const mr::Rule* found = Find("cas_pick_kinds")) {
    mr::Rule r = *found;
    if (plant) r.adapter = nullptr;
    const uint32_t P = 0x40005000;
    const uint32_t bases[8] = {0, 2409, 2435, 2435, 2455, 2463, 0, 0};  // the image's words at 0x821C190C (q words)
    for (int k = 0; k < 8; ++k) g_mem[cm::kPick3RowTable + 4 * uint32_t(k)] = bases[k];
    g_mem[P + 936] = 2, g_mem[P + 52] = 16, g_mem[P + 952] = 1, g_mem[P + 960] = 20;
    Check(r.page_vt == 0x821C1EE8 && r.page_off == 28 && r.cells.layout_off == 656 && r.cells.settled && r.wheel_pages && !r.col.cur,
          "pick kinds shape: the wheel turns the page");
    Check(El(r, P, 0, 0) == 2435 && El(r, P, 0, 3) == 2438 && El(r, P, 0, 4) == -1, "pick kind 2, last page: items 16 + k < 20 only");
    g_mem[P + 952] = 0;
    Check(El(r, P, 0, 15) == 2450 && El(r, P, 0, 16) == -1 && El(r, P, 1, 0) == -1, "pick kind 2, page 0: 16 rows");
    g_mem[P + 936] = 1, g_mem[P + 52] = 5;
    Check(El(r, P, 0, 0) == 2409 && El(r, P, 0, 4) == 2413 && El(r, P, 0, 5) == -1, "pick kind 1: answers 2409.. and ACCEPT 2413");
    g_mem[P + 936] = 6, g_mem[P + 52] = 2;
    Check(El(r, P, 0, 0) == -1, "pick kind 6: no row texts");
  } else {
    Check(false, "cas_pick_kinds");
  }

  // Unit 26047's three-row colour page: texts 37..39 on the mixin's row.
  if (const mr::Rule* r = Find("cas_colour3_26047"))
    Check(r->page_vt == 0x821BCD48 && r->page_off == 28 && r->cells.layout_off == 656 && r->cells.settled && r->row.cur == mr::kMRow &&
              !r->col.cur && mr::ElementDefault(*r, 0, 0) == 37 && mr::ElementDefault(*r, 0, 2) == 39,
          "26047: texts 37..39");
  else
    Check(false, "cas_colour3_26047");

  // S114 LOGODRAG: the logo placement tool's aimed drag, run against a model of the page's move step sub_83405340 (one bit per axis
  // per pass: +-3 texels, wrapped by the region). `--plant queue` drives the same drags through the old press queue (6 UI units per
  // press, one press per fill, x before y, 64 at most): the arrival checks must FAIL.
  {
    struct Game {  // sub_83405340: x then y, each (v + d) wrapped by the region (negative: + wrap first)
      int x, y, wx, wy;
      static int Wrap(int v, int d, int w) {
        int n = v + d;
        if (n < 0) n += w;
        return n % w;
      }
      void Take(uint32_t bits) {
        const int dx = (bits & cm::kLogoLeft) ? -3 : (bits & cm::kLogoRight) ? 3 : 0;
        const int dy = (bits & cm::kLogoUp) ? -3 : (bits & cm::kLogoDown) ? 3 : 0;
        if (dx) x = Wrap(x, dx, wx);
        if (dy) y = Wrap(y, dy, wy);
      }
    };
    struct OldQueue {  // the removed form: whole presses per 6 UI units, one per fill, counter x before y, each bounded by 64
      float ax = 0, ay = 0, lx = 0, ly = 0;
      int px = 0, py = 0;
      static int Clamp(int v) { return v > 64 ? 64 : v < -64 ? -64 : v; }
      void Start(float ux, float uy) { lx = ux, ly = uy, ax = 0, ay = 0, px = 0, py = 0; }
      void Move(float ux, float uy) {
        ax += ux - lx, ay += uy - ly, lx = ux, ly = uy;
        const int sx = int(ax / 6.0f), sy = int(ay / 6.0f);
        ax -= float(sx) * 6.0f, ay -= float(sy) * 6.0f;
        px = Clamp(px + sx), py = Clamp(py + sy);
      }
      uint32_t Fill() {
        if (px) return px > 0 ? (--px, cm::kLogoRight) : (++px, cm::kLogoLeft);
        if (py) return py > 0 ? (--py, cm::kLogoDown) : (++py, cm::kLogoUp);
        return 0;
      }
    };
    struct Driver {  // the SDK side's flow (cas_misc_sdk.h OnClick / OnDrag / LogoStep) with the game's words in `g`
      bool queue;
      Game g;
      cm::LogoDrag d;
      OldQueue q;
      int tx = 0, ty = 0;
      bool aiming = false;
      int fills = 0;
      uint32_t pad = 0;  // the pad's own move bits, in the press word before our step (the fill hook runs after the game's fill)
      void Press(float ux, float uy) {
        queue ? q.Start(ux, uy) : d.Start(ux, uy, cm::DragBase(aiming, tx, g.x), cm::DragBase(aiming, ty, g.y));
      }
      void Drag(float ux, float uy) {
        if (queue) return q.Move(ux, uy);
        if (d.Aim(ux, uy, g.x, g.y, tx, ty)) aiming = true;
      }
      bool Fill() {  // one fill: false once nothing is pressed
        uint32_t bits = 0;
        if (queue) {
          bits = q.Fill();
        } else if (aiming) {
          bool end = false;
          bits = cm::WalkBits(pad, g.x, g.y, g.wx, g.wy, tx, ty, end);
          if (end) aiming = false;
        }
        if (!(bits | pad)) return false;
        g.Take(bits | pad), ++fills;  // sub_83405340 takes LEFT before RIGHT, UP before DOWN
        return true;
      }
      void Run(int cap = 1000) {
        while (cap-- > 0 && Fill()) {
        }
      }
    };
    const bool q = plant_queue;
    auto Near = [](int got, int want, int wrap) { return cm::WrapDist(want, got, wrap) >= -1 && cm::WrapDist(want, got, wrap) <= 1; };

    Check(cm::WrapDist(10, 5, 100) == 5 && cm::WrapDist(2, 98, 100) == 4 && cm::WrapDist(98, 2, 100) == -4 && cm::WrapDist(7, 3, 0) == 0,
          "wrap distance: the shorter way, none without a wrap");
    Check(cm::AimBits(0, 0, 512, 512, 30, -30) == (cm::kLogoRight | cm::kLogoUp), "aim: x and y in one fill (+x 0x20000, -y 0x10000)");
    Check(cm::AimBits(100, 100, 512, 512, 101, 99) == 0 && cm::AimBits(100, 100, 512, 512, 102, 98) == (cm::kLogoRight | cm::kLogoUp),
          "aim: within half a step presses nothing, 2 texels presses");
    Check(cm::kLogoLeft == 0x80000 && cm::kLogoRight == 0x20000 && cm::kLogoUp == 0x10000 && cm::kLogoDown == 0x40000,
          "move bits (sub_83405340)");
    {  // S114 ARMSERIAL: the target as one ask target (cas_misc_sdk.h g_aim): wrapped into the region, the same walk as the raw target
      const int t = cm::PackLogoAim(-30, 700, 1024, 512);
      Check(cm::LogoAimX(t) == 994 && cm::LogoAimY(t) == 188, "aim word: x and y wrapped into the region");
      Check(cm::AimBits(5, 500, 1024, 512, cm::LogoAimX(t), cm::LogoAimY(t)) == cm::AimBits(5, 500, 1024, 512, -30, 700),
            "aim word: the wrapped target walks as the raw one");
      const int big = cm::PackLogoAim(65000, 60000, 65535, 65535);
      Check(cm::LogoAimX(big) == 65000 && cm::LogoAimY(big) == 60000 && big != -1, "aim word: a 16-bit position each");
      Check(cm::LogoAimX(cm::PackLogoAim(7, 9, 0, 0)) == 0 && cm::LogoAimY(cm::PackLogoAim(7, 9, 0, 0)) == 0, "aim word: no wrap = 0");
    }

    {  // a drag that only anchors (no press of the tool's) aims nothing; after the release the next drag does not jump from the old point
      cm::LogoDrag d;
      int tx = -7, ty = -7;
      Check(!d.Aim(500.0f, 300.0f, 40, 50, tx, ty) && d.on && tx == -7, "drag: a move with no press of the tool's only anchors");
      d.Start(100.0f, 100.0f, 200, 300);
      Check(d.Aim(160.0f, 40.0f, 0, 0, tx, ty) && tx == 230 && ty == 270, "drag: target = position at the press + travel x 0.5");
      d.End();
      Check(!d.Aim(900.0f, 900.0f, 230, 270, tx, ty), "drag: after the release the next move only anchors");
    }

    {  // diagonal: 120 UI units on both axes = 60 texels = 20 presses each, both axes per fill: 20 fills, on target
      Driver r{q, Game{200, 200, 1024, 512}};
      r.Press(100.0f, 100.0f), r.Drag(220.0f, 220.0f), r.Run();
      Check(Near(r.g.x, 260, 1024) && Near(r.g.y, 260, 512) && r.fills <= 20, "diagonal drag: on target in 20 fills (x and y together)");
    }
    {  // from both sides: right then left of the press position, each ends within half a step
      Driver r{q, Game{300, 100, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(-130.0f, 46.0f), r.Run();
      Check(Near(r.g.x, 235, 1024) && Near(r.g.y, 123, 512), "drag left / down: on target");
      r.Drag(70.0f, -50.0f), r.Run();
      Check(Near(r.g.x, 335, 1024) && Near(r.g.y, 75, 512), "re-aimed right / up past the start: on target");
    }
    {  // a long drag: 600 UI units = 300 texels = 100 presses (the old queue stopped at 64)
      Driver r{q, Game{100, 100, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(600.0f, 0.0f), r.Run();
      Check(Near(r.g.x, 400, 1024) && r.g.y == 100, "long drag: on target, no cap");
    }
    {  // across the wrap: from x 10 left by 60 UI units = 30 texels -> 1004 of 1024, the shorter way (left)
      Driver r{q, Game{10, 10, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(-60.0f, 0.0f), r.Run();
      Check(Near(r.g.x, 1004, 1024) && r.fills <= 10, "across the wrap: on target, the shorter way");
    }
    {  // re-aim mid-walk: out 60 texels, the pointer back at the press after 5 fills: the walk turns, never past +15, ends home
      Driver r{q, Game{500, 200, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(120.0f, 0.0f);
      int far = 0;
      for (int i = 0; i < 5 && r.Fill(); ++i) far = r.g.x - 500 > far ? r.g.x - 500 : far;
      r.Drag(0.0f, 0.0f);
      while (r.Fill()) far = r.g.x - 500 > far ? r.g.x - 500 : far;
      Check(Near(r.g.x, 500, 1024) && far <= 15 && r.fills <= 10, "re-aim back home mid-walk: turns at once, ends home");
    }
    {  // review: the pad moves the logo during a walk: the walk ends there (it never undoes the player's own move afterwards)
      Driver r{q, Game{500, 200, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(120.0f, 0.0f);
      for (int i = 0; i < 3; ++i) r.Fill();
      r.pad = cm::kLogoLeft;
      for (int i = 0; i < 5; ++i) r.Fill();
      const int left_at = r.g.x;
      r.pad = 0;
      r.Run();
      Check(left_at == 494 && Near(r.g.x, 494, 1024), "pad during a walk: the walk ends, the pad's move stays (x 494)");
    }
    {  // review: a re-grab while the walk is still on starts from its target, so the travel it had not made yet is kept
      Driver r{q, Game{100, 100, 1024, 512}};
      r.Press(0.0f, 0.0f), r.Drag(120.0f, 0.0f);
      for (int i = 0; i < 4; ++i) r.Fill();
      r.Press(0.0f, 0.0f), r.Drag(60.0f, 0.0f), r.Run();
      Check(Near(r.g.x, 190, 1024), "re-grab mid-walk: both drags' travel (x 190)");
    }

    // The wheel: size presses one per fill, the height first.
    int pending[2] = {1, -1}, which = -1, unit = 0;
    Check(cm::SizePick(pending, which, unit) == cm::kSizeTaller && which == 0 && unit == 1, "taller = d-pad UP (bit 1), first");
    pending[0] = 0;
    Check(cm::SizePick(pending, which, unit) == cm::kSizeNarrower && which == 1 && unit == -1, "narrower = d-pad LEFT (bit 4)");
    pending[1] = 0;
    Check(cm::SizePick(pending, which, unit) == 0 && which == -1, "nothing pending, no press");
    Check(cm::WheelSize(-1) == 1 && cm::WheelSize(2) == -2, "wheel up = bigger");
    Check(cm::kSizeTaller == 1 && cm::kSizeShorter == 2 && cm::kSizeNarrower == 4 && cm::kSizeWider == 8, "d-pad size bits (sub_83405228)");
  }

  if (g_fail) {
    std::printf("mouse_cas_misc_unit: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("mouse_cas_misc_unit: all checks passed\n");
  return 0;
}
