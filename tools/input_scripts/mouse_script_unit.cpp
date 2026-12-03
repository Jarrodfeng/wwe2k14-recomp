// S111 MOUSEVERBS: unit for src/mouse_script_core.h (the input script's mouse verbs: parse, pointer, pixel <-> screen, the event-source gate)
// and src/mouse_ask.h (S111 ARMATOMIC: the armed words, each carrying who armed it). Pure: no game, no window.
//   mouse_script_unit                 run every case on the real gate, the real arm-source rule and the real words (exit 0 = all pass),
//                                     then the same cases on each planted twin: they must FAIL (`global_unblock`: a gate that lets the OS
//                                     mouse in once the script used the mouse; `scripted_passes_mnk`; `process_wide_flag`: the steps consume
//                                     ANY armed state once a mouse verb ran in the process, the builder's first form; `clear_after_read`:
//                                     a step reads a word's source, then clears the word whatever it holds by then, the ARMSRC2 form of the
//                                     grid / slot / UI list / arena steps, S111 ARMATOMIC R2)
//   mouse_script_unit --plant NAME    NAME = global_unblock | scripted_passes_mnk | process_wide_flag | clear_after_read: only that twin;
//                                     exit 0 only when the cases SEE it (a case fails)
// check-args:
// Production order driven: Parse (the script's load) -> Pointer::Resolve (the step, game thread) -> Scope + Held (the listener's
// MouseHeld, UI thread, per event) -> PixelToUi (the listener's ToUi) on the pixel UiToPixel made; Scope + ArmedBy into the word (the
// listener's arm, UI thread) -> the word's source + StepHolds (the menus' per-frame step, game thread, src\mouse_menu.h StepHolds,
// mouse_ask::Unheld).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <cstring>
#include <functional>
#include <string>
#include <thread>

#include "../../src/mouse_script_core.h"

using namespace wwe2k14::mouse_script;

static int g_fail = 0;
#define CHECK(c, ...)                           \
  do {                                          \
    if (!(c)) {                                 \
      ++g_fail;                                 \
      std::printf("FAIL line %d: ", __LINE__);  \
      std::printf(__VA_ARGS__);                 \
      std::printf("\n");                        \
    }                                           \
  } while (0)

static bool Ok(const char* cmd, const char* args, Verb& v) {
  std::string why;
  return Parse(cmd, args, v, why);
}

static void ParseCases() {
  Verb v;
  CHECK(Ok("mouse_move", "640 360", v) && v.kind == Kind::kMove && v.ux == 640 && v.uy == 360 && v.has_xy, "move 640 360");
  CHECK(Ok("mouse_move", "  12.5   700 ", v) && v.ux == 12.5f && v.uy == 700, "move with spaces and a fraction");
  CHECK(!Ok("mouse_move", "640", v), "move with one number");
  CHECK(!Ok("mouse_move", "640 360 1", v), "move with three numbers");
  CHECK(!Ok("mouse_move", "a b", v), "move with words");
  CHECK(!Ok("mouse_move", "1280 10", v), "x = 1280 is outside the 1280 wide screen");
  CHECK(!Ok("mouse_move", "10 720", v), "y = 720 is outside");
  CHECK(!Ok("mouse_move", "-1 10", v), "negative x");
  CHECK(Ok("mouse_move", "1279 719", v), "the last pixel is inside");
  CHECK(Ok("mouse_click", "left", v) && v.kind == Kind::kClick && !v.right && !v.has_xy, "click left");
  CHECK(Ok("mouse_click", "right 100 200", v) && v.right && v.has_xy && v.ux == 100 && v.uy == 200, "click right 100 200");
  CHECK(!Ok("mouse_click", "", v), "click with no button");
  CHECK(!Ok("mouse_click", "middle", v), "click middle");
  CHECK(!Ok("mouse_click", "left 100", v), "click with one coordinate");
  CHECK(!Ok("mouse_click", "left 100 200 3", v), "click with a third number");
  CHECK(!Ok("mouse_click", "left 5000 200", v), "click outside the screen");
  CHECK(Ok("mouse_wheel", "3", v) && v.kind == Kind::kWheel && v.notches == 3, "wheel 3");
  CHECK(Ok("mouse_wheel", "-2", v) && v.notches == -2, "wheel -2");
  CHECK(!Ok("mouse_wheel", "0", v), "wheel 0");
  CHECK(!Ok("mouse_wheel", "1.5", v), "wheel 1.5");
  CHECK(!Ok("mouse_wheel", "51", v), "wheel 51");
  CHECK(!Ok("mouse_wheel", "1 2", v), "wheel with two numbers");
  CHECK(!Ok("mouse_wheel", "", v), "wheel with none");
  CHECK(!Ok("mouse_jump", "1", v), "not a mouse verb");
  CHECK(IsVerb("mouse_move") && IsVerb("mouse_click") && IsVerb("mouse_wheel") && !IsVerb("mouse"), "IsVerb");
}

