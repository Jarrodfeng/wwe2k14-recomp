// S111 MOUSECONFIRM: unit for src/mouse_question_rules.h (the in-match questions: owner menu, kind, back, rows, axis, click).
// Pure: planted guest words in a map, no game, no SDK.
//   mouse_question_unit                 run every case (exit 0 = all pass)
//   mouse_question_unit --plant NAME    NAME = vertical_confirm (the YES / NO widget walked with UP / DOWN) |
//                                       onoff_one_record (every ON / OFF question on the three-row record) |
//                                       value_flag_ignored (the value question's +204 flag read as always set) |
//                                       back_any (a right click pressed B on a menu whose B is not the cancel report) |
//                                       two_atomic (the ask as two atomics, target and act: a click can be swallowed, a hover
//                                       drops a pending click) | no_hover_reset (the hovered row is kept when a new question opens) |
//                                       no_script_check (the step acts on what the OS mouse armed before a script started,
//                                       S111 ARMSRC2) | budget_kept (the press budget survives the asks' lapse, S111 BUDGET) |
//                                       split_stamp (the source a separate stamp written before the word and read after it,
//                                       S111 ARMATOMIC R1): the checks must SEE the plant, so it exits 1 (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../../src/mouse_question_rules.h"

namespace pr = wwe2k14::mouse_pause_rules;
namespace qr = wwe2k14::mouse_question_rules;

static int g_fail = 0;
static void AskCheck(bool c, const char* what, size_t v);
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

static std::string g_plant;
#include "mouse_question_ask_cases.h"  // S111 QASK: the ask / press step / hover memory cases (after CHECK and g_fail)
static void AskCheck(bool c, const char* what, size_t v) { CHECK(c, "%s (%zu)", what, v); }

static uint32_t AxisUnderTest(uint32_t bits, bool horizontal) {
  return qr::Axis(bits, g_plant == "vertical_confirm" ? false : horizontal);
}
static qr::RowSet RowsUnderTest(qr::Kind kind, uint32_t menu, uint32_t count) {
  if (g_plant == "onoff_one_record" && kind == qr::Kind::kOnOff) {
    qr::RowSet s;
    s.record = 122, s.rows = 3, s.parts = 1, s.first[0] = 84, s.step[0] = 1;
    return s;
  }
  if (g_plant == "value_flag_ignored" && kind == qr::Kind::kValue) {
    const uint32_t keep = rd(menu + qr::kMenuValueFlag);
    put(menu + qr::kMenuValueFlag, 1);
    const qr::RowSet s = qr::Rows(kind, menu, count, rd);
    put(menu + qr::kMenuValueFlag, keep);
    return s;
  }
  return qr::Rows(kind, menu, count, rd);
}
static bool BackUnderTest(uint32_t menu) { return g_plant == "back_any" ? true : qr::BackIsCancel(menu, rd); }

