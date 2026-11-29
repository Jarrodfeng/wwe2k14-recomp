// S111 MOUSEPAUSE: unit for src/mouse_pause_rules.h (the in-match pause menu's widget, pad, rows, line boxes and cursor walk).
// Pure: planted guest words in a map, no game, no SDK.
//   mouse_pause_unit                 run every case (exit 0 = all pass)
//   mouse_pause_unit --plant NAME    NAME = line_is_row (line j = row j: rows not drawn counted) | anchor0_centred (a corner
//                                    anchored line centred) | no_neighbour (a far target pressed from the cursor itself) |
//                                    one_row_set (every page on DrawPauseTop's rows) | asks_outlive_input (the mouse's
//                                    asks kept across a gap in the widget's fill): the checks must SEE the plant, so it
//                                    exits 1 (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../../src/mouse_pause_rules.h"

namespace pr = wwe2k14::mouse_pause_rules;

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

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
static void putf(uint32_t a, float f) {
  uint32_t w;
  std::memcpy(&w, &f, 4);
  g_mem[a] = w;
}

static std::string g_plant;

static int RowOfLineUnderTest(uint32_t menu, int j) {
  if (g_plant == "line_is_row") return j < int(rd(menu + pr::kMenuRowCount)) ? j : -1;
  return pr::RowOfLine(menu, rd, j);
}
static pr::Band LineBandUnderTest(uint32_t node, uint32_t e) {
  if (g_plant == "anchor0_centred") {
    const uint32_t keep = rd(e + pr::kElemAnchor);
    put(e + pr::kElemAnchor, 0x04000000u);
    const pr::Band b = pr::LineBand(node, e, rd);
    put(e + pr::kElemAnchor, keep);
    return b;
  }
  return pr::LineBand(node, e, rd);
}
static pr::Press TowardUnderTest(int cursor, int target, int count, bool select) {
  pr::Press p = pr::Toward(cursor, target, count, select);
  if (g_plant == "no_neighbour" && p.store_cursor >= 0) {
    p.store_cursor = -1;
    p.bits = target > cursor ? pr::kPressDown : pr::kPressUp;
  }
  return p;
}
static pr::RowSet PickUnderTest(uint32_t story, uint32_t page) {
  if (g_plant == "one_row_set") return {120, 45};
  return pr::PickRowSet(story, page);
}