static void PointerCases() {
  Pointer p;
  std::string why;
  Verb c;
  Ok("mouse_click", "left", c);
  CHECK(!p.Resolve(c, why) && !why.empty(), "a click with no position and none before is refused");
  Verb m;
  Ok("mouse_move", "300 400", m);
  CHECK(p.Resolve(m, why), "move resolves");
  CHECK(p.Resolve(c, why) && c.has_xy && c.ux == 300 && c.uy == 400, "the click lands on the last point");
  Verb c2;
  Ok("mouse_click", "right 10 20", c2);
  CHECK(p.Resolve(c2, why), "positioned click resolves");
  Verb c3;
  Ok("mouse_click", "left", c3);
  CHECK(p.Resolve(c3, why) && c3.ux == 10 && c3.uy == 20, "a positioned click is the new last point");
  Verb w;
  Ok("mouse_wheel", "2", w);
  Pointer fresh;
  CHECK(fresh.Resolve(w, why), "a wheel needs no position");
}

static void PixelCases() {
  struct Win { float w, h; bool plain; };
  const Win wins[] = {{1280, 720, true}, {1920, 1080, true}, {2560, 1080, false}, {1000, 1000, false}, {1920, 1080, false}};
  for (const Win& win : wins) {
    for (float ux : {0.0f, 1.0f, 100.0f, 640.0f, 1000.0f, 1279.0f}) {
      for (float uy : {0.0f, 1.0f, 360.0f, 719.0f}) {
        int32_t x = 0, y = 0;
        UiToPixel(ux, uy, win.w, win.h, win.plain, x, y);
        float bx = 0, by = 0;
        PixelToUi(float(x), float(y), win.w, win.h, win.plain, bx, by);
        const float tol = std::max(1.0f, std::max(kUiW / win.w, kUiH / win.h) * 1.5f);  // one pixel's worth of the screen, rounded
        CHECK(std::fabs(bx - ux) <= tol && std::fabs(by - uy) <= tol, "%gx%g plain=%d (%g,%g) -> px (%d,%d) -> (%g,%g)", win.w, win.h, win.plain,
              ux, uy, x, y, bx, by);
      }
    }
  }
  int32_t x, y;
  UiToPixel(640, 360, 1920, 1080, true, x, y);
  CHECK(x == 960 && y == 540, "centre of a 1920x1080 window");
  UiToPixel(640, 360, 2560, 1080, false, x, y);  // 16:9 centred in a wide window: pillar boxes of 320 px
  CHECK(x == 1280 && y == 540, "centre of a 2560x1080 window (centred 16:9)");
  UiToPixel(0, 0, 2560, 1080, false, x, y);
  CHECK(x == 320 && y == 0, "the screen's corner in the centred 16:9");
  CHECK(WheelScrollY(3) == -360 && WheelScrollY(-1) == 120, "the wheel: + = DOWN = negative scroll_y (the listener's -scroll_y / 120)");
}

// The gate, as the listener's MouseHeld uses it. `gate` is the rule under test (the real one, or a planted twin).
using Gate = std::function<bool(bool mnk, bool busy, bool scripted)>;

static void GateCases(const Gate& gate, const char* label) {
  // No script: the OS mouse works, a keyboard-as-pad mapping still holds it.
  CHECK(!gate(false, false, false), "%s: no script, OS mouse passes", label);
  CHECK(gate(true, false, false), "%s: mnk mouse mapping holds the OS mouse", label);
  // A script runs: the OS mouse is dropped, the scripted event passes.
  CHECK(gate(false, true, false), "%s: script running, OS mouse dropped", label);
  CHECK(!gate(false, true, true), "%s: script running, scripted event passes", label);
  // A scripted event never passes the keyboard mapping's hold.
  CHECK(gate(true, true, true), "%s: scripted event does not pass the mnk mouse mapping", label);
  // The script's mouse use must not let the OS in: the next OS event, after scripted ones, is still dropped.
  bool dropped = true;
  for (int i = 0; i < 3; ++i) {
    (void)gate(false, true, true);                 // scripted events came
    dropped = dropped && gate(false, true, false);  // ... an OS event between them
  }
  CHECK(dropped, "%s: an OS event between scripted ones is still dropped", label);
}

