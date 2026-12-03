// S112 STATEKEYS2: host unit of src\flip_order_core.h (docs\research\s112\STATEKEYS2.md). No game, no files.
//   flip_order_unit.exe     every check must PASS (exit 0). Built and run (with its planted twins) by tools\seats\flip_order_selftest.py.
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "flip_order_core.h"

namespace fo = wwe2k14::flip_order;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) ++g_fail, std::printf("FAIL %s\n", what);
}

struct St {
  int seat = 0;
  std::string leave, arrive;
};
static const std::string kR = "AAAA0440", kA = "BBBB0450", kB = "CCCC0450", kC = "DDDD0451", kD = "EEEE0452";

// One flip's leaving half: the calls in the order they were made, and the stay map each purge was given.
struct Run {
  std::vector<std::string> calls;
  std::vector<std::map<int, std::string>> stays;
  std::set<int> refused;
};
static Run Leave(const std::vector<St>& steps, const std::map<int, std::string>& now, const std::set<int>& fail, std::set<int> refused = {}) {
  Run r;
  r.refused = refused;
  fo::Leaves(
      steps, r.refused, now,
      [&](const St& s) {
        r.calls.push_back("E" + std::to_string(s.seat));
        return !fail.count(s.seat);
      },
      [&](const St& s, const std::map<int, std::string>& stay) {
        r.calls.push_back("P" + std::to_string(s.seat));
        r.stays.push_back(stay);
      });
  return r;
}

static void TestLeaves() {
  // resident R at 440; guest A leaves 450 (B arrives), guest C leaves 451 (nobody arrives), D arrives at the empty 452
  const std::vector<St> steps = {{450, kA, kB}, {451, kC, ""}, {452, "", kD}};
  const std::map<int, std::string> now = {{440, kR}, {450, kA}, {451, kC}};
  Run r = Leave(steps, now, {});
  Check(r.calls == std::vector<std::string>({"E450", "E451", "P450", "P451"}), "every export runs before any purge (two guests leave together)");
  Check(r.stays.size() == 2 && r.stays[0] == std::map<int, std::string>({{440, kR}}) && r.stays[1] == r.stays[0],
        "each purge is told who stays: the resident, not the two leavers");
  // C's export fails: his seat is refused, never purged, and he stays
  r = Leave(steps, now, {451});
  Check(r.calls == std::vector<std::string>({"E450", "E451", "P450"}), "an export that fails: that seat is not purged");
  Check(r.refused == std::set<int>({451}), "the failed seat is refused");
  Check(r.stays.size() == 1 && r.stays[0] == std::map<int, std::string>({{440, kR}, {451, kC}}), "a refused leaver stays (his rows are still there)");
  // a seat refused before the flip (its arrival could not be prepared) is neither exported nor purged
  r = Leave(steps, now, {}, {450});
  Check(r.calls == std::vector<std::string>({"E451", "P451"}), "a seat refused before the leaves is left alone");
  Check(r.stays.size() == 1 && r.stays[0].count(450) && r.stays[0].at(450) == kA, "the refused seat's man stays");
}

static void TestAfter() {
  const std::vector<St> steps = {{450, kA, kB}, {451, kC, ""}, {452, "", kD}};
  const std::map<int, std::string> now = {{440, kR}, {450, kA}, {451, kC}};
  std::map<int, std::string> a = fo::After(steps, {}, {450, 452}, now);
  Check(a == std::map<int, std::string>({{440, kR}, {450, kB}, {452, kD}}), "the lay map: leavers gone, prepared arrivals seated, the rest as they were");
  a = fo::After(steps, {}, {450}, now);
  Check(!a.count(452) && a.at(450) == kB, "an arrival not prepared leaves his seat empty");
  a = fo::After(steps, {451}, {450, 452}, now);
  Check(a.count(451) && a.at(451) == kC, "a refused seat keeps its man");
  a = fo::After(std::vector<St>({{450, kA, kB}}), {}, {}, now);
  Check(!a.count(450), "a seat whose arrival was not prepared holds nobody (its leaver is gone too)");
  Check(fo::Stay(steps, {}, now) == std::map<int, std::string>({{440, kR}}), "Stay: only the men who do not leave");
}

int main() {
  TestLeaves();
  TestAfter();
  std::printf("flip_order_unit: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
