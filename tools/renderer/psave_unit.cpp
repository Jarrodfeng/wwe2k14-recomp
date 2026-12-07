// S115 PIPESAVE: the pipeline store's save rule (src\renderer\pipeline_save_rule.h), host-only (no Vulkan, no renderer).
// entry: rdr::psave::Decide, rdr::psave::Clock (the rule StoreMaybeSave asks every frame; StoreBootSave saves at Create's end without asking it)
// Simulates a render loop at 60 fps with build times and checks when the saves come.
// Usage: psave_unit [plant N]   (plants: 1 the old 30 s-only timer, 2 no coalescing gap, 3 no save while builds never pause, 4 a dirty list with no new work saved at once)
// Exit 0 = pass, 1 = a check failed (each failure prints "FAIL <check>").
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../src/renderer/pipeline_save_rule.h"

namespace {

int g_plant = 0;
int g_failed = 0;

void Check(bool ok, const char* name) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
  if (!ok) ++g_failed;
}

constexpr int64_t kAgeingMs = 30000;   // RendererOptions::pipeline_save_interval_ms's default

rdr::psave::Why Rule(const rdr::psave::Clock& c, int64_t now, bool other) {
  using rdr::psave::Why;
  switch (g_plant) {
    case 1:   // the old rule: a 30 s timer from the store's start / the last save, new work or not
      return (c.new_work || other) && now - c.ageing_from_ms >= kAgeingMs ? Why::Ageing : Why::None;
    case 2: {   // no coalescing: the gap test never holds a save back
      rdr::psave::Clock k = c;
      k.last_save_ms = now - rdr::psave::kMinGapMs;
      return rdr::psave::Decide(k, now, other, kAgeingMs);
    }
    case 3: {   // builds that never pause are never saved
      const Why w = rdr::psave::Decide(c, now, other, kAgeingMs);
      return w == Why::Building ? Why::None : w;
    }
    case 4:   // the slow cadence lost: a list dirty with no new work saved at once
      return rdr::psave::Decide(c, now, other, 0);
    default:
      return rdr::psave::Decide(c, now, other, kAgeingMs);
  }
}

struct Run {
  std::vector<int64_t> saves;
};

// One render loop from t = start (the store's StoreInit: Clock::Start) to end, a frame every 16 ms.
// builds: times a pipeline is built. dirty_at: times the list becomes dirty without new work (a seen stamp).
Run Loop(int64_t start, int64_t end, const std::vector<int64_t>& builds, const std::vector<int64_t>& dirty_at) {
  rdr::psave::Clock c;
  c.Start(start);
  bool other = false;
  size_t b = 0, d = 0;
  Run r;
  for (int64_t now = start; now <= end; now += 16) {
    while (b < builds.size() && builds[b] <= now) c.Built(builds[b++]), other = true;   // a build also dirties the cache (StoreNoteWork)
    while (d < dirty_at.size() && dirty_at[d] <= now) ++d, other = true;
    if (Rule(c, now, other) != rdr::psave::Why::None) {
      r.saves.push_back(now);
      c.Saved(now);
      other = false;
    }
  }
  return r;
}

std::vector<int64_t> Every(int64_t from, int64_t to, int64_t step) {
  std::vector<int64_t> v;
  for (int64_t t = from; t <= to; t += step) v.push_back(t);
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 3 && std::strcmp(argv[1], "plant") == 0) g_plant = std::atoi(argv[2]);

  {   // a first start: the menus' pipelines built in the first 2.5 s, then nothing (a phone killed at 12 s, as #557 was, must have them on disk)
    const Run r = Loop(0, 12000, Every(500, 2500, 50), {});
    Check(!r.saves.empty() && r.saves.front() <= 2500 + rdr::psave::kQuietMs + 32, "save.first_new_work_saved_within_seconds");
  }
  {   // a long loading hold: a build every 100 ms for 25 s, never 1 s of quiet
    const Run r = Loop(0, 25000, Every(100, 25000, 100), {});
    Check(r.saves.size() >= 2 && r.saves.front() <= rdr::psave::kLongBuildMs + 200, "save.long_build_saved_while_building");
  }
  {   // on-demand builds mid-play, one every 1.5 s for 60 s: each settles, saves are coalesced to one per kMinGapMs at most
    const Run r = Loop(0, 60000, Every(1500, 60000, 1500), {});
    bool gaps = r.saves.size() >= 2;
    for (size_t i = 1; i < r.saves.size(); ++i) gaps = gaps && r.saves[i] - r.saves[i - 1] >= rdr::psave::kMinGapMs;
    Check(gaps && r.saves.size() <= 60000 / rdr::psave::kMinGapMs + 1, "save.coalesced_min_gap");
  }
  {   // no new work, only seen stamps (prebuilt pipelines drawn): the slow cadence, not at once
    const Run r = Loop(0, 65000, {}, Every(1000, 65000, 1000));
    Check(r.saves.size() == 2 && r.saves.front() >= kAgeingMs, "save.bookkeeping_keeps_the_slow_cadence");
  }
  {   // nothing built, nothing dirty: never
    const Run r = Loop(0, 120000, {}, {});
    Check(r.saves.empty(), "save.nothing_new_never_saved");
  }
  {   // a build in the window right after a save starts is new work again, saved later (never lost)
    rdr::psave::Clock c;
    c.Built(1000);
    c.Saved(2100);
    c.Built(2150);
    Check(c.new_work && c.first_new_ms == 2150 && Rule(c, 7200, true) != rdr::psave::Why::None, "save.build_after_a_save_started_is_saved_later");
  }

  std::printf("psave_unit: %s\n", g_failed ? "FAILED" : "every check passed");
  return g_failed ? 1 : 0;
}
