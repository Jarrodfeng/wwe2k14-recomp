// S111 MOUSESTATE: unit for src/mouse_pause_core.h (the pause menu mouse's state machine: the asks, their lifetime, the press
// step, the hover memory) over a fake guest memory and a frame clock. Review MOUSEPAUSE asked for request lifetimes tested
// across sequences. Pure: no game, no SDK.
//   mouse_pause_state_unit                 run every case (exit 0 = all pass)
//   mouse_pause_state_unit --plant NAME    NAME = two_atomic (target and select stored as two atomics, the old order: a click's
//                                          select lands after the game dropped its target) | no_hover_reset (the hovered row
//                                          is never forgotten) | no_lapse (the asks survive a gap in the widget's fill) |
//                                          replace_aim (a hover replaces the whole ask: a pending click is dropped by a
//                                          hover onto another row) | budget_kept (the press budget survives the asks' lapse,
//                                          S111 BUDGET) | no_script_check (the step acts on what the OS mouse armed before a
//                                          script started, S111 ARMSRC2) | split_stamp (the source a separate stamp written
//                                          before the word and read after it, the ARMSRC2 form: a tick between the two acts on
//                                          the OS leftover, S111 ARMATOMIC R1): the checks must SEE the plant, so it exits 1
//                                          (prove: expect-fail)
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../../src/mouse_pause_core.h"
#include "mouse_budget_cases.h"  // S111 BUDGET: the budget-scope case every mouse core's unit runs

namespace pc = wwe2k14::mouse_pause_core;
namespace pr = wwe2k14::mouse_pause_rules;
namespace ma = wwe2k14::mouse_ask;
namespace mouse_script = wwe2k14::mouse_script;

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

// The old two-atomic ask: target and select stored one after the other; `mid` runs between the two stores of a click (the
// game thread's tick landing there).
struct TwoCell {
  std::atomic<int> target{-1};
  std::atomic<bool> select{false};
  std::atomic<ma::Src> src{ma::Src::kOs};
  std::function<void()> mid;
  ma::Ask Load() const {
    const int t = target.load();
    return {t, select.load() ? 1u : 0u, src.load()};
  }
  bool Aim(int t, ma::Src s) {
    src = s, target = t;
    return true;
  }
  void Click(int t, ma::Src s, uint32_t = 1) {
    src = s, target = t;
    if (mid) mid();
    select = true;
  }
  void Clear() { target = -1, select = false; }
  bool ClearIf(const ma::Ask& a) {
    int expected = a.target;
    const bool ok = target.compare_exchange_strong(expected, -1);
    if (ok && a.select()) select = false;
    return ok;
  }
};

struct TwoAtomicTraits : pc::Traits {
  using Cell = TwoCell;
};
struct NoHoverResetTraits : pc::Traits {
  static bool HoverStale(const pc::ListKey&, const pc::ListKey&) { return false; }
};
struct NoLapseTraits : pc::Traits {
  static bool Lapse(uint32_t menu, uint32_t, uint64_t, uint64_t last_seen, uint64_t) { return last_seen == 0 && menu == 0; }
};
// The hover that replaces the whole ask (MOUSESTATE as first built): a pending click dies with a hover onto another row.
struct ReplaceAimCell : ma::AskCell {
  bool Aim(int t, ma::Src s) {
    Clear();
    AskCell::Aim(t, s);
    return true;
  }
};
struct ReplaceAimTraits : pc::Traits {
  using Cell = ReplaceAimCell;
};
// The press budget kept across the lapses (MOUSESTATE as first built).
struct BudgetKeptTraits : pc::Traits {
  static void LapseBudget(int&) {}
};

