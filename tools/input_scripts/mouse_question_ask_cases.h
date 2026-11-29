// S111 QASK: the cases of tools\input_scripts\mouse_question_unit.cpp for src\mouse_question_core.h (the questions' ask, press
// step and hover memory) over a fake guest and a frame clock, plus the planted twins (the old two-atomic ask; no hover reset;
// the press budget kept across the lapses; S111 ARMATOMIC: the source a separate stamp beside the word).
// Included by the unit after its CHECK macro; Env words are kept in a local map.
#pragma once

#include <functional>
#include <map>
#include <vector>

#include "../../src/mouse_question_core.h"
#include "mouse_budget_cases.h"  // S111 BUDGET: the budget-scope case every mouse core's unit runs

namespace qk {

namespace qc = wwe2k14::mouse_question_core;
namespace pr = wwe2k14::mouse_pause_rules;
namespace qr = wwe2k14::mouse_question_rules;
namespace ma = wwe2k14::mouse_ask;

// The old two-atomic ask (MOUSECONFIRM as first built): target and act stored one after the other; `mid` runs between the two
// stores of a click (the game thread's tick landing there). A hover replaces the target and zeroes the act.
struct TwoCell {
  std::atomic<int> target{-1};
  std::atomic<uint32_t> act{0};
  std::atomic<ma::Src> src{ma::Src::kOs};
  std::function<void()> mid;
  ma::Ask Load() const {
    const int t = target.load();
    return {t, act.load(), src.load()};
  }
  bool Aim(int t, ma::Src s) {
    src = s, act = 0, target = t;
    return true;
  }
  void Click(int t, ma::Src s, uint32_t a = 1) {
    src = s, target = t;
    if (mid) mid();
    act = a;
  }
  void Clear() { target = -1, act = 0; }
  bool ClearIf(const ma::Ask& a) {
    int expected = a.target;
    const bool ok = target.compare_exchange_strong(expected, -1);
    if (ok && a.act) act = 0;
    return ok;
  }
};
struct TwoAtomicTraits : qc::Traits {
  using Cell = TwoCell;
};
struct NoHoverResetTraits : qc::Traits {
  static bool HoverStale(const qc::ListKey&, const qc::ListKey&) { return false; }
};
// The press budget kept across the lapses (QASK as first built).
struct BudgetKeptTraits : qc::Traits {
  static void LapseBudget(int&) {}
};

// The step without the script check (S111 ARMSRC2 as not built): what the OS mouse armed is acted on while a script runs.
struct NoScriptCheckTraits : qc::Traits {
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
  void Click(int t, ma::Src s, uint32_t a = 1) {
    stamp = s;
    if (mid) mid();
    word.Click(t, ma::Src::kOs, a);
  }
  void Clear() { word.Clear(); }
  bool ClearIf(const ma::Ask& a) {
    ma::Ask w = a;
    w.src = ma::Src::kOs;
    return word.ClearIf(w);
  }
};
struct SplitStampTraits : qc::Traits {
  using Cell = SplitCell;
};
// S111 ARMSRC2 review: the UI thread's arm landing inside the step's script check, after the step read the group's word and
// source and before it drops it. `mid` runs once, at the `fire`-th Holds call of the step (0 = the back, 1 = the wheel, 2 = the
// ask: Step's order).
struct MidHoldsTraits : qc::Traits {
  static inline std::function<void()> mid;
  static inline int fire = -1;
  static bool Holds(bool script_busy, bool armed_by_script) {
    const bool held = qc::Traits::Holds(script_busy, armed_by_script);
    if (fire-- == 0 && mid) mid(), mid = nullptr;
    return held;
  }
};

struct Env {
  std::map<uint32_t, uint32_t> mem;
  uint32_t Rd(uint32_t a) const {
    auto it = mem.find(a);
    return it == mem.end() ? 0u : it->second;
  }
  void Store(uint32_t a, uint32_t v) { mem[a] = v; }
};

constexpr uint32_t kMenuA = 0x41000000, kWidA = 0x41001000, kMenuB = 0x42000000, kWidB = 0x42001000;

template <class T>
struct Sim {
  Env env;
  qc::StateT<T> s;
  uint64_t frame = 100;
  uint32_t widget = kWidA, menu = kMenuA;
  bool busy = false;          // an input script runs (the step's script_busy)
  int backs = 0;
  std::vector<int> accepted;  // the cursor row of each accept
  Sim() { Open(kWidA, kMenuA, 5); }
  void Open(uint32_t w, uint32_t m, uint32_t rows) {
    widget = w, menu = m;
    env.mem[w + qr::kWidgetCount] = rows;
    env.mem[w + pr::kWidgetCursor] = 0;
  }
  int Cursor() const { return int(env.Rd(widget + pr::kWidgetCursor)); }
  qc::ListKey Key() const {
    qc::ListKey k;
    k.menu = menu, k.widget = widget, k.rows = env.Rd(widget + qr::kWidgetCount), k.epoch = s.epoch.load();
    return k;
  }
  void Fill() {
    ++frame;
    qc::NoteFill(s, widget, frame);
    s.seen = frame;
    const uint32_t bits = qc::Step(s, env, widget, false, frame, busy);
    if (bits & pr::kPressBack) ++backs;
    if (bits & pr::kPressUp) env.mem[widget + pr::kWidgetCursor] = uint32_t(Cursor() - 1);
    if (bits & pr::kPressDown) env.mem[widget + pr::kWidgetCursor] = uint32_t(Cursor() + 1);
    if (bits & pr::kPressAccept) accepted.push_back(Cursor());
  }
  void Frames(int n) {
    for (int i = 0; i < n; ++i) Fill();
  }
  void Hover(int row) { qc::Hover(s, Key(), row); }
  void ClickThen(int row, const std::function<void()>& fn) {  // fn = the game tick landing inside the click's stores
    if constexpr (requires { s.ask.mid; }) {
      s.ask.mid = fn;
      qc::Click(s, Key(), row, pr::kPressAccept);
      s.ask.mid = nullptr;
    } else {
      qc::Click(s, Key(), row, pr::kPressAccept);
      fn();
    }
  }
};

template <class T, class Check>
inline void RunAskCases(Check check) {
  // 1. A click then the reached tick: the cursor is already on the clicked row, the game's tick lands inside the click: the
  //    accept is pressed once (the old pair let the tick's CAS spend the target before the act was stored).
  {
    Sim<T> m;
    m.Frames(1);
    m.env.mem[kWidA + pr::kWidgetCursor] = 3;
    m.ClickThen(3, [&] { m.Frames(1); });
    m.Frames(8);
    check(m.accepted.size() == 1 && m.accepted[0] == 3, "click on the cursor's row, the tick inside the click: one accept", m.accepted.size());
  }
  // 2. A click then a hover elsewhere before the game spends it: the click wins, the clicked row is accepted once.
  {
    Sim<T> m;
    m.Frames(1);
    qc::Click(m.s, m.Key(), 4, pr::kPressAccept);
    m.Hover(2);
    m.Frames(1);
    m.Hover(1);
    m.Frames(12);
    check(m.accepted.size() == 1 && m.accepted[0] == 4, "click 4 then hover 2, 1: the clicked row is accepted once", m.accepted.size());
    m.Hover(1);  // once the click is spent the pointer's next move aims its row
    m.Frames(8);
    check(m.Cursor() == 1 && m.accepted.size() == 1, "after the click the pointer's row is aimed, nothing pressed", m.accepted.size());
  }
  // 3. A value step is the act: a click on the value's right half presses RIGHT-ish bits (kPressDown here) once, not the accept.
  {
    Sim<T> m;
    m.Frames(1);
    m.env.mem[kWidA + pr::kWidgetCursor] = 2;
    qc::Click(m.s, m.Key(), 2, pr::kPressDown);
    m.Frames(1);
    check(m.Cursor() == 3 && m.accepted.empty(), "a click's own act goes out (not the accept)", m.accepted.size());
  }
  // 4. A new question opens: the row the pointer sat on is forgotten, so the same row under the still pointer is aimed again
  //    (another menu object at another address; and the same address after a fill gap).
  {
    Sim<T> m;
    m.Frames(1);
    m.Hover(1);
    m.Frames(6);
    check(m.Cursor() == 1, "question A: hovered row 1 aimed", m.Cursor());
    m.Open(kWidB, kMenuB, 5);  // the next question: its cursor starts on 0
    m.Frames(2);
    m.Hover(1);  // the pointer still sits on row 1, now of the new question
    m.Frames(6);
    check(m.Cursor() == 1, "a new question object: the pointer's row is aimed again", m.Cursor());
    m.frame += 30;  // closed, then the same question re-opened at the same address with its cursor on 0
    m.Frames(1);
    m.env.mem[kWidB + pr::kWidgetCursor] = 0;
    m.Hover(1);
    m.Frames(6);
    check(m.Cursor() == 1, "same address after a fill gap: the pointer's row is aimed again", m.Cursor());
    // a jitter on the same row in the same question does not undo the pad
    m.env.mem[kWidB + pr::kWidgetCursor] = 3;
    m.Hover(1);
    m.Frames(6);
    check(m.Cursor() == 3, "same question, same row: the cursor stays where the pad put it", m.Cursor());
  }
  // 5. The asks of a closed question do not press in the next one at the same address.
  {
    Sim<T> m;
    m.Frames(1);
    qc::Click(m.s, m.Key(), 3, pr::kPressAccept);
    m.frame += 30;
    m.Frames(10);
    check(m.accepted.empty() && m.Cursor() == 0, "the click made as the question closed lapses", m.accepted.size());
  }
  // 5b. S111 ARMSRC2: while a script runs, what the OS mouse armed before it (a click, a wheel, a back) is dropped, never pressed;
  //    what the script's own mouse verbs armed is acted on; per group.
  {
    Sim<T> m;
    m.Frames(1);
    qc::Click(m.s, m.Key(), 3, pr::kPressAccept);
    qc::Wheel(m.s, 2);
    qc::Back(m.s);  // (the SDK layer's Back)
    m.busy = true;
    m.Frames(14);
    check(m.accepted.empty() && m.Cursor() == 0 && m.backs == 0, "OS arms before a script: not acted on", m.accepted.size());
    check(m.s.ask.Load().target == -1, "the OS ask is dropped, not kept for after the script", 0);
    m.busy = false;
    m.Frames(14);
    check(m.accepted.empty() && m.backs == 0, "and still gone once the script ends", m.accepted.size());
  }
  {
    Sim<T> m;
    m.Frames(1);
    m.busy = true;
    {
      wwe2k14::mouse_script::Scope scripted;
      qc::Click(m.s, m.Key(), 3, pr::kPressAccept);
    }
    m.Frames(14);
    check(m.accepted.size() == 1 && m.accepted[0] == 3, "a script's click is accepted", m.accepted.size());
    {
      wwe2k14::mouse_script::Scope scripted;
      qc::Wheel(m.s, -1);
    }
    m.Frames(8);
    check(m.Cursor() == 2, "a script's wheel UP steps the cursor", size_t(m.Cursor()));
    {
      wwe2k14::mouse_script::Scope scripted;
      qc::Back(m.s);
    }
    m.Frames(6);
    check(m.backs == 1, "a script's back is pressed once", size_t(m.backs));
  }
  {
    Sim<T> m;  // a group at a time: an OS wheel before the script is dropped, the script's click still lands
    m.Frames(1);
    qc::Wheel(m.s, 3);
    m.busy = true;
    {
      wwe2k14::mouse_script::Scope scripted;
      qc::Click(m.s, m.Key(), 1, pr::kPressAccept);
    }
    m.Frames(10);
    check(m.accepted.size() == 1 && m.accepted[0] == 1 && m.Cursor() == 1, "OS wheel dropped, the script's click lands", m.accepted.size());
  }
  {
    Sim<T> m;  // S111 ARMSRC2 review: an OS click still pending when a script starts; the script's hover onto another row is
               // refused by it (the click wins) and so arms nothing and stamps nothing: the click stays the OS's and is dropped
    m.Frames(1);
    qc::Click(m.s, m.Key(), 3, pr::kPressAccept);
    m.busy = true;
    {
      wwe2k14::mouse_script::Scope scripted;
      m.Hover(4);
    }
    m.Frames(14);
    check(m.accepted.empty() && m.Cursor() == 0, "a script's hover refused by a pending OS click: the click is not acted on",
          m.accepted.size());
    {
      wwe2k14::mouse_script::Scope scripted;
      m.Hover(4);  // the refused row was not remembered: the script's next move there aims it
    }
    m.Frames(10);
    check(m.Cursor() == 4 && m.accepted.empty(), "then the script's hover aims row 4", size_t(m.Cursor()));
  }
  // S111 ARMATOMIC R1: the game's tick lands inside a script's click (the OS mouse's click on row 4 still pending): the step must
  // not act on the OS click with the script's source (the planted twin split_stamp walks toward row 4 for that tick).
  {
    Sim<T> m;
    m.Frames(1);
    qc::Click(m.s, m.Key(), 4, pr::kPressAccept);
    m.busy = true;
    {
      wwe2k14::mouse_script::Scope scripted;
      m.ClickThen(0, [&] { m.Frames(1); });
    }
    check(m.Cursor() == 0, "a tick inside a script's click: no walk toward the OS click's row (cursor)", size_t(m.Cursor()));
    m.Frames(10);
    check(m.accepted.size() == 1 && m.accepted[0] == 0 && m.Cursor() == 0, "then the script's click is accepted on row 0",
          m.accepted.size());
  }
  // 6. The press budget belongs to the asks of one question (tools\input_scripts\mouse_budget_cases.h): kMaxPresses + 4
  //    questions in a row, each clicked on row 1 with its cursor on 0 (one walking press each), are each accepted (the budget
  //    kept across the lapses ran out at the ninth and dropped every later click on that row).
  {
    struct Adapter {
      Sim<T> m;
      void Lapse(int i) {
        m.Open(i % 2 ? kWidB : kWidA, i % 2 ? kMenuB : kMenuA, 2);  // a new question: its cursor on 0
        m.Frames(1);                                              // its first fill: the asks lapse
      }
      void Click() { qc::Click(m.s, m.Key(), 1, pr::kPressAccept); }
      void Frames(int n) { m.Frames(n); }
      size_t Accepts() const { return m.accepted.size(); }
    } a;
    const int n = qc::kMaxPresses + 4;
    const size_t got = mouse_budget::BudgetScopeAccepts(a, n);
    check(got == size_t(n), "kMaxPresses + 4 questions, each clicked once on row 1: one accept each (accepts)", got);
  }
}

// S111 ARMSRC2 review: the script's own arm (back, wheel, click) written by the UI thread between the step's read of the
// group's (OS) source and its drop is kept: the drop takes only the word it read. One group per run (MidHoldsTraits::fire).
template <class Check>
inline void RunStepRace(Check check) {
  using M = MidHoldsTraits;
  for (int group = 0; group < 3; ++group) {
    Sim<M> m;
    m.Frames(1);
    m.busy = true;
    M::fire = group;
    M::mid = [&m, group] {
      wwe2k14::mouse_script::Scope scripted;
      if (group == 0) qc::Back(m.s);  // (the SDK layer's Back)
      else if (group == 1) qc::Wheel(m.s, 2);
      else qc::Click(m.s, m.Key(), 3, pr::kPressAccept);
    };
    m.Frames(14);
    M::mid = nullptr, M::fire = -1;
    if (group == 0) check(m.backs == 1, "race: the script's back written inside the step's drop is pressed", size_t(m.backs));
    if (group == 1) check(m.Cursor() == 2, "race: the script's wheel written inside the step's drop steps", size_t(m.Cursor()));
    if (group == 2)
      check(m.accepted.size() == 1 && m.accepted[0] == 3, "race: the script's click written inside the step's drop lands",
            m.accepted.size());
  }
}

}  // namespace qk