// The planted twins: a gate that lets the OS mouse in once the script used the mouse (a global switch), and one that lets the
// scripted event through the keyboard mapping's hold.
static Gate GlobalUnblock() {
  auto used = std::make_shared<bool>(false);
  return [used](bool mnk, bool busy, bool scripted) {
    if (scripted) *used = true;
    return mnk || (busy && !*used);
  };
}
static Gate ScriptedPassesMnk() {
  return [](bool mnk, bool busy, bool scripted) { return scripted ? false : (mnk || busy); };
}

static void ScopeCases() {
  CHECK(!Scripted(), "no scope: an OS event is not scripted");
  {
    Scope s;
    CHECK(Scripted(), "inside the scope the event is scripted");
    bool other = true;
    std::thread t([&] { other = Scripted(); });  // the game thread (or any other) never sees the UI thread's mark
    t.join();
    CHECK(!other, "the mark is per thread: another thread's event is not scripted");
  }
  CHECK(!Scripted(), "after the scope the next OS event is not scripted again");
  // The listener's real use: Held(mnk, busy, Scripted()) with the Scope around the delivered call only.
  const bool busy = true;
  CHECK(Held(false, busy, Scripted()), "OS event (no scope) during a script: held");
  {
    Scope s;
    CHECK(!Held(false, busy, Scripted()), "scripted event (scope) during a script: passes");
  }
  CHECK(Held(false, busy, Scripted()), "the OS event after it: held again");
}

// The armed state's source (S111 ARMATOMIC: src\mouse_ask.h, the source is part of the word the listener's arm writes, read with it
// by the step). `stamp` = the listener's arm (UI thread, inside the Scope when the event is scripted); `holds` = the step's rule (game
// thread). (Before ARMATOMIC these cases ran on a separate ArmSource stamp; the rule they check is the same.)
using wwe2k14::mouse_ask::AskCell;
struct ArmRule {
  std::function<void(AskCell&)> stamp;
  std::function<bool(bool busy, const AskCell&)> holds;
};
static ArmRule RealArm() {
  return {[](AskCell& a) { a.Click(1, ArmedBy()); }, [](bool busy, const AskCell& a) { return StepHolds(busy, a.Load().scripted()); }};
}
// The planted twin: the builder's first form (g_script_mouse_used, never reset): once any scripted event armed anything in the
// process, every step consumes every armed state, whoever armed it.
static ArmRule ProcessWideFlag() {
  auto used = std::make_shared<bool>(false);
  return {[used](AskCell& a) {
            a.Click(1, ArmedBy());
            if (Scripted()) *used = true;
          },
          [used](bool busy, const AskCell&) { return busy && !*used; }};
}

static void ArmCases(const ArmRule& r, const char* label) {
  {  // no script: what the OS mouse armed moves the menu
    AskCell a;
    r.stamp(a);
    CHECK(!r.holds(false, a), "%s: no script, an OS arm is consumed", label);
  }
  {  // an OS leftover (armed before the script started): held while the script runs
    AskCell a;
    r.stamp(a);
    CHECK(r.holds(true, a), "%s: an OS leftover is held while a script runs", label);
  }
  {  // the script's own event: consumed while the script runs
    AskCell a;
    {
      Scope s;
      r.stamp(a);
    }
    CHECK(!r.holds(true, a), "%s: a scripted arm is consumed while the script runs", label);
  }
  {  // the script drives one group (the list): an OS leftover in another (the grid) stays held
    AskCell grid, list;
    r.stamp(grid);
    {
      Scope s;
      r.stamp(list);
    }
    CHECK(!r.holds(true, list), "%s: the scripted group is consumed", label);
    CHECK(r.holds(true, grid), "%s: an OS leftover in another group is still held after a scripted arm", label);
  }
  {  // a later script that never drives the mouse: an OS leftover from before it is held (an earlier script's verbs do not carry)
    AskCell a;
    r.stamp(a);
    CHECK(r.holds(true, a), "%s: a later pad-only script still holds an OS leftover", label);
  }
  {  // a group the script armed, then the OS re-armed after the script: the newest source counts
    AskCell a;
    {
      Scope s;
      r.stamp(a);
    }
    r.stamp(a);
    CHECK(r.holds(true, a), "%s: re-armed by the OS: held again while a script runs", label);
    CHECK(!r.holds(false, a), "%s: ... and consumed with no script", label);
  }
  CHECK(StepHolds(true, false) && !StepHolds(true, true) && !StepHolds(false, false) && !StepHolds(false, true), "%s: StepHolds table",
        label);
}

