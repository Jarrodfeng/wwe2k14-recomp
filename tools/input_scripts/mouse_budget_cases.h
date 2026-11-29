// S111 BUDGET: the budget-scope case every Env-templated mouse core's unit runs (tools\input_scripts\mouse_pause_state_unit.cpp
// for src\mouse_pause_core.h, mouse_question_unit.cpp for src\mouse_question_core.h, mouse_smart_unit.cpp for
// src\mouse_smart_core.h). Each core's walk gives up on a target after its kMaxPresses presses (a list read wrong), and the
// count restarts only when the target changes; the budget belongs to the asks of ONE list (QASK review: kept across the lapses
// it ran out after kMaxPresses questions clicked on the same row, and every later click on that row was dropped). So: N
// lapses (more than kMaxPresses), each followed by one click on the same target one walking press from the cursor, must give
// N accepts. A new core's unit calls this with its own adapter and a planted twin that keeps the budget (Traits LapseBudget).
//
// The adapter (one per core, in its unit):
//   void Lapse(int i);    the i-th lapse as that core sees it (a new question / the pause closed and opened again / another
//                         list or the step not run for its expiry), the cursor left one walking press from the target
//   void Click();         the click on the target (the same target every time)
//   void Frames(int n);   n fills of the list's input, one per guest frame
//   size_t Accepts();     the accepts pressed so far
#pragma once

#include <cstddef>

namespace mouse_budget {

template <class Adapter>
inline size_t BudgetScopeAccepts(Adapter& a, int lapses) {
  for (int i = 0; i < lapses; ++i) {
    a.Lapse(i);
    a.Click();
    a.Frames(6);  // the walking press, two frames between presses, the accept
  }
  return a.Accepts();
}

}  // namespace mouse_budget