static bool AsksLapseUnderTest(uint32_t menu, uint32_t last_menu, uint64_t frame, uint64_t last_seen) {
  if (g_plant == "asks_outlive_input") return menu != last_menu;  // the landed rule: only a new menu object dropped them
  return pr::AsksLapse(menu, last_menu, frame, last_seen, 10);
}
static bool Near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant") g_plant = argv[i + 1];

  // 1. The widget's pause menu: listener w+24 = menu+28, the menu's vtable 0x8200D898 and its widget is w.
  {
    g_mem.clear();
    const uint32_t menu = 0x40000000u, w = 0x40100000u;
    put(w + 24, menu + 28), put(menu, 0x8200D898u), put(menu + 36, w);
    CHECK(pr::PauseMenuOf(w, rd) == menu, "the pause menu's own widget");
    put(menu, 0x8200E668u);
    CHECK(pr::PauseMenuOf(w, rd) == 0, "another in-match menu (base vtable): not the pause");
    put(menu, 0x8200D898u), put(menu + 36, w + 0x200);
    CHECK(pr::PauseMenuOf(w, rd) == 0, "a widget the menu no longer holds");
    put(w + 24, 0);
    CHECK(pr::PauseMenuOf(w, rd) == 0 && pr::PauseMenuOf(0, rd) == 0, "no listener / no widget");
  }
  // 2. The pad: the widget's own (the pausing player's), -1 = every pad -> the mouse's; sub_82C3CB50's bounds.
  {
    g_mem.clear();
    CHECK(pr::WantedPad(2, 0) == 2 && pr::WantedPad(-1, 1) == 1, "widget pad 2 -> 2; every pad -> the mouse's 1");
    const uint32_t table = 0x40200000u, array = 0x40210000u;
    put(0x83940134u, table), put(table + 8, array), put(table + 12, 4);
    for (uint32_t i = 0; i < 4; ++i) put(array + 4 * i, 0x41000000u + i);
    CHECK(pr::PadObject(rd, 2) == 0x41000002u, "pad 2's object");
    CHECK(pr::PadObject(rd, 4) == 0 && pr::PadObject(rd, -1) == 0, "out of range: none");
  }
  // 3. The row set the draw picks: 30 Years (+512 == 1) -> 151 / 548; page 1 -> 153 / 532; else 120 / 45.
  {
    const pr::RowSet a = PickUnderTest(0, 0), b = PickUnderTest(1, 1), c = PickUnderTest(0, 1), d = PickUnderTest(0, 3);
    CHECK(a.record == 120 && a.first == 45, "main list: DrawPauseTop rows from element 45");
    CHECK(b.record == 151 && b.first == 548, "30 Years (even on page 1): DrawPauseTopStory rows from 548");
    CHECK(c.record == 153 && c.first == 532, "CONTROLS: DrawControl_info rows from 532");
    CHECK(d.record == 120 && d.first == 45, "VISUAL PRESENTATION: DrawPauseTop");
  }
  // 4. Line j -> menu row: rows whose word 1 is 1 take no line. Rows 0..4, row 2 not drawn: lines 0..3 = rows 0, 1, 3, 4.
  {
    g_mem.clear();
    const uint32_t menu = 0x40000000u, rows = 0x40300000u;
    put(menu + 40, rows), put(menu + 44, 5);
    put(rows + 20 * 2 + 4, 1);
    put(rows + 20 * 3 + 0, 1);  // row 3 greyed: still drawn, still a line
    CHECK(RowOfLineUnderTest(menu, 1) == 1, "line 1 = row 1");
    CHECK(RowOfLineUnderTest(menu, 2) == 3, "line 2 = row 3, past the row not drawn (got %d)", RowOfLineUnderTest(menu, 2));
    CHECK(RowOfLineUnderTest(menu, 3) == 4, "line 3 = row 4 (got %d)", RowOfLineUnderTest(menu, 3));
    CHECK(RowOfLineUnderTest(menu, 4) == -1, "line 4: none (4 lines)");
  }
  // 5. The line box: DrawPauseTop row element (x 320, y 182, scale 0.7, width 410, anchor 4) at the draw's offset +124 = -30
  //    (6 lines): centre (640, 304) on the screen, 574 wide, 24 tall. A CONTROLS row (x 70, y 170, scale 0.6, width 118,
  //    anchor 0): from its corner (140, 340), 141.6 wide.
  {
    g_mem.clear();
    const uint32_t node = 0x40400000u, e = 0x40500000u, e0 = 0x40600000u;
    putf(node + 92, 1), putf(node + 96, 1);
    putf(e + 4, 320), putf(e + 8, 182), putf(e + 12, 0.7f), putf(e + 20, 410), put(e + 52, 0x04000000u);
    putf(e + 124, -30), putf(e + 132, 1);
    const pr::Band b = LineBandUnderTest(node, e);
    CHECK(b.set && Near(b.x0, 353) && Near(b.x1, 927) && Near(b.y0, 292) && Near(b.y1, 316),
          "centred row: (353, 292) - (927, 316), got (%.1f, %.1f) - (%.1f, %.1f)", b.x0, b.y0, b.x1, b.y1);
    CHECK(b.Contains(640, 304) && !b.Contains(640, 317) && !b.Contains(352, 304), "the row holds its centre only");
    putf(e0 + 4, 70), putf(e0 + 8, 170), putf(e0 + 12, 0.6f), putf(e0 + 20, 118), put(e0 + 52, 0), putf(e0 + 132, 1);
    const pr::Band c = LineBandUnderTest(node, e0);
    CHECK(c.set && Near(c.x0, 140) && Near(c.y0, 340) && Near(c.y1, 364) && Near(c.x1, 281.6f),
          "corner row: (140, 340) - (281.6, 364), got (%.1f, %.1f) - (%.1f, %.1f)", c.x0, c.y0, c.x1, c.y1);
    putf(node + 80, 10), putf(node + 84, -5);
    const pr::Band d = LineBandUnderTest(node, e0);
    CHECK(d.set && Near(d.x0, 160) && Near(d.y0, 330), "the record node's offset moves the line");
    putf(e0 + 132, 0);
    CHECK(!LineBandUnderTest(node, e0).set, "zero width: no box");
  }
  // 6. The walk: on the target the accept (when clicked); one away the move; further the neighbour first.
  {
    pr::Press p = TowardUnderTest(2, 2, 6, true);
    CHECK(p.reached && p.bits == pr::kPressAccept, "on the target, clicked: accept");
    p = TowardUnderTest(2, 2, 6, false);
    CHECK(p.reached && p.bits == 0, "on the target, hovered: nothing");
    p = TowardUnderTest(2, 3, 6, false);
    CHECK(p.store_cursor == -1 && p.bits == pr::kPressDown, "one below: DOWN");
    p = TowardUnderTest(0, 4, 6, false);
    CHECK(p.store_cursor == 3 && p.bits == pr::kPressDown, "far below: cursor on 3, DOWN (got %d, %X)", p.store_cursor,
          p.bits);
    p = TowardUnderTest(5, 0, 6, false);
    CHECK(p.store_cursor == 1 && p.bits == pr::kPressUp, "far above the top row: cursor on 1, UP (got %d)", p.store_cursor);
    p = TowardUnderTest(8, 1, 6, false);
    CHECK(p.store_cursor == 0 && p.bits == pr::kPressDown, "a cursor past the rows (the ctor's 8): placed first");
    p = TowardUnderTest(1, 0, 1, false);
    CHECK(p.drop, "a one-row list whose cursor is elsewhere: dropped");
    p = TowardUnderTest(0, 6, 6, true);
    CHECK(p.drop, "a target past the rows: dropped");
  }
  // 7. The mouse's asks live only while the widget keeps the input (review MOUSEPAUSE: a right click in the frames after
  //    the pause closed must not close the next pause; the pause menu may come back at the same heap address).
  {
    const uint32_t menu = 0x40000000u;
    CHECK(!AsksLapseUnderTest(menu, menu, 101, 100), "the next fill of the same widget: the asks stand");
    CHECK(!AsksLapseUnderTest(menu, menu, 110, 100), "a fill within the window: the asks stand");
    CHECK(AsksLapseUnderTest(menu, menu, 111, 100), "the same menu address after a gap (closed, opened again): dropped");
    CHECK(AsksLapseUnderTest(menu + 0x400, menu, 101, 100), "another menu object: dropped");
    CHECK(AsksLapseUnderTest(menu, menu, 5, 0), "the first fill ever: dropped");
  }

  std::printf("mouse_pause_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