// ---- S111 ARMATOMIC: the armed words themselves (src\mouse_ask.h)
namespace ma = wwe2k14::mouse_ask;

// S111 ARMATOMIC review: an arm names its source or it does not compile. A value alone (`Click({list, item, after})`: its `src`
// member left to the default kOs) is no arm: a script's click armed that way would be dropped as an OS leftover while the script runs.
template <class C, class V>
concept ArmsWithoutSource = requires(C c, V v) { c.Click(v); } || requires(C c, V v) { c.Aim(v); };
static_assert(!ArmsWithoutSource<ma::AskCell, ma::Ask>, "an AskCell arm must take its source as its own argument");
static_assert(!ArmsWithoutSource<ma::KeyedCell, ma::Keyed>, "a KeyedCell arm must take its source as its own argument");

// S114 ARMSERIAL: a step loads a word, the UI thread stores an IDENTICAL arm (the same key clicked again: "ll" typed, the same wheel
// turn again), then the step drops the word it read: the new arm must stand. `Ask` / `Count` are the cells under test; the planted
// twin (`no_serial`) is the ARMATOMIC cell, whose drop compares the value only.
template <class Ask, class Count>
static void SerialCases(const char* label) {
  {
    Ask c;
    c.Click(7, ma::Src::kOs);
    const ma::Ask read = c.Load();  // the step's one load
    c.Click(7, ma::Src::kOs);        // the same key clicked again
    CHECK(!c.ClearIf(read) && c.Load().target == 7 && c.Load().select(),
          "%s: ask: an identical click stored after the step's load survives the drop of the word read", label);
    CHECK(c.ClearIf(c.Load()) && c.Load().target == -1, "%s: ask: ... and the next step spends it", label);
    c.Aim(3, ma::Src::kOs);
    const ma::Ask hover = c.Load();
    c.Aim(3, ma::Src::kOs);  // a hover onto the same row again (it re-arms the walk)
    CHECK(!c.ClearIf(hover) && c.Load().target == 3, "%s: ask: an identical hover since stands", label);
    c.Clear();
    const ma::Ask empty = c.Load();
    CHECK(c.ClearIf(empty) && c.Load().target == -1, "%s: ask: an empty word read is dropped as read (its serial kept)", label);
  }
  {
    Count w;
    w.Set(1, ma::Src::kOs);
    const ma::Count read = w.Load();
    w.Set(1, ma::Src::kOs);  // a second right click's back before the step's drop
    CHECK(!w.ClearIf(read) && w.Load().n == 1, "%s: count: an identical back stored after the load survives the drop", label);
    w.Clear();
    w.Add(2, ma::Src::kOs, -4, 4);
    const ma::Count two = w.Load();
    w.SpendOne(), w.Add(1, ma::Src::kOs, -4, 4);  // a notch spent, then one more notch: the same 2
    CHECK(!w.ClearIf(two) && w.Load().n == 2, "%s: count: a notch added back to the same count stands", label);
    w.Turn(-1, ma::Src::kOs, -4, 4);
    CHECK(w.Load().n == -1, "%s: count: a turn the other way starts over (%d)", label, w.Load().n);
    w.Turn(-2, ma::Src::kOs, -4, 4);
    CHECK(w.Load().n == -3, "%s: count: a turn the same way adds", label);
    w.Turn(1, ma::Src::kScript, -4, 4);
    CHECK(w.Load().n == 1 && w.Load().scripted(), "%s: count: another source's turn replaces the leftover", label);
    // A wheel event under one detent (mouse_menu.h Listener::OnMouseWheel: scroll_y / kScrollPerDetent rounds to 0, a touchpad's
    // small scroll) is no turn the other way: the lines still pending stay (the CONTROLS page's old rule: only an opposite sign
    // starts over).
    w.Turn(0, ma::Src::kScript, -4, 4);
    CHECK(w.Load().n == 1, "%s: count: a turn of no notch keeps the lines still pending (%d)", label, w.Load().n);
    w.Turn(0, ma::Src::kScript, -4, 4), w.Turn(-1, ma::Src::kScript, -4, 4);
    CHECK(w.Load().n == -1, "%s: count: ... and a turn the other way after it still starts over (%d)", label, w.Load().n);
  }
}
// The planted twin: the ARMATOMIC cells (no serial): the drop compares the value, so an identical arm since is dropped with it.
struct NoSerialAsk : ma::AskCell {
  bool ClearIf(const ma::Ask& seen) {
    const ma::Ask now = Load();
    return now == seen && ma::AskCell::ClearIf(now);
  }
};
struct NoSerialCount : ma::CountCell {
  bool ClearIf(const ma::Count& seen) {
    const ma::Count now = Load();
    return now == seen && ma::CountCell::ClearIf(now);
  }
};