// The step without the script check (S111 ARMSRC2 as not built): what the OS mouse armed is acted on while a script runs.
struct NoScriptCheckTraits : pc::Traits {
  static bool Holds(bool, bool) { return false; }
};
// S111 ARMATOMIC R1: the ARMSRC2 form of the source, a separate stamp beside the word: a click stamps first and writes the word
// after (`mid` runs between the two: the game's tick landing there), the step reads the word first and the stamp after.
struct SplitCell {
  ma::AskCell word;  // the value (its own source left kOs)
  std::atomic<ma::Src> stamp{ma::Src::kOs};
  std::function<void()> mid;
  ma::Ask Load() const {
    ma::Ask a = word.Load();
    a.src = stamp.load();
    return a;
  }
  bool Aim(int t, ma::Src s) {
    if (word.Load().select()) return false;
    stamp = s;
    return word.Aim(t, ma::Src::kOs);
  }
  void Click(int t, ma::Src s, uint32_t act = 1) {
    stamp = s;
    if (mid) mid();
    word.Click(t, ma::Src::kOs, act);
  }
  void Clear() { word.Clear(); }
  bool ClearIf(const ma::Ask& a) {
    ma::Ask w = a;
    w.src = ma::Src::kOs;
    return word.ClearIf(w);
  }
};
struct SplitStampTraits : pc::Traits {
  using Cell = SplitCell;
};
// S111 ARMSRC2 review: the UI thread's arm landing inside the step's script check, after the step read the group's word and
// source and before it drops it. `mid` runs once, at the `fire`-th Holds call of the step (0 = the back, 1 = the wheel, 2 = the
// ask: Step's order).
struct MidHoldsTraits : pc::Traits {
  static inline std::function<void()> mid;
  static inline int fire = -1;
  static bool Holds(bool script_busy, bool armed_by_script) {
    const bool held = pc::Traits::Holds(script_busy, armed_by_script);
    if (fire-- == 0 && mid) mid(), mid = nullptr;
    return held;
  }
};

// The fake guest: words in a map, a frame clock, the pause menu at a fixed address with a pad and a match 2D object.
struct Env {
  std::map<uint32_t, uint32_t> mem;
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const {
    auto it = mem.find(a);
    return it == mem.end() ? 0u : it->second;
  }
  void Store(uint32_t a, uint32_t v) { mem[a] = v; }
  uint64_t Frame() const { return frame; }
  int MouseUser() const { return 0; }
};

constexpr uint32_t kMenu = 0x40000000, kWidget = 0x40001000, kPad = 0x40002000, kPadTable = 0x40003000,
                   kPadArray = 0x40003100, kM2d = 0x40004000;

static void OpenPause(Env& e, uint32_t rows) {
  e.mem[kMenu] = pr::kPauseMenuVtable;
  e.mem[kMenu + pr::kMenuWidget] = kWidget;
  e.mem[kMenu + pr::kMenuRowCount] = rows;
  e.mem[kMenu + pr::kMenuPageKind] = 0;
  e.mem[kWidget + pr::kWidgetOwner] = kMenu + pr::kMenuListener;
  e.mem[kWidget + pr::kWidgetPad] = 0;
  e.mem[kWidget + pr::kWidgetCursor] = 0;
  e.mem[pr::kPadTablePtr] = kPadTable;
  e.mem[kPadTable + pr::kPadTableCount] = 1;
  e.mem[kPadTable + pr::kPadTableArray] = kPadArray;
  e.mem[kPadArray] = kPad;
  e.mem[pr::kMatch2dPtr] = kM2d;
  e.mem[kM2d + pr::kMatch2dState] = pr::kPauseUp;
}

// One game frame with the widget filling; the press bits are played on the widget as the game would (move the cursor, record
// the accept / back).
template <class T>
struct Sim {
  Env env;
  pc::StateT<T> s;
  std::vector<int> accepted;  // the cursor row of each accept
  int backs = 0;
  bool busy = false;  // an input script runs (the step's script_busy)
  Sim() { OpenPause(env, 6); }
  int Cursor() const { return int(env.Rd(kWidget + pr::kWidgetCursor)); }
  uint32_t Fill() {
    const pc::FillResult r = pc::OnFill(s, env, kWidget, kPad, busy);
    if (r.bits & pr::kPressUp) env.mem[kWidget + pr::kWidgetCursor] = uint32_t(Cursor() - 1);
    if (r.bits & pr::kPressDown) env.mem[kWidget + pr::kWidgetCursor] = uint32_t(Cursor() + 1);
    if (r.bits & pr::kPressAccept) accepted.push_back(Cursor());
    if (r.bits & pr::kPressBack) ++backs;
    return r.bits;
  }
  void Frames(int n) {  // n fills, one per frame
    for (int i = 0; i < n; ++i) ++env.frame, Fill();
  }
  void Gap(int n) { env.frame += uint64_t(n); }  // the pause is closed: no fill for n frames
  void Hover(int row) { pc::Hover(s, env, row); }
  void Click(int row) { pc::Click(s, env, row); }
  bool Back() { return pc::Back(s, env); }
  // A click whose select store is preceded by `fn` (the game tick landing between the two stores of the old pair).
  void ClickThen(int row, const std::function<void()>& fn) {
    if constexpr (requires { s.ask.mid; }) {
      s.ask.mid = fn;
      pc::Click(s, env, row);
      s.ask.mid = nullptr;
    } else {
      pc::Click(s, env, row);
      fn();
    }
  }
};

