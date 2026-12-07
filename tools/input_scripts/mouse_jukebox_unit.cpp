// S112 JUKEMOUSE: unit for the jukebox family (src\mouse_rules\jukebox.h): OPTIONS > MUSIC JUKEBOX, both tabs. The slot -> row rule of
// the draw, the clickable window rows, the hit test, the window clamp, the scroll track and the drag, the goal word, the per-fill plan
// (a hover = the cursor next to the row and one UP / DOWN; a click = the same walk, then A once the game's cursor is on the row) and
// the legend's pad -> press map. Note: docs\research\s112\JUKEMOUSE.md.
// Pure: no game, no SDK. Build: pwsh -NoProfile -File tools\input_scripts\build_mouse_jukebox_unit.ps1; run
// .\out\tools\mouse_jukebox_unit.exe (exit 0 = all pass). `mouse_jukebox_unit.exe plant` runs the checks against a planted twin whose
// slot -> row rule is off by one (slot s = row first + s, the draw read without its half row above): the row checks must then FAIL (exit 1).
// `mouse_jukebox_unit.exe plant_tap` (JUKEMOUSE review): a twin whose click writes the cursor on the row and presses A in the same fill
// (no walk): the touch tap policy (src\touch_tap.h) then never sees a direction press, so a first tap on a row the cursor is not on
// ticks it instead of selecting it (Jarrod 2026-12-02: "First tap to select, second to go in"): the tap checks must FAIL (exit 1).
#include <cstdio>
#include <cstring>

#include "../../src/mouse_rules/jukebox.h"
#include "../../src/touch_tap.h"

namespace jb = wwe2k14::mouse_jukebox;
namespace tt = wwe2k14::touch_tap;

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

static bool g_plant = false, g_plant_tap = false;
// The slot -> row rule under test (the planted twin drops the draw's "- 1").
static int RowOf(int first, int slot) { return g_plant ? first + slot : jb::RowOfSlot(first, slot); }
// The plan under test (the planted tap twin: a click = the cursor written on the row and its act in the same fill, as landed).
static jb::Plan PlanOf(int count, int cursor, int first, const jb::Goal& g) {
  if (g_plant_tap && g.live && g.act && g.target >= 0 && g.target < count && cursor != g.target) {
    jb::Plan p = jb::PlanStep(count, cursor, first, {g.target, g.first, 0, true});
    p.cursor = g.target, p.press = g.act, p.done = true;
    return p;
  }
  return jb::PlanStep(count, cursor, first, g);
}
// A click / tap run to its end the way the SDK's Step does: each fill plans, writes the cursor / first, the game's UP / DOWN moves the
// cursor one row (src\mouse_press.h OnFill passes the step's bits through touch_tap::Filter). Returns whether the game saw the act.
static bool ClickTicks(int count, int cursor, int first, int target) {
  const jb::Goal g{target, -1, jb::kAccept, true};
  for (int fill = 0; fill < 6; ++fill) {
    const jb::Plan p = PlanOf(count, cursor, first, g);
    if (p.first >= 0) first = p.first;
    if (p.cursor >= 0) cursor = p.cursor;
    const uint32_t bits = tt::Filter(p.press, tt::kMoveBits, tt::kAcceptBit);
    if (bits & jb::kUp) --cursor;
    if (bits & jb::kDown) ++cursor;
    if (bits & jb::kAccept) return cursor == target;
    if (p.done) return false;
  }
  return false;
}

// A page as the draw lays it out: 16 slots 40 units tall from y 100, rows x 300..900; slot s shown when it holds a row.
static jb::View Page(int count, int first, int cursor) {
  jb::View v;
  v.count = count, v.first = first, v.cursor = cursor;
  for (int s = 0; s < jb::kSlots; ++s) {
    const int row = RowOf(first, s);
    v.shown[s] = row >= 0 && row < count;
    v.rows[s] = {300, 100.0f + 40.0f * s, 900, 140.0f + 40.0f * s, true};
  }
  v.track = {950, 140, 970, 700, true};
  return v;
}