// Each word keeps its value and its source together: every field through a store and a load, the hover / click rule, the counts.
static void CellCases() {
  {
    ma::AskCell c;
    c.Click(5, ma::Src::kScript, 0x10);
    CHECK(c.Load() == (ma::Ask{5, 0x10, ma::Src::kScript}), "ask: target, act and source through one word");
    CHECK(!c.Aim(2, ma::Src::kOs) && c.Load().scripted(), "ask: a hover over a pending click is refused, the click keeps its source");
    const ma::Ask read = c.Load();
    CHECK(c.ClearIf(read) && c.Load() == ma::Ask{}, "ask: the step spends the click it read");
    CHECK(c.Aim(ma::RowCol(3, 22), ma::Src::kOs) && ma::RowOf(c.Load().target) == 3 && ma::ColOf(c.Load().target) == 22 &&
              !c.Load().scripted() && !c.Load().select(),
          "ask: a grid cell (row 3, column 22) as one target");
    ma::Ask other = c.Load();
    other.src = ma::Src::kScript;
    CHECK(!c.ClearIf(other), "ask: a drop of the same target with another source fails");
  }
  {
    ma::KeyedCell k;
    k.Click({0x82A01234u, 23, 0x1000}, ma::Src::kScript);
    CHECK(k.Load() == (ma::Keyed{0x82A01234u, 23, 0x1000, ma::Src::kScript}), "keyed: list, item, press and source through one word");
    CHECK(!k.Aim({0x82A01234u, 2, 0}, ma::Src::kOs), "keyed: a hover over a pending click is refused");
    k.Click({0x40000000u, -1, 0x0200}, ma::Src::kOs);
    CHECK(k.Load().target == -1 && k.Load().act == 0x0200 && k.Load().key == 0x40000000u, "keyed: a header button (no item)");
    k.Clear();
    CHECK(k.Aim({0x40000000u, 1, 0}, ma::Src::kScript) && k.Load().target == 1 && k.Load().scripted(), "keyed: a page mark / hover");
  }
  {
    ma::CountCell w;
    w.Add(3, ma::Src::kOs, -4, 4);
    w.Add(3, ma::Src::kOs, -4, 4);
    CHECK(w.Load() == (ma::Count{4, ma::Src::kOs}), "count: notches of one source add up, clamped");
    w.Add(-1, ma::Src::kScript, -4, 4);
    CHECK(w.Load() == (ma::Count{-1, ma::Src::kScript}), "count: another source's notches replace the leftover, never mix");
    CHECK(w.SpendOne() == -1 && w.SpendOne() == 0 && w.Load().scripted(), "count: one notch spent at a time, the source kept");
    w.Set(1, ma::Src::kOs);
    CHECK(w.Take() == (ma::Count{1, ma::Src::kOs}) && w.Load() == ma::Count{}, "count: a back taken once");
  }
  SerialCases<ma::AskCell, ma::CountCell>("real");
  {  // no script: the step keeps what the OS mouse armed
    ma::AskCell c;
    c.Click(4, ma::Src::kOs);
    const auto s = ma::Unheld(c, [](bool by_script) { return StepHolds(false, by_script); });
    CHECK(!s.dropped && s.value.target == 4 && c.Load().target == 4, "Unheld: no script, the OS arm stands");
  }
}