template <class T>
static void RunAll() {
  // 0. The cell itself: a hover never touches a pending click; once it is spent the hover lands; a click replaces any ask.
  {
    typename T::Cell c;
    c.Click(3, ma::Src::kOs);
    const bool aimed = c.Aim(5, ma::Src::kOs);
    CHECK(!aimed && c.Load() == (ma::Ask{3, 1}), "a hover over a pending click: refused, the click stays (%d %u)",
          c.Load().target, c.Load().act);
    CHECK(c.ClearIf(c.Load()), "the game spends the click (the word it read: S114 ARMSERIAL, its serial too)");
    CHECK(c.Aim(5, ma::Src::kOs) && c.Load() == (ma::Ask{5, 0}), "then the hover lands");
    c.Click(2, ma::Src::kOs);
    CHECK(c.Load() == (ma::Ask{2, 1}), "a click replaces a hover");
  }
  // 1. The walk: a hover moves the cursor and presses nothing; a click moves it and accepts once.
  {
    Sim<T> m;
    m.Frames(1);  // the first fill: the widget has the input
    m.Hover(2);
    m.Frames(12);
    CHECK(m.Cursor() == 2 && m.accepted.empty(), "hover: cursor %d accepted %zu", m.Cursor(), m.accepted.size());
    m.Click(4);
    m.Frames(12);
    CHECK(m.Cursor() == 4 && m.accepted.size() == 1 && m.accepted[0] == 4, "click: cursor %d accepts %zu", m.Cursor(),
          m.accepted.size());
    m.Frames(12);
    CHECK(m.accepted.size() == 1, "the accept is spent: %zu", m.accepted.size());
  }
  // 2. Close, re-open at the same address, fill: the asks of the closed pause do not press in the next one.
  {
    Sim<T> m;
    m.Frames(1);
    m.Click(3);  // the pointer clicked just as the pause closed: no fill ran
    m.Gap(20);   // closed; opened again at the same heap address
    m.Frames(12);
    CHECK(m.Cursor() == 0 && m.accepted.empty(), "re-opened at the same address: cursor %d accepted %zu", m.Cursor(),
          m.accepted.size());
    CHECK(m.s.ask.Load().target == -1, "the old ask is gone");
    // an ask made after the re-open stands
    m.Click(2);
    m.Frames(12);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 2, "an ask after the re-open lands: %zu", m.accepted.size());
  }
  // 3. Double right click: one back for two clicks before the fill; none from a click after the close; none carried across a
  //    close into the next pause at the same address.
  {
    Sim<T> m;
    m.Frames(1);
    CHECK(m.Back() && m.Back(), "the pause takes both right clicks");
    m.Frames(6);
    CHECK(m.backs == 1, "two right clicks before the fill: one back (%d)", m.backs);
    m.env.mem[kM2d + pr::kMatch2dState] = 0;  // the back closed the pause
    CHECK(!m.Back(), "a right click after the close asks nothing");
    m.Gap(30);
    m.env.mem[kM2d + pr::kMatch2dState] = pr::kPauseUp;  // opened again, same address
    m.Frames(8);
    CHECK(m.backs == 1, "no back carried into the next pause (%d)", m.backs);
    // a right click the close did not consume (queued, then the pause went away before a fill)
    Sim<T> n;
    n.Frames(1);
    CHECK(n.Back(), "right click taken");
    n.Gap(30);
    n.Frames(8);
    CHECK(n.backs == 0, "a queued back dies with the closed pause (%d)", n.backs);
  }
  // 4. A click whose select arrives without its target: the game dropped the target between the click's two stores (a back).
  //    The select must not stay to accept the next hovered row.
  {
    Sim<T> m;
    m.Frames(1);
    CHECK(m.Back(), "right click taken");
    m.ClickThen(5, [&] { m.Frames(1); });  // the tick lands mid-click: the back clears the ask
    m.Hover(4);
    m.Frames(14);
    CHECK(m.accepted.empty(), "no accept on a row only hovered (accepted %zu, cursor %d)", m.accepted.size(), m.Cursor());
  }
  // 4b. The mouse replaces the ask while the game reaches the target: the accept goes with the click that asked.
  {
    Sim<T> m;
    m.Frames(1);
    m.env.mem[kWidget + pr::kWidgetCursor] = 3;
    m.Hover(3);   // on the cursor already
    m.Click(3);   // click on the same row at once: one accept
    m.Frames(6);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 3, "hover then click on the row the cursor is on: one accept (%zu)",
          m.accepted.size());
  }
  // 5. The hovered row is applied again after the list changes under a still pointer.
  {
    Sim<T> m;
    m.Frames(1);
    m.Hover(1);
    m.Frames(8);
    CHECK(m.Cursor() == 1, "hovered row 1: cursor %d", m.Cursor());
    m.env.mem[kWidget + pr::kWidgetCursor] = 3;  // the player moved it with the pad
    m.Hover(1);                                  // a pointer jitter on the same row: no move
    m.Frames(8);
    CHECK(m.Cursor() == 3, "same row, same page: the cursor stays where the pad put it (%d)", m.Cursor());
    m.env.mem[kMenu + pr::kMenuPageKind] = 1;  // CONTROLS pushed: another list; its cursor starts on 0
    m.env.mem[kMenu + pr::kMenuRowCount] = 4;
    m.env.mem[kWidget + pr::kWidgetCursor] = 0;
    m.Frames(2);
    m.Hover(1);  // the pointer sits on line 1 of the new page
    m.Frames(8);
    CHECK(m.Cursor() == 1, "after a page change the row under the pointer is applied (cursor %d)", m.Cursor());
    // back to the main list, then a close / re-open: the memory also resets on the lapse
    m.env.mem[kMenu + pr::kMenuPageKind] = 0;
    m.env.mem[kMenu + pr::kMenuRowCount] = 6;
    m.env.mem[kWidget + pr::kWidgetCursor] = 0;
    m.Frames(2);
    m.Hover(1);
    m.Frames(8);
    CHECK(m.Cursor() == 1, "page back: row applied (%d)", m.Cursor());
    m.Gap(20);
    m.Frames(1);  // re-opened at the same address and page: the asks lapse, the cursor is back on 0
    m.env.mem[kWidget + pr::kWidgetCursor] = 0;
    m.Hover(1);
    m.Frames(8);
    CHECK(m.Cursor() == 1, "after a close / re-open the pointer's row is applied (%d)", m.Cursor());
  }
  // 6. The wheel and the give-up stay as built.
  {
    Sim<T> m;
    m.Frames(1);
    pc::Wheel(m.s, 2);
    m.Frames(10);
    CHECK(m.Cursor() == 2, "two wheel notches DOWN: cursor %d", m.Cursor());
    m.Click(9);  // not a row of this list
    m.Frames(6);
    CHECK(m.s.ask.Load().target == -1 && m.accepted.empty(), "a target past the rows is dropped");
  }
  // 7. A click commits at click time (PC convention; the main session's S111 MOUSESTATE call): a hover onto another row
  //    while the click is pending does not drop it, the clicked row is accepted; once the click is spent, the pointer's
  //    next move aims its row.
  {
    Sim<T> m;
    m.Frames(1);
    m.Click(4);
    m.Hover(2);   // the pointer left the clicked row before any fill
    m.Frames(1);  // the walk starts
    m.Hover(1);   // another row mid-walk
    m.Frames(12);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 4,
          "click 4, hover 2 then 1 before the accept: the clicked row is accepted (accepts %zu, cursor %d)",
          m.accepted.size(), m.Cursor());
    m.Hover(1);  // the pointer moves on row 1 after the click is spent: its row is aimed now
    m.Frames(8);
    CHECK(m.Cursor() == 1 && m.accepted.size() == 1, "after the click the pointer's row is aimed: cursor %d accepts %zu",
          m.Cursor(), m.accepted.size());
  }
  // S111 ARMSRC2: while a script runs, what the OS mouse armed before it is dropped (never pressed), what the script's own
  // mouse verbs armed is acted on. Per group (the ask, the wheel, the back); with no script the OS mouse's arm stands.
  {
    Sim<T> m;  // the OS mouse armed a click, a wheel and a back; then a script starts
    m.Frames(1);
    m.Click(3);
    pc::Wheel(m.s, 2);
    CHECK(m.Back(), "right click taken");
    m.busy = true;
    m.Frames(14);
    CHECK(m.accepted.empty() && m.Cursor() == 0 && m.backs == 0,
          "OS arms before a script: not acted on (accepts %zu, cursor %d, backs %d)", m.accepted.size(), m.Cursor(), m.backs);
    CHECK(m.s.ask.Load().target == -1, "the OS ask is dropped, not kept for after the script");
    m.busy = false;
    m.Frames(14);
    CHECK(m.accepted.empty() && m.backs == 0, "and still gone once the script ends (accepts %zu, backs %d)", m.accepted.size(),
          m.backs);
  }
  {
    Sim<T> m;  // the script's own verbs arm the same three: all acted on while it runs
    m.Frames(1);
    m.busy = true;
    {
      mouse_script::Scope scripted;
      m.Click(3);
    }
    m.Frames(14);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 3, "a script's click: accepted (accepts %zu)", m.accepted.size());
    {
      mouse_script::Scope scripted;
      pc::Wheel(m.s, -1);
    }
    m.Frames(8);
    CHECK(m.Cursor() == 2, "a script's wheel UP: the cursor steps (%d)", m.Cursor());
    {
      mouse_script::Scope scripted;
      CHECK(m.Back(), "script right click taken");
    }
    m.Frames(6);
    CHECK(m.backs == 1, "a script's back: pressed once (%d)", m.backs);
  }
  {
    Sim<T> m;  // a group at a time: an OS wheel before the script is dropped, the script's click still lands
    m.Frames(1);
    pc::Wheel(m.s, 3);
    m.busy = true;
    {
      mouse_script::Scope scripted;
      m.Click(1);
    }
    m.Frames(10);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 1 && m.Cursor() == 1,
          "OS wheel dropped, the script's click lands on row 1 (accepts %zu, cursor %d)", m.accepted.size(), m.Cursor());
  }
  {
    Sim<T> m;  // the OS hover before the script aimed row 4: not walked while the script runs
    m.Frames(1);
    m.Hover(4);
    m.busy = true;
    m.Frames(10);
    CHECK(m.Cursor() == 0, "OS hover before a script: the cursor stays (%d)", m.Cursor());
  }
  {
    Sim<T> m;  // S111 ARMSRC2 review: an OS click still pending when a script starts; the script's hover onto another row is
               // refused by it (the click wins) and so arms nothing and stamps nothing: the click stays the OS's and is dropped
    m.Frames(1);
    m.Click(3);
    m.busy = true;
    {
      mouse_script::Scope scripted;
      m.Hover(4);
    }
    m.Frames(14);
    CHECK(m.accepted.empty() && m.Cursor() == 0,
          "a script's hover refused by a pending OS click: the click is not acted on (accepts %zu, cursor %d)", m.accepted.size(),
          m.Cursor());
    {
      mouse_script::Scope scripted;
      m.Hover(4);  // the refused row was not remembered: the script's next move there aims it
    }
    m.Frames(10);
    CHECK(m.Cursor() == 4 && m.accepted.empty(), "then the script's hover aims row 4 (cursor %d, accepts %zu)", m.Cursor(),
          m.accepted.size());
  }
  // S111 ARMATOMIC R1: the game's tick lands inside a script's click (the OS mouse's click on row 4 still pending): the step must
  // not act on the OS click with the script's source. One word: the tick sees the OS click with its own source and drops it,
  // or sees the script's click whole; never a mix (the planted twin split_stamp walks toward row 4 for that tick).
  {
    Sim<T> m;
    m.Frames(1);
    m.Click(4);
    m.busy = true;
    {
      mouse_script::Scope scripted;
      m.ClickThen(0, [&] { m.Frames(1); });
    }
    CHECK(m.Cursor() == 0, "a tick inside a script's click: no walk toward the OS click's row (cursor %d)", m.Cursor());
    m.Frames(10);
    CHECK(m.accepted.size() == 1 && m.accepted[0] == 0 && m.Cursor() == 0,
          "then the script's click is accepted on row 0 (accepts %zu, cursor %d)", m.accepted.size(), m.Cursor());
  }
  // S111 BUDGET (tools\input_scripts\mouse_budget_cases.h): the press budget belongs to the asks of one opening of the pause:
  // kMaxPresses + 4 openings, each clicked on row 1 with the cursor on 0 (one walking press each), are each accepted.
  {
    struct Adapter {
      Sim<T> m;
      void Lapse(int) {
        m.Gap(30);  // the pause closed and opened again: its cursor on 0
        m.env.mem[kWidget + pr::kWidgetCursor] = 0;
        m.Frames(1);  // the first fill after the gap: the asks lapse
      }
      void Click() { m.Click(1); }
      void Frames(int n) { m.Frames(n); }
      size_t Accepts() const { return m.accepted.size(); }
    } a;
    const int n = pc::kMaxPresses + 4;
    const size_t got = mouse_budget::BudgetScopeAccepts(a, n);
    CHECK(got == size_t(n), "%d openings, each clicked once on row 1: one accept each (accepts %zu)", n, got);
  }
}

