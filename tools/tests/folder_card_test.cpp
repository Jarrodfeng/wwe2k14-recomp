// S112 FOLDERPOP: the phone launcher's folder card rules (src\launcher_mobile\folder_card_core.h). Every case is also run against two
// planted twins (the launcher before the card: never shown; a card that ignores NOT NOW), and each twin must fail at least one case, so
// the table is seen to catch them. 0 game runs.
//   pwsh -NoProfile -File tools\tests\folder_card_test.ps1
#include <cstdio>
#include <cstring>
#include <string>

#include "launcher_mobile/folder_card_core.h"

namespace {

using folder_card::Plan;
using folder_card::State;

struct Case {
  const char* name;
  State in;
  bool show, enabled;
  const char* primary;
  const char* how;
  bool pick_again;
  const char* fresh;
  bool copy_later;
};

const Case kCases[] = {
    {"fresh install (no 0.5.x folder): no card", {"app", false, false, false, false}, false, false, "", "", false, ""},
    {"copy done (state app), NOT NOW left set: no card", {"app", false, false, true, false}, false, false, "", "", false, ""},
    {"0.5.x folder, first launch: CHOOSE FOLDER", {"migrate", false, false, false, false}, true, true, "CHOOSE FOLDER", "pick", false,
     "START FRESH"},
    {"a stopped copy: CONTINUE + CHOOSE AGAIN", {"migrate", true, false, false, false}, true, true, "CONTINUE COPYING MY FILES", "continue",
     true, "START FRESH"},
    {"NOT NOW this launch: no card", {"migrate", false, false, true, false}, false, false, "", "", false, ""},
    {"NOT NOW with a stopped copy: no card", {"migrate", true, false, true, false}, false, false, "", "", false, ""},
    {"picker open / copy running: card up, buttons off", {"migrate", false, true, false, false}, true, false, "CHOOSE FOLDER", "pick", false,
     "START FRESH"},
    {"START FRESH tapped once: armed words", {"migrate", false, false, false, true}, true, true, "CHOOSE FOLDER", "pick", false,
     "TAP AGAIN TO START FRESH"},
    // (S112 FOLDERPOP review) START FRESH done: the state is "app" with the old folder on record
    {"after START FRESH: no card, SAVES keeps COPY MY OLD FILES", {"app", false, false, false, false, true}, false, true, "", "", false, "",
     true},
    {"after START FRESH, NOT NOW left set: still no card, the copy still offered", {"app", false, false, true, false, true}, false, true, "",
     "", false, "", true},
    {"the later copy running: COPY MY OLD FILES off", {"app", false, true, false, false, true}, false, false, "", "", false, "", true},
    {"a stopped later copy (resume): COPY MY OLD FILES (it continues)", {"app", true, false, false, false, true}, false, true, "", "", false,
     "", true},
};

Plan TwinNever(const State&) { return Plan{}; }  // the launcher before FOLDERPOP: the step only on SAVES
Plan TwinIgnoresLater(const State& s) {          // a card NOT NOW cannot put off
  State t = s;
  t.later = false;
  return folder_card::Decide(t);
}
Plan TwinForgetsOldFolder(const State& s) {  // START FRESH as it landed: the old folder forgotten, no later copy
  State t = s;
  t.declined = false;
  return folder_card::Decide(t);
}
Plan TwinCardAfterFresh(const State& s) {  // the record kept by putting the state back to "migrate": the card again after START FRESH
  State t = s;
  if (t.declined) t.state = "migrate";
  return folder_card::Decide(t);
}

bool Same(const char* a, const char* b) { return std::strcmp(a ? a : "", b ? b : "") == 0; }

int Run(Plan (*decide)(const State&), bool print) {
  int fail = 0;
  for (const Case& c : kCases) {
    const Plan p = decide(c.in);
    const bool ok = p.show == c.show && p.enabled == c.enabled && Same(p.primary, c.primary) && Same(p.primary_how, c.how) &&
                    p.pick_again == c.pick_again && Same(p.fresh, c.fresh) && p.copy_later == c.copy_later;
    if (!ok) ++fail;
    if (print)
      std::printf("  %s %s (show %d enabled %d primary '%s' how '%s' again %d fresh '%s' copy later %d)\n", ok ? "PASS" : "FAIL", c.name,
                  p.show, p.enabled, p.primary, p.primary_how, p.pick_again, p.fresh, p.copy_later);
  }
  return fail;
}

}  // namespace

int main() {
  const int n = int(sizeof(kCases) / sizeof(kCases[0]));
  const int twin_never = Run(TwinNever, false), twin_later = Run(TwinIgnoresLater, false);
  const int twin_forgets = Run(TwinForgetsOldFolder, false), twin_card = Run(TwinCardAfterFresh, false);
  std::printf("planted twin 'never shown': %d of %d cases fail (must be > 0)\n", twin_never, n);
  std::printf("planted twin 'ignores NOT NOW': %d of %d cases fail (must be > 0)\n", twin_later, n);
  std::printf("planted twin 'START FRESH forgets the old folder': %d of %d cases fail (must be > 0)\n", twin_forgets, n);
  std::printf("planted twin 'the card again after START FRESH': %d of %d cases fail (must be > 0)\n", twin_card, n);
  if (twin_never == 0 || twin_later == 0 || twin_forgets == 0 || twin_card == 0) {
    std::printf("folder_card_test: a planted twin passed: the table does not catch it\n");
    return 2;
  }
  const int fail = Run(folder_card::Decide, true);
  std::printf("folder_card_test: %d passed, %d failed\n", n - fail, fail);
  return fail ? 1 : 0;
}