// The step's script check of one group, with `mid` (the UI thread's arm) landing between its read of the word and its drop.
// Real: mouse_ask::Unheld (one load, ClearIf). The planted twin: read the source, clear the word whatever it holds by then.
struct RealDrop {
  template <class Cell>
  void operator()(Cell& c, bool busy, const std::function<void()>& mid) const {
    ma::Unheld(c, [&](bool by_script) {
      const bool held = StepHolds(busy, by_script);
      mid();
      return held;
    });
  }
};
struct ClearAfterRead {
  template <class Cell>
  void operator()(Cell& c, bool busy, const std::function<void()>& mid) const {
    const bool held = StepHolds(busy, c.Load().scripted());
    mid();
    if (held) c.Clear();
  }
};

// One group: the OS mouse armed it before the script started; while the script runs the step reads it (held) and the script's
// own arm lands before the drop: the word must hold the script's arm afterwards (the step acts on it next).
template <class Cell, class Drop, class OsArm, class ScriptArm, class Kept>
static void LostArmCase(const char* label, const char* group, OsArm os_arm, ScriptArm script_arm, Kept kept) {
  Cell c;
  os_arm(c);
  Drop{}(c, true, [&] {
    Scope s;
    script_arm(c);
  });
  CHECK(kept(c.Load()), "%s: %s: the script's arm written inside the step's drop is kept", label, group);
}

// Every armed group of the menu steps (src\mouse_menu.h: SmartMenu, Grid, Slots, UiLists, Arena; src\mouse_pause_core.h and
// src\mouse_question_core.h), each with its own word.
template <class Drop>
static void GroupCases(const char* label) {
  const uint32_t kList = 0x40000000u, kList2 = 0x40000100u, kNodes = 0x40001000u;
  LostArmCase<ma::AskCell, Drop>(label, "SmartMenu / pause / question ask",
      [](ma::AskCell& c) { c.Click(3, ArmedBy()); }, [](ma::AskCell& c) { c.Click(5, ArmedBy()); },
      [](const ma::Ask& a) { return a.target == 5 && a.select() && a.scripted(); });
  LostArmCase<ma::AskCell, Drop>(label, "grid cell",
      [](ma::AskCell& c) { c.Click(ma::RowCol(1, 2), ArmedBy()); }, [](ma::AskCell& c) { c.Click(ma::RowCol(0, 4), ArmedBy()); },
      [](const ma::Ask& a) { return a.target == ma::RowCol(0, 4) && a.scripted(); });
  LostArmCase<ma::AskCell, Drop>(label, "player slot (a hover)",
      [](ma::AskCell& c) { c.Aim(1, ArmedBy()); }, [](ma::AskCell& c) { c.Aim(2, ArmedBy()); },
      [](const ma::Ask& a) { return a.target == 2 && !a.select() && a.scripted(); });
  LostArmCase<ma::AskCell, Drop>(label, "arena tile",
      [](ma::AskCell& c) { c.Click(ma::RowCol(1, 1), ArmedBy()); }, [](ma::AskCell& c) { c.Click(ma::RowCol(2, 0), ArmedBy()); },
      [](const ma::Ask& a) { return a.target == ma::RowCol(2, 0) && a.scripted(); });
  LostArmCase<ma::KeyedCell, Drop>(label, "UI list item",
      [=](ma::KeyedCell& c) { c.Click({kList, 3, 0x1000}, ArmedBy()); },
      [=](ma::KeyedCell& c) { c.Click({kList2, 1, 0x0008}, ArmedBy()); },
      [=](const ma::Keyed& k) { return k.key == kList2 && k.target == 1 && k.act == 0x0008 && k.scripted(); });
  LostArmCase<ma::KeyedCell, Drop>(label, "UI list header button",
      [=](ma::KeyedCell& c) { c.Click({kNodes, -1, 0x0100}, ArmedBy()); },
      [=](ma::KeyedCell& c) { c.Click({kNodes, -1, 0x0200}, ArmedBy()); },
      [](const ma::Keyed& k) { return k.act == 0x0200 && k.scripted(); });
  LostArmCase<ma::KeyedCell, Drop>(label, "UI list page mark",
      [=](ma::KeyedCell& c) { c.Click({kNodes, 2, 0}, ArmedBy()); }, [=](ma::KeyedCell& c) { c.Click({kNodes, 1, 0}, ArmedBy()); },
      [](const ma::Keyed& k) { return k.target == 1 && k.scripted(); });
  LostArmCase<ma::KeyedCell, Drop>(label, "arena header button",
      [](ma::KeyedCell& c) { c.Click({0, -1, 0x0100}, ArmedBy()); }, [](ma::KeyedCell& c) { c.Click({0, -1, 0x0200}, ArmedBy()); },
      [](const ma::Keyed& k) { return k.act == 0x0200 && k.scripted(); });
  LostArmCase<ma::KeyedCell, Drop>(label, "arena page mark",
      [](ma::KeyedCell& c) { c.Click({0, 2, 0}, ArmedBy()); }, [](ma::KeyedCell& c) { c.Click({0, 0, 0}, ArmedBy()); },
      [](const ma::Keyed& k) { return k.target == 0 && k.scripted(); });
  LostArmCase<ma::CountCell, Drop>(label, "SmartMenu / arena / pause / question wheel",
      [](ma::CountCell& c) { c.Add(3, ArmedBy(), -4, 4); }, [](ma::CountCell& c) { c.Add(-1, ArmedBy(), -4, 4); },
      [](const ma::Count& n) { return n.n == -1 && n.scripted(); });
  LostArmCase<ma::CountCell, Drop>(label, "pause / question back",
      [](ma::CountCell& c) { c.Set(1, ArmedBy()); }, [](ma::CountCell& c) { c.Set(1, ArmedBy()); },
      [](const ma::Count& n) { return n.n == 1 && n.scripted(); });
  {  // and the OS leftover alone (no arm inside the drop) is dropped, never kept for after the script
    ma::AskCell c;
    c.Click(3, ArmedBy());
    Drop{}(c, true, [] {});
    CHECK(c.Load().target == -1, "%s: an OS leftover alone is dropped while a script runs", label);
  }
}