int main(int argc, char** argv) {
  g_plant = argc > 1 && std::strcmp(argv[1], "plant") == 0;
  g_plant_tap = argc > 1 && std::strcmp(argv[1], "plant_tap") == 0;

  // ---- the draw's slot rule and the window ----
  CHECK(RowOf(0, 1) == 0 && RowOf(0, 14) == 13, "first 0: slot 1 = row 0, slot 14 = row 13");
  CHECK(RowOf(5, 0) == 4 && RowOf(5, 1) == 5 && RowOf(5, 15) == 19, "first 5: slot 0 = row 4 (the half row above), 1 = 5, 15 = 19");
  CHECK(!jb::SlotClickable(0) && jb::SlotClickable(1) && jb::SlotClickable(14) && !jb::SlotClickable(15), "only the whole rows click");

  // ---- the hit test (the SDK publishes the game's boxes; the unit plants them in the draw's layout) ----
  {
    const jb::View v = Page(151, 10, 12);
    // slot 3's box (y 220..260) = row 10 - 1 + 3 = 12
    int want = 12;
    CHECK(jb::HitRow(v, 500, 240) == want && RowOf(10, 3) == want, "slot 3 at first 10 = row 12 (got %d)", jb::HitRow(v, 500, 240));
    CHECK(jb::HitRow(v, 500, 120) == -1, "slot 0 (the half row) takes no click");
    CHECK(jb::HitRow(v, 500, 720) == -1, "slot 15 (the half row) takes no click");
    CHECK(jb::HitRow(v, 200, 240) == -1, "left of the plates: no row");
  }
  {
    const jb::View v = Page(3, 0, 0);  // 3 rows: slots 1..3 shown
    CHECK(jb::HitRow(v, 500, 150) == 0 && jb::HitRow(v, 500, 230) == 2, "a short list: slot 1 = row 0, slot 3 = row 2");
    CHECK(jb::HitRow(v, 500, 270) == -1, "a slot past the list's end is hidden: no row");
  }

  // ---- the window ----
  CHECK(jb::MaxFirst(151) == 137 && jb::MaxFirst(10) == 0, "the last window");
  CHECK(jb::CursorInWindow(3, 10, 151) == 10 && jb::CursorInWindow(40, 10, 151) == 23 && jb::CursorInWindow(15, 10, 151) == 15,
        "the cursor kept inside [first, first + 13]");
  CHECK(jb::CursorInWindow(9, 0, 5) == 4, "inside the list too");
  CHECK(jb::FirstForTrack(Page(151, 0, 0).track, 140, 151) == 0 && jb::FirstForTrack(Page(151, 0, 0).track, 700, 151) == 137 &&
            jb::FirstForTrack(Page(151, 0, 0).track, 420, 151) == 69,
        "the track: top = row 0, bottom = the last window, middle = half way");
  CHECK(jb::FirstForDrag(10, -80, 40, 151) == 12 && jb::FirstForDrag(10, 80, 40, 151) == 8 && jb::FirstForDrag(1, 200, 40, 151) == 0,
        "a drag up shows later rows; clamped at the top");

  // ---- the goal word (the AskCell word the SDK layer stores: GoalAsk / GoalOf, S115 TIPGREEN3) ----
  {
    namespace ma = wwe2k14::mouse_ask;
    const jb::Goal g{150, 137, jb::kAccept, true};
    const jb::Goal u = jb::GoalOf(jb::GoalAsk(g));
    CHECK(u.live && u.target == 150 && u.first == 137 && u.act == jb::kAccept, "goal word: row, first and act survive (got %d %d %x)",
          u.target, u.first, u.act);
    CHECK(jb::GoalAsk({}).target < 0 && !jb::GoalOf(ma::Ask{}).live, "no goal = the empty ask");
    const jb::Goal k = jb::GoalOf(jb::GoalAsk({4, -1, 0, true}));
    CHECK(k.live && k.target == 4 && k.first == -1 && k.act == 0, "first -1 (the game's window) survives the word (got %d %d)", k.target,
          k.first);
    const jb::Goal z = jb::GoalOf(jb::GoalAsk({0, 0, 0, true}));
    CHECK(z.live && z.target == 0 && z.first == 0, "row 0, first 0 is a live goal, not the empty ask");
    const jb::Goal top = jb::GoalOf(jb::GoalAsk({32766, 65534, jb::kAccept, true}));
    CHECK(top.live && top.target == 32766 && top.first == 65534, "the word's top row / first survive (got %d %d)", top.target, top.first);
    // the step's drop (ClearIf of the word it read) keeps the same row clicked again since (its serial differs): a second action
    ma::AskCell cell;
    cell.Click(jb::GoalAsk(g), ma::Src::kOs);
    const ma::Ask seen = cell.Load();
    cell.Click(jb::GoalAsk(g), ma::Src::kOs);
    CHECK(!cell.ClearIf(seen) && jb::GoalOf(cell.Load()).live, "a re-click of the same row after the step's load survives its drop");
    CHECK(cell.ClearIf(cell.Load()) && !jb::GoalOf(cell.Load()).live, "the word read is dropped");
  }

  // ---- the plan ----
  {
    // a hover two rows down inside the window: the cursor next to it (below), one UP lands there, the window kept
    jb::Plan p = jb::PlanStep(151, 12, 10, {14, -1, 0, true});
    CHECK(p.cursor == 15 && p.press == jb::kUp && p.first == -1 && !p.done, "hover: cursor 15, UP (got cursor %d press %x first %d)",
          p.cursor, p.press, p.first);
    // ... the game moved it: the next fill has nothing more to do
    p = jb::PlanStep(151, 14, 10, {14, -1, 0, true});
    CHECK(p.done && p.press == 0 && p.cursor == -1, "hover reached: done, no press");
    // the list's last row: the neighbour is above it (DOWN lands)
    p = jb::PlanStep(151, 0, 137, {150, -1, 0, true});
    CHECK(p.cursor == 149 && p.press == jb::kDown, "the last row: cursor 149, DOWN");
    // a click: the same walk as a hover (the cursor next to the row, one UP), then A once the game's cursor is on it (JUKEMOUSE review:
    // every click path walks first, so the touch tap policy can tell a select from an enter)
    p = PlanOf(151, 12, 10, {20, -1, jb::kAccept, true});
    CHECK(p.cursor == 21 && p.press == jb::kUp && !p.done && p.first == -1, "click: cursor 21, UP first (got cursor %d press %x)",
          p.cursor, p.press);
    p = PlanOf(151, 20, 10, {20, -1, jb::kAccept, true});
    CHECK(p.cursor == -1 && p.press == jb::kAccept && p.done, "click on the cursor's row: A only");
    // a scroll goal: the window written, the cursor walked into it
    p = jb::PlanStep(151, 12, 10, {40, 30, 0, true});
    CHECK(p.first == 30 && p.cursor == 41 && p.press == jb::kUp, "scroll: first 30, cursor next to 40");
    // a target outside the window with the game's rule: the window moves just enough
    p = jb::PlanStep(151, 12, 10, {30, -1, 0, true});
    CHECK(p.first == 17, "target 30 below the window 10..23: first 17 (got %d)", p.first);
    p = jb::PlanStep(151, 12, 10, {5, -1, 0, true});
    CHECK(p.first == 5, "target 5 above the window: first 5");
    // a goal first that would leave the target outside is pulled in
    p = jb::PlanStep(151, 12, 10, {50, 0, 0, true});
    CHECK(p.first == 37, "first 0 with target 50: pulled to 37 (got %d)", p.first);
    // nothing to do on a bad goal
    CHECK(jb::PlanStep(151, 0, 0, {151, -1, 0, true}).done && jb::PlanStep(151, 0, 0, {151, -1, 0, true}).press == 0, "a row past the end");
    CHECK(jb::PlanStep(0, 0, 0, {0, -1, jb::kAccept, true}).press == 0, "an empty list");
  }

  // ---- touch: the tap policy (src\touch_tap.h) on the click's presses ----
  {
    tt::Disarm();  // the OS mouse: a click ticks the row wherever the cursor was
    CHECK(ClickTicks(151, 12, 10, 20), "mouse click on another row: ticked");
    tt::Arm();  // a tap on a row the cursor is not on: it selects (no tick)
    CHECK(!ClickTicks(151, 12, 10, 20), "first tap on another row: selected, not ticked");
    tt::Arm();  // the second tap, now on the cursor's row: it ticks
    CHECK(ClickTicks(151, 20, 10, 20), "tap on the cursor's row: ticked");
    tt::ArmDrag();  // a sideways drag's click-and-hold on a row: never ticks
    CHECK(!ClickTicks(151, 20, 10, 20), "a drag's press: not ticked");
    tt::Disarm();
  }

  // ---- the legend ----
  CHECK(jb::MixinBitOfPad(0x1000) == 0x10 && jb::MixinBitOfPad(0x2000) == 0x20 && jb::MixinBitOfPad(0x8000) == 0x40 &&
            jb::MixinBitOfPad(0x4000) == 0x80 && jb::MixinBitOfPad(0x0100) == 0x100 && jb::MixinBitOfPad(0x0200) == 0x200 &&
            jb::MixinBitOfPad(0x0001) == 0,
        "legend pad -> press bits");

  // ---- the arrows ----
  {
    jb::Arrows a;
    a.prev = {500, 40, 530, 70, true}, a.next = {700, 40, 730, 70, true};
    CHECK(jb::ArrowAt(a, 510, 50) == -1 && jb::ArrowAt(a, 710, 50) == 1 && jb::ArrowAt(a, 600, 50) == 0, "arrow boxes");
    CHECK(jb::ArrowAt(jb::Arrows{}, 510, 50) == 0, "no header lane: no arrows");
  }

  if (g_fail) {
    std::printf("mouse_jukebox_unit: %d FAILED%s\n", g_fail, g_plant || g_plant_tap ? " (planted twin: expected)" : "");
    return 1;
  }
  std::printf("mouse_jukebox_unit: all passed\n");
  return 0;
}
