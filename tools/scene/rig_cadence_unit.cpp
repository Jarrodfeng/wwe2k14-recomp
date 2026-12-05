// rig_cadence_unit: the offline proof of S112 FRONTROW's light-rig cadence rule (src\rig_cadence.h). 0 game runs, no SDK, no game memory.
// Built and run by tools\scene\rig_cadence_check.py (also with --plant start_forces / no_double: each must fail its named check).
//
// The model: a rig object's tracks as the game's task drives them (sub_8241AF58): a pending cue start puts the track's player at time 0, then the same
// call advances it by the step and writes the track's row at the new time. ONE task call serves every track of the object (sub_82417720 walks 0..16).
// The CONSOLE runs the task once per 1/30 s update with step 2. OURS runs at 60 updates a second with step 1, under RunNow / AdvanceStep. A cue request
// arrives at a 60 Hz update (either parity); the console sees it at its next 30 Hz update.
// Checks: the rows ours shows at each 1/60 s update equal the console's rows at that moment (held between its updates), for requests on both parities,
// for the requested track AND for a track of the same object that was already playing (review: a run forced by one track's start stepped every other
// track of the object an extra 2 frames ahead of the console's clock).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../src/rig_cadence.h"

namespace rc = wwe2k14::rig_cadence;

static int g_fail = 0;
static void Check(bool ok, const char* name, const char* what) {
  std::printf("%s %s: %s\n", ok ? "PASS" : "FAIL", name, what);
  if (!ok) ++g_fail;
}

struct Track {
  bool pending = false;
  bool playing = false;
  double t = 0.0;
  double row = -1.0;   // the row's time (what the light objects copy); -1 = nothing written yet
  void Task(double step) {   // sub_8241AF58 for one track: start, then advance and write
    if (pending) pending = false, playing = true, t = 0.0;
    if (!playing) return;
    t += step;
    row = t;
  }
};

// Two tracks of one object: track 0 is requested before update `req`, track 1 before update 0 (already playing when track 0's request comes).
struct Shown {
  std::vector<double> a, b;
};

static Shown Console(int req, int n) {
  Shown s{std::vector<double>(size_t(n), -1.0), std::vector<double>(size_t(n), -1.0)};
  Track tr[2];
  bool seen[2] = {false, false};
  for (int u = 0; u < n; ++u) {
    if (u % 2 == 0) {   // the console's 30 Hz update falls on every second 1/60 s; it sees the requests posted since its last update
      if (u >= req && !seen[0]) tr[0].pending = seen[0] = true;
      if (!seen[1]) tr[1].pending = seen[1] = true;
      for (Track& t : tr) t.Task(2.0);
    }
    s.a[size_t(u)] = tr[0].row;
    s.b[size_t(u)] = tr[1].row;
  }
  return s;
}

static Shown Ours(int req, int n) {
  Shown s{std::vector<double>(size_t(n), -1.0), std::vector<double>(size_t(n), -1.0)};
  Track tr[2];
  rc::Phase ph;
  tr[1].pending = true;
  for (int u = 0; u < n; ++u) {
    if (u == req) tr[0].pending = true;
    if (rc::RunNow(ph, tr[0].pending || tr[1].pending))
      for (Track& t : tr) t.Task(rc::AdvanceStep(1.0));
    s.a[size_t(u)] = tr[0].row;
    s.b[size_t(u)] = tr[1].row;
  }
  return s;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) {
      const char* p = argv[i + 1];
      rc::g_plant = !std::strcmp(p, "start_forces") ? 1 : !std::strcmp(p, "no_double") ? 2 : 0;
    }

  {   // the cadence: run, skip, run, skip ... whatever starts are pending
    rc::Phase ph;
    bool ok = true;
    for (int u = 0; u < 12; ++u) ok = ok && rc::RunNow(ph, false) == (u % 2 == 0);
    rc::Phase ph2;
    for (int u = 0; u < 12; ++u) ok = ok && rc::RunNow(ph2, u % 3 == 1) == (u % 2 == 0);
    Check(ok, "cadence.alternates", "the task runs on every second update, beginning with the first; a pending start does not move it");
  }
  {   // the rows: a cue's rows at times 2, 4, 6 ... (even), from the first run at or after its request
    const int n = 24;
    const Shown o = Ours(3, n);
    bool even = true;
    for (int u = 4; u < n; ++u) even = even && o.a[size_t(u)] > 0.0 && (int(o.a[size_t(u)]) % 2 == 0);
    Check(even, "rows.even_times", "every row ours writes is at an even motion time (2, 4, 6 ...), as the console's step-2 task writes them");
    Check(o.a[3] < 0.0 && o.a[4] == 2.0, "start.next_run", "a cue requested at update 3 shows its time-2 row at the next run (update 4)");
  }
  {   // ours equals the console for requests on either parity, for the requested track and for the track already playing
    const int n = 40;
    bool same_a = true, same_b = true;
    for (int req = 0; req < 9; ++req) {
      const Shown c = Console(req, n), o = Ours(req, n);
      for (int u = 0; u < n; ++u) {
        same_a = same_a && c.a[size_t(u)] == o.a[size_t(u)];
        same_b = same_b && c.b[size_t(u)] == o.b[size_t(u)];
      }
    }
    Check(same_a, "rows.match_console", "a cue requested at any 1/60 s update: ours shows exactly the console's rows at every update");
    Check(same_b, "time.no_drift", "a track already playing when another track's cue is requested keeps the console's clock (no extra step)");
  }
  std::printf("%s rig_cadence_unit (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