int main(int argc, char** argv) {
  std::string plant;
  for (int i = 1; i < argc; ++i)
    if (!std::strcmp(argv[i], "--plant") && i + 1 < argc) plant = argv[++i];
  if (!plant.empty()) {
    if (plant != "global_unblock" && plant != "scripted_passes_mnk" && plant != "process_wide_flag" && plant != "clear_after_read" &&
        plant != "no_serial") {
      std::printf("unknown plant %s\n", plant.c_str());
      return 2;
    }
    if (plant == "no_serial")
      SerialCases<NoSerialAsk, NoSerialCount>(plant.c_str());
    else if (plant == "process_wide_flag")
      ArmCases(ProcessWideFlag(), plant.c_str());
    else if (plant == "clear_after_read")
      GroupCases<ClearAfterRead>(plant.c_str());
    else
      GateCases(plant == "global_unblock" ? GlobalUnblock() : ScriptedPassesMnk(), plant.c_str());
    const bool seen = g_fail > 0;
    std::printf("mouse_script_unit --plant %s: %s (%d case(s) failed)\n", plant.c_str(), seen ? "SEEN" : "NOT SEEN", g_fail);
    return seen ? 0 : 1;
  }
  ParseCases();
  PointerCases();
  PixelCases();
  ScopeCases();
  GateCases([](bool mnk, bool busy, bool scripted) { return Held(mnk, busy, scripted); }, "real");
  ArmCases(RealArm(), "real");
  CellCases();
  GroupCases<RealDrop>("real");
  const int real_fails = g_fail;
  int blind = 0;
  for (const char* name : {"global_unblock", "scripted_passes_mnk", "process_wide_flag", "clear_after_read", "no_serial"}) {
    g_fail = 0;
    if (std::strcmp(name, "no_serial") == 0)
      SerialCases<NoSerialAsk, NoSerialCount>(name);
    else if (std::strcmp(name, "process_wide_flag") == 0)
      ArmCases(ProcessWideFlag(), name);
    else if (std::strcmp(name, "clear_after_read") == 0)
      GroupCases<ClearAfterRead>(name);
    else
      GateCases(std::strcmp(name, "global_unblock") == 0 ? GlobalUnblock() : ScriptedPassesMnk(), name);
    const bool seen = g_fail > 0;
    std::printf("planted twin %s: %s\n", name, seen ? "seen failing" : "NOT SEEN (the cases are blind to it)");
    if (!seen) ++blind;
  }
  g_fail = real_fails + blind;
  std::printf("mouse_script_unit: %s\n", g_fail ? "FAIL" : "all pass");
  return g_fail ? 1 : 0;
}