// S111 ARMSRC2 review: the script's own arm (back, wheel, click) written by the UI thread between the step's read of the
// group's (OS) source and its drop is kept: the drop takes only the word it read. One group per run (MidHoldsTraits::fire).
static void RunStepRace() {
  using M = MidHoldsTraits;
  for (int group = 0; group < 3; ++group) {
    Sim<M> m;
    m.Frames(1);
    m.busy = true;
    M::fire = group;
    M::mid = [&m, group] {
      mouse_script::Scope scripted;
      if (group == 0) m.Back();
      else if (group == 1) pc::Wheel(m.s, 2);
      else m.Click(3);
    };
    m.Frames(14);
    M::mid = nullptr, M::fire = -1;
    if (group == 0) CHECK(m.backs == 1, "race: the script's back written inside the step's drop is pressed (%d)", m.backs);
    if (group == 1) CHECK(m.Cursor() == 2, "race: the script's wheel written inside the step's drop steps (cursor %d)", m.Cursor());
    if (group == 2)
      CHECK(m.accepted.size() == 1 && m.accepted[0] == 3, "race: the script's click written inside the step's drop lands (accepts %zu)",
            m.accepted.size());
  }
}

int main(int argc, char** argv) {
  std::string plant;
  if (argc >= 3 && std::strcmp(argv[1], "--plant") == 0) plant = argv[2];
  if (plant.empty()) RunAll<pc::Traits>(), RunStepRace();
  else if (plant == "two_atomic") RunAll<TwoAtomicTraits>();
  else if (plant == "no_hover_reset") RunAll<NoHoverResetTraits>();
  else if (plant == "no_lapse") RunAll<NoLapseTraits>();
  else if (plant == "replace_aim") RunAll<ReplaceAimTraits>();
  else if (plant == "budget_kept") RunAll<BudgetKeptTraits>();
  else if (plant == "no_script_check") RunAll<NoScriptCheckTraits>();
  else if (plant == "split_stamp") RunAll<SplitStampTraits>();
  else {
    std::printf("unknown plant %s\n", plant.c_str());
    return 2;
  }
  std::printf("mouse_pause_state_unit: %d failed%s%s\n", g_fail, plant.empty() ? "" : " (plant ",
              plant.empty() ? "" : (plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
