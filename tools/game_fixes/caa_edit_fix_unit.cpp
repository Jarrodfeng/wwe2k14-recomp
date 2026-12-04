// Host unit for src\caa_edit_fix_core.h (S112 CAARACE): synthetic guest memory and a model of the game's edit job, no game. 0 game runs.
//   caa_edit_fix_unit.exe            all cases; exit 1 on a failure, each failure line starts with "FAIL <name>"
// The planted twins are made by tools\game_fixes\caa_edit_fix_check.py, which compiles a text-edited copy of the core against this same unit.
//
// The race model (GBF-7), from docs\research\s112\CAACRASH.md and CAARACE.md: three category records of three texture words (A, B, normal);
// the shared view's current-record word; the edit job saves the originals of the record the word names, swaps in the temporaries, encodes,
// then restores through the word read AGAIN. A job left to the worker encodes while the game thread moves the word (an editor getter's
// sub_822B1620 call); a job run at the constructor has no such window (the encoder never calls sub_822B1620). The queued job's runner is
// sub_822A1890's rule: call +8, else +12, with +16; with both 0 nothing runs.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "caa_edit_fix_core.h"

using namespace wwe2k14::caa_edit_fix;

namespace {

int g_fails = 0;
void Check(bool ok, const char* name, const char* what) {
  if (!ok) {
    ++g_fails;
    std::printf("FAIL %s: %s\n", name, what);
  }
}

struct FakeMem final : Mem {
  std::vector<uint8_t> b = std::vector<uint8_t>(0x10000, 0);  // guest 0x10000 .. 0x1FFFF
  static constexpr uint32_t kBase = 0x10000;
  bool In(uint32_t a, uint32_t n) const { return a >= kBase && a - kBase + n <= b.size(); }
  uint8_t U8(uint32_t a) const override { return In(a, 1) ? b[a - kBase] : 0; }
  uint32_t U32(uint32_t a) const override {
    if (!In(a, 4)) return 0;
    return uint32_t(b[a - kBase]) << 24 | uint32_t(b[a - kBase + 1]) << 16 | uint32_t(b[a - kBase + 2]) << 8 | b[a - kBase + 3];
  }
  void P32(uint32_t a, uint32_t v) {
    b[a - kBase] = uint8_t(v >> 24);
    b[a - kBase + 1] = uint8_t(v >> 16);
    b[a - kBase + 2] = uint8_t(v >> 8);
    b[a - kBase + 3] = uint8_t(v);
  }
};

constexpr uint32_t kDesc = 0x10100, kMachine = 0x10400;

// ---- the race model ----
struct Paint {
  uint32_t rec[3][3] = {{0xA0, 0xB0, 0xC0}, {0xA1, 0xB1, 0xC1}, {0xA2, 0xB2, 0xC2}};  // the stage textures of categories 0..2
  uint32_t temp[3] = {0x7A, 0x7B, 0x7C};                                                // the machine's temporaries
  uint32_t view = 0;                                                                    // the shared view's current-record word
  int job_runs = 0;
  bool busy = false;  // the machine's +140
};

// The job body (sub_822A5218): the record of `cat` through the view; `mid_encode` is what other code does while it encodes.
template <class F>
void JobBody(Paint& p, uint32_t cat, F mid_encode) {
  p.view = cat;  // its own sub_822B1620 call
  uint32_t orig[3];
  for (int i = 0; i < 3; ++i) {
    orig[i] = p.rec[p.view][i];
    p.rec[p.view][i] = p.temp[i];
  }
  mid_encode();
  for (int i = 0; i < 3; ++i) p.rec[p.view][i] = orig[i];  // re-read for each restore
  ++p.job_runs;
  p.busy = false;
}

// The edit machine's queue path (sub_822A5E08 +0x238..+0x26C) with the plan of the core: the job runs at the constructor when the plan
// says so; the queued job runs on the worker later, while the game thread moves the view word to category `mover` during its encode.
// Returns the queued job's callback word as the game's job would hold it.
uint32_t QueueEditJob(Paint& p, FakeMem& m, uint32_t cat, uint32_t mover) {
  m.P32(kDesc + kDescFn, kEditJobFn);
  m.P32(kDesc + kDescFn2, 0);
  m.P32(kDesc + kDescArg, kMachine);
  p.busy = true;
  const JobPlan plan = PlanEditJob(m, kDesc);
  if (plan.machine == kMachine) JobBody(p, cat, [] {});  // the job now, on this thread: no window
  if (plan.clear_at) m.P32(plan.clear_at, 0);
  const uint32_t fn8 = m.U32(kDesc + kDescFn), fn12 = m.U32(kDesc + kDescFn2), arg = m.U32(kDesc + kDescArg);
  // the worker, later (sub_822A1890): +8, else +12, with +16
  const uint32_t fn = fn8 ? fn8 : fn12;
  if (fn == kEditJobFn && arg == kMachine) JobBody(p, cat, [&] { p.view = mover; });
  return fn8;
}

void TestRace() {
  {
    Paint p;
    FakeMem m;
    const uint32_t fn = QueueEditJob(p, m, 1, 2);
    Check(p.rec[1][0] == 0xA1 && p.rec[1][1] == 0xB1 && p.rec[1][2] == 0xC1, "race.record_restored",
          "the edited category's record holds its own textures again after the job (the view word moved during the worker's encode)");
    Check(p.rec[2][0] == 0xA2 && p.rec[2][1] == 0xB2 && p.rec[2][2] == 0xC2, "race.other_untouched",
          "another category's record is not given the edited one's textures");
    Check(p.job_runs == 1, "job.once", "the edit job runs exactly once");
    Check(fn == 0, "job.queued_runs_nothing", "the job the game still queues has no callback (+8 = 0)");
    Check(!p.busy, "job.busy_clear", "the machine's busy word is clear when the constructor returns");
  }
}

void TestFilter() {
  FakeMem m;
  // another job of the game (another callback): untouched
  m.P32(kDesc + kDescFn, 0x822A5300u);
  m.P32(kDesc + kDescFn2, 0);
  m.P32(kDesc + kDescArg, kMachine);
  JobPlan p = PlanEditJob(m, kDesc);
  Check(p.machine == 0 && p.clear_at == 0, "job.other_fn_untouched", "a job with another callback is the game's own");
  // the edit callback with a second callback set: not the edit machine's descriptor
  m.P32(kDesc + kDescFn, kEditJobFn);
  m.P32(kDesc + kDescFn2, 0x82000000u);
  p = PlanEditJob(m, kDesc);
  Check(p.machine == 0, "job.second_fn_untouched", "a descriptor with a second callback is not run here");
  // no machine
  m.P32(kDesc + kDescFn2, 0);
  m.P32(kDesc + kDescArg, 0);
  p = PlanEditJob(m, kDesc);
  Check(p.machine == 0 && p.clear_at == 0, "job.no_machine", "a descriptor with no machine is left to the game");
  // a bad descriptor pointer
  p = PlanEditJob(m, 0);
  Check(p.machine == 0, "job.bad_desc", "a null descriptor is left to the game");
}

void TestRealign() {
  // in step: nothing
  Realign r = PlanRealign(16, 16, 9, 2, 16, 14);
  Check(!r.apply && !r.refused, "confirm.in_step", "words that name the page's category are left alone");
  // a stray press moved the row: back to the pick's pair
  r = PlanRealign(18, 16, 9, 2, 16, 14);
  Check(r.apply && r.part == 9 && r.row == 2, "confirm.page_category", "the words are set to the pair that names the open placement's category");
  // the pick's row-0 case (category 3)
  r = PlanRealign(5, 3, 2, 4, 6, 3);
  Check(r.apply && r.part == 2 && r.row == 0, "confirm.row_zero", "row 0 is taken when the pair does not name the category and row 0 does");
  // no pair names it: refused, the game's words kept
  r = PlanRealign(18, 16, 9, 2, 17, 15);
  Check(!r.apply && r.refused, "confirm.refuse_unverified", "a pair the game's map does not take to the page's category is never written");
  // no placement category
  r = PlanRealign(18, 255, 0, 0, 255, 255);
  Check(!r.apply && !r.refused, "confirm.no_page_category", "a page category past 27 (none open) leaves the words");
}

}  // namespace

int main() {
  TestRace();
  TestFilter();
  TestRealign();
  std::printf("caa_edit_fix unit: %s (%d failures)\n", g_fails ? "FAIL" : "OK", g_fails);
  return g_fails ? 1 : 0;
}
