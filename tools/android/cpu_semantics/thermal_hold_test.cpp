// S115 HEADROOM: src\android_thermal_hold.h's heat hold on made-up readings (one a second). PC only, no game, no phone.
//   pwsh -NoProfile -File tools\android\cpu_semantics\run_thermal_hold_test.ps1
// Cases: the headroom rule as before S115 (0.85 / 0.75 / 3 readings, NaN gaps keep the state); report 025's phone (headroom NaN all
// run, status readable) handed to the status after kNanReadings; no status either (off, then a status that appears later); a headroom
// that arrives late (before or after the hand-over) takes the hold back.
#include "../../../src/android_thermal_hold.h"

#include <cstdio>

using namespace wwe2k14::android_thermal;

static int g_fail = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("FAIL line %d: %s\n", __LINE__, #cond);              \
      ++g_fail;                                                        \
    }                                                                  \
  } while (0)

static Sample H(float headroom, int status = 0) { return Sample{headroom, status, true}; }
static Sample N(int status) { return Sample{std::nanf(""), status, true}; }
static Sample NoStatus() { return Sample{std::nanf(""), -1, false}; }

static void HeadroomRuleUnchanged() {
  Hold h;
  Hold::Step s = h.Feed(H(0.5f));
  CHECK(s.source_changed && h.source() == Source::kHeadroom && !h.hot());
  CHECK(!h.Feed(H(0.9f)).hot_changed);
  CHECK(!h.Feed(H(0.85f)).hot_changed);  // not above 0.85: the run of hot readings starts again
  CHECK(!h.Feed(H(0.9f)).hot_changed);
  CHECK(!h.Feed(H(0.9f)).hot_changed);
  s = h.Feed(H(0.9f));
  CHECK(s.hot_changed && h.hot() && !s.source_changed);
  CHECK(!h.Feed(N(3)).hot_changed && h.hot() && h.source() == Source::kHeadroom);  // a NaN gap: state kept, status ignored
  CHECK(!h.Feed(H(0.8f)).hot_changed && h.hot());
  s = h.Feed(H(0.7f));
  CHECK(s.hot_changed && !h.hot());
  for (int i = 0; i < 20; ++i) CHECK(!h.Feed(N(4)).source_changed);  // NaN after a number never hands over to the status
  CHECK(h.source() == Source::kHeadroom && !h.hot());
}

static void Report025StatusTakesOver() {
  Hold h;
  for (int i = 0; i < Hold::kNanReadings - 1; ++i) {
    const Hold::Step s = h.Feed(N(2));
    CHECK(!s.source_changed && !s.hot_changed);
  }
  CHECK(h.source() == Source::kWaiting);
  Hold::Step s = h.Feed(N(2));  // reading kNanReadings: the status drives the hold, this reading counts
  CHECK(s.source_changed && h.source() == Source::kStatus && !h.hot());
  CHECK(!h.Feed(N(2)).hot_changed);
  s = h.Feed(N(3));
  CHECK(s.hot_changed && h.hot());
  CHECK(!h.Feed(N(-1)).hot_changed && h.hot());  // a status error: ignored
  CHECK(!h.Feed(N(2)).hot_changed && h.hot());
  s = h.Feed(N(1));
  CHECK(s.hot_changed && !h.hot());
  CHECK(!h.Feed(N(1)).hot_changed);
  CHECK(!h.Feed(N(2)).hot_changed && !h.Feed(N(2)).hot_changed);
  CHECK(!h.Feed(N(1)).hot_changed && !h.hot());  // two moderate readings then light: not hot
}

static void NoSignalThenStatus() {
  Hold h;
  for (int i = 0; i < Hold::kNanReadings - 1; ++i) CHECK(!h.Feed(NoStatus()).source_changed);
  Hold::Step s = h.Feed(NoStatus());
  CHECK(s.source_changed && h.source() == Source::kNone);
  for (int i = 0; i < 5; ++i) CHECK(!h.Feed(N(-1)).source_changed && !h.hot());
  s = h.Feed(N(2));
  CHECK(s.source_changed && h.source() == Source::kStatus);
  CHECK(!h.Feed(N(2)).hot_changed);
  CHECK(h.Feed(N(2)).hot_changed && h.hot());
}

static void LateHeadroom() {
  Hold a;  // a number before the hand-over: the headroom drives, never the status
  for (int i = 0; i < 5; ++i) a.Feed(N(5));
  Hold::Step s = a.Feed(H(0.3f, 5));
  CHECK(s.source_changed && a.source() == Source::kHeadroom && !a.hot());
  for (int i = 0; i < 20; ++i) a.Feed(N(5));
  CHECK(a.source() == Source::kHeadroom && !a.hot());

  Hold b;  // a number after the hand-over, while hot by the status: the headroom judges from then on
  for (int i = 0; i < Hold::kNanReadings + 3; ++i) b.Feed(N(3));
  CHECK(b.source() == Source::kStatus && b.hot());
  s = b.Feed(H(0.8f, 3));
  CHECK(s.source_changed && !s.hot_changed && b.hot());
  s = b.Feed(H(0.7f, 3));
  CHECK(s.hot_changed && !b.hot());
}

int main() {
  HeadroomRuleUnchanged();
  Report025StatusTakesOver();
  NoSignalThenStatus();
  LateHeadroom();
  if (g_fail) {
    std::printf("thermal_hold_test: FAIL (%d failed)\n", g_fail);
    return 1;
  }
  std::printf("thermal_hold_test: PASS (4 cases)\n");
  return 0;
}