static pr::Band B(float x0, float y0, float x1, float y1) {
  pr::Band b;
  b.x0 = x0, b.y0 = y0, b.x1 = x1, b.y1 = y1, b.set = true;
  return b;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant") g_plant = argv[i + 1];

  const uint32_t menu = 0x40000000u, w = 0x40100000u, dvt = 0x40200000u, lvt = 0x40300000u;
  // 1. The owner: the widget's listener w+24 = menu+28 and the menu's +36 is the widget; the pause menu is not a question.
  {
    g_mem.clear();
    put(w + 24, menu + 28), put(menu + 36, w), put(menu, 0x8200BFB0u);
    CHECK(qr::MenuOf(w, rd) == menu, "the QUIT MATCH confirm owns its widget");
    put(menu, 0x8200D898u);
    CHECK(qr::MenuOf(w, rd) == 0, "the pause menu is left to mouse_pause");
    put(menu, 0x8200C090u), put(menu + 36, w + 0x100);
    CHECK(qr::MenuOf(w, rd) == 0, "a widget the menu no longer holds");
    put(w + 24, 0);
    CHECK(qr::MenuOf(w, rd) == 0 && qr::MenuOf(0, rd) == 0, "no listener / no widget");
  }
  // 2. The kind: by the draw object's slot 2 (menu+64's vtable + 8); an unknown widget class: none.
  {
    g_mem.clear();
    put(menu + 64, dvt), put(w, qr::kWidgetHorizontal);
    put(dvt + 8, 0x8236E1D0u);
    CHECK(qr::KindOf(menu, w, rd) == qr::Kind::kConfirm, "DrawQuitMatch's draw: the YES / NO confirm");
    put(dvt + 8, 0x823A1B70u), put(w, qr::kWidgetVertical);
    CHECK(qr::KindOf(menu, w, rd) == qr::Kind::kOnOff, "the ON / OFF draw");
    put(dvt + 8, 0x823A25C8u), put(w, qr::kWidgetValue);
    CHECK(qr::KindOf(menu, w, rd) == qr::Kind::kValue, "the value draw");
    put(dvt + 8, 0x8235F400u);
    CHECK(qr::KindOf(menu, w, rd) == qr::Kind::kOther, "another in-match draw: wheel and back only");
    put(w, 0x82062A68u);
    CHECK(qr::KindOf(menu, w, rd) == qr::Kind::kNone, "not an in-match list widget: nothing");
    CHECK(qr::KindOf(0, w, rd) == qr::Kind::kNone, "no menu: nothing");
  }
  // 3. The back: only where the listener's slot 5 is the base's cancel report sub_823910F0 (not the post-match empty stub).
  {
    g_mem.clear();
    put(menu + 28, lvt), put(lvt + 20, 0x823910F0u);
    CHECK(BackUnderTest(menu), "the confirm's B is the cancel report");
    put(lvt + 20, 0x82A2CB80u);
    CHECK(!BackUnderTest(menu), "REMATCH / EXIT: B is an empty stub, no back (got a back)");
  }
  // 4. The rows each draw puts on the layout.
  {
    g_mem.clear();
    qr::RowSet s = RowsUnderTest(qr::Kind::kConfirm, menu, 2);
    CHECK(s.record == 121 && s.rows == 2 && s.parts == 4, "the confirm: record 121, 2 rows, text + 3 frames");
    CHECK(s.first[0] + s.step[0] == 73 && s.first[1] + s.step[1] == 69 && s.first[3] + s.step[3] == 71,
          "row 1 = text 73, frames 69..71");
    put(menu + 44, 3);
    s = RowsUnderTest(qr::Kind::kOnOff, menu, 3);
    CHECK(s.record == 122 && s.rows == 3 && s.first[0] == 84, "three ON / OFF rows: DrawVisualx3 from 84");
    put(menu + 44, 2);
    s = RowsUnderTest(qr::Kind::kOnOff, menu, 2);
    CHECK(s.record == 123 && s.rows == 2 && s.first[0] == 97, "two rows: DrawVisualx2 from 97 (got %u / %u)", s.record,
          s.first[0]);
    put(menu + 44, 5);
    s = RowsUnderTest(qr::Kind::kOnOff, menu, 5);
    CHECK(s.record == 122 && s.rows == 3, "more than three: the draw's three");
    put(menu + 44, 4), put(menu + 204, 1);
    s = RowsUnderTest(qr::Kind::kValue, menu, 4);
    CHECK(s.record == 124 && s.rows == 4 && s.first[0] == 115 && s.first[1] == 119 && s.value_part == 1,
          "4 players, flag: DrawHUD_Cont4 label 115 value 119");
    put(menu + 44, 6);
    s = RowsUnderTest(qr::Kind::kValue, menu, 6);
    CHECK(s.record == 125 && s.first[0] == 153 && s.first[1] == 159, "6 players, flag: DrawHUD_Cont6");
    put(menu + 204, 0);
    s = RowsUnderTest(qr::Kind::kValue, menu, 6);
    CHECK(s.record == 127 && s.first[0] == 223 && s.first[1] == 229, "6 players, no flag: DrawHUD_Target6 (got %u)",
          s.record);
    put(menu + 44, 2);
    s = RowsUnderTest(qr::Kind::kValue, menu, 2);
    CHECK(s.record == 126 && s.rows == 2 && s.first[0] == 195 && s.first[1] == 199, "2 players, no flag: DrawHUD_Target4");
    s = RowsUnderTest(qr::Kind::kOther, menu, 5);
    CHECK(s.rows == 0, "another menu: no rows");
  }
  // 5. The axis: the horizontal widget walks LEFT 4 / RIGHT 8 (sub_82409DF0's +112 / +116), the vertical ones UP / DOWN.
  {
    CHECK(AxisUnderTest(pr::kPressDown, true) == qr::kPressRight && AxisUnderTest(pr::kPressUp, true) == qr::kPressLeft,
          "YES / NO: RIGHT / LEFT (got %X)", AxisUnderTest(pr::kPressDown, true));
    CHECK(AxisUnderTest(pr::kPressDown, false) == pr::kPressDown, "a vertical list: DOWN");
    CHECK(AxisUnderTest(pr::kPressAccept, true) == pr::kPressAccept && AxisUnderTest(pr::kPressBack, true) == pr::kPressBack,
          "accept and back pass through");
  }
  // 6. A click: on the value (766..850 here) left of its centre LEFT, right of it RIGHT; elsewhere on the row the accept.
  {
    const pr::Band v = B(766, 224, 850, 248);
    CHECK(qr::ClickAct(v, 600) == pr::kPressAccept, "the label: accept");
    CHECK(qr::ClickAct(v, 780) == qr::kPressLeft && qr::ClickAct(v, 830) == qr::kPressRight, "the value: LEFT / RIGHT");
    CHECK(qr::ClickAct(pr::Band{}, 830) == pr::kPressAccept, "no value part: accept");
    const pr::Band u = qr::Union(B(976, 844, 1040, 868), B(1040, 856, 1200, 856));
    CHECK(u.set && u.x0 == 976 && u.x1 == 1200 && u.y0 == 844 && u.y1 == 868, "the row = the union of its parts");
    CHECK(qr::Union(pr::Band{}, v).x0 == 766, "an unset part adds nothing");
  }

  // 7. The questions' ask, press step and hover memory (src\mouse_question_core.h).
  if (g_plant == "two_atomic") qk::RunAskCases<qk::TwoAtomicTraits>(AskCheck);
  else if (g_plant == "no_hover_reset") qk::RunAskCases<qk::NoHoverResetTraits>(AskCheck);
  else if (g_plant == "budget_kept") qk::RunAskCases<qk::BudgetKeptTraits>(AskCheck);
  else if (g_plant == "no_script_check") qk::RunAskCases<qk::NoScriptCheckTraits>(AskCheck);
  else if (g_plant == "split_stamp") qk::RunAskCases<qk::SplitStampTraits>(AskCheck);
  else qk::RunAskCases<qk::qc::Traits>(AskCheck), qk::RunStepRace(AskCheck);

  std::printf("mouse_question_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
