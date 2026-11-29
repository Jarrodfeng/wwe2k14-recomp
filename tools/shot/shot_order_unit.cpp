// S111 SHOTORDER: host unit of the screenshot step's ordering (src\shot_order_core.h: WantNow / StepFrameScope / Ended / StartFrame / ShotWants / Mismatch, the calls src\input_script.h OnFrame / Advance /
// SaveScreenshot and src\renderer_host\scene_host.cpp make). The note: docs\research\s111\SHOTORDER.md.
// The model has the game's order: the present hook posts tick F - 1 (frame_tick.h StreamFreePresentCore, before VdSwap), VdSwap's FrameStats::OnSwap moves the guest frame to F, then InputScript::OnFrame(F)
// runs the steps; the game's frame after that ends with the post of tick F. So tick F holds every step run at frame F and none run later. A step's request names its own frame F (StepFrameScope + WantNow).
// The host handles tick j at frame j + L (L = its lag), with the serving rules of scene_host.cpp Handle: first PollShot (a copy in flight that has landed is published); then, when no copy is in flight, the
// tickets an earlier tick's picture serves are answered from F, labelled with the tick that last presented (ServeShotSync(j - 1, false) = ShotWants::BeforeDraw, shown_frame_); then the draw of j presents
// (shown = j) and, when no copy is in flight, its copy is queued for the tickets that want j or none (QueueShot; with screenshot_on_cut a cut copy every free tick, QueueCutShot's phantom ticket);
// a copy lands `latency` handles later (0 = at once). Ticks in `drop` are never handled (the mailbox kept a newer one). The idle poll lands every copy and answers the rest from F.
// Checked: `screenshot a; cvar X 1` has X = 0 and `cvar X 9; screenshot b` (one frame) has X = 9; every keyed picture is exactly the tick it asked for at every lag, with an unkeyed request ahead, and with a
// copy in flight on every other tick; a picture of another tick (a dropped tick, a copy in flight longer) carries the label of the tick it IS and is said (Mismatch); the frame clock is the same at every lag;
// `screenshot; wait_frames 3` ends at F + 3.
// Plants (the run must FAIL, exit 1): 1 = the old order (no tick named, the step ends nothing), 2 = wait_frames after a shot counts from its own frame, 3 = the first design's hold (the step waits for the host's
// answer), 4 = the host ignores the tick a request names, 5 = before a draw an unkeyed request ahead holds the keyed ones, 6 = no serve from F before a draw, 7 = a drain labelled with the tick asked for
// (not the tick shown), 8 = the first form (a step names the LAST tick posted).
// Build / run: tools\shot\shot_order_selftest.py.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../../src/shot_order_core.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); ++g_fail; } } while (0)

namespace {

int g_sim_plant = 0;   // plants 3, 6, 7 live in this model

struct Step { enum Op { kShot, kCvar, kWait, kClip } op; int arg; std::string label; };   // kClip: an unkeyed request (a clip / photo-mode capture: "the next present") in the same frame
struct Answer { std::string label; uint64_t want; uint64_t tick; uint64_t pic; int x; int frame; };   // tick = the answer's label, pic = the tick whose picture it really is

struct Sim {
  int lag = 0, x = 0, frame = 0;
  int latency = 0;          // handles until a queued copy lands (0 = at once)
  bool cut_watch = false;   // screenshot_on_cut: a copy on every free tick
  std::set<uint64_t> drop;  // ticks the mailbox dropped
  std::vector<int> snap{0};                 // snap[t] = X at the post of tick t
  shot_order::ShotWants wants;
  uint64_t req = 0, covered = 0, answered_upto = 0, last_handled = 0, shown = 0, next_handle = 1, handles = 0;
  struct Copy { uint64_t covers, tick, land_at; };
  std::optional<Copy> inflight;
  std::map<uint64_t, std::pair<std::string, uint64_t>> asked;   // ticket -> label, want
  std::map<uint64_t, Answer> answered;

  uint64_t Arm(const std::string& label, uint64_t want) {
    const uint64_t t = ++req;
    wants.Add(t, want);
    asked[t] = {label, want};
    return t;
  }
  void Publish(uint64_t covers, uint64_t pic, uint64_t label) {
    for (uint64_t t = answered_upto + 1; t <= covers; ++t) answered[t] = {asked[t].first, asked[t].second, label, pic, snap[pic], frame};
    answered_upto = std::max(answered_upto, covers);
    covered = std::max(covered, covers);
    wants.Prune(covered);
  }
  void Poll(bool all) {
    if (inflight && (all || handles >= inflight->land_at)) { const Copy c = *inflight; inflight.reset(); Publish(c.covers, c.tick, c.tick); }
  }
  void Queue(uint64_t j) {   // QueueCutShot + QueueShot
    if (inflight) return;
    if (cut_watch && req <= covered) asked[++req] = {"cut", 0};
    const uint64_t c = wants.Covers(covered, req, j, true);
    if (!c) return;
    covered = c;   // (QueueShot: shot_covered_ at queue time; answered when the copy lands)
    if (latency == 0) Publish(c, j, j);
    else inflight = Copy{c, j, handles + uint64_t(latency)};
  }
  void Post() { snap.push_back(x); shot_order::g_last_posted_tick.store(snap.size() - 1); }
  void Host() {
    while (next_handle <= snap.size() - 1 && int(next_handle) + lag <= frame) {
      const uint64_t j = next_handle++;
      if (drop.count(j)) continue;
      ++handles;
      Poll(false);                                                                                       // Handle: PollShot
      if (j > 1 && !inflight && g_sim_plant != 6)                                                       // Handle's ServeShotSync(j - 1, false): F holds `shown`
        if (uint64_t c = wants.BeforeDraw(covered, req, j - 1)) Publish(c, shown, g_sim_plant == 7 ? j - 1 : shown);
      last_handled = j;
      shown = j;                                                                                         // the draw presents (shown_frame_ = j)
      Queue(j);
    }
  }
  void Idle() {   // PollQuit: the copy has landed; the rest from F
    Poll(true);
    if (last_handled) if (uint64_t c = wants.Covers(covered, req, last_handled, true)) Publish(c, shown, shown);
  }
};

struct Ran { std::string what; int frame; };

// The stepper as OnFrame / Advance run it. Returns the frame each step ran (a shot / cvar: its frame; a wait: the frame it ended).
std::vector<Ran> Run(Sim& s, const std::vector<Step>& steps, int frames) {
  std::vector<Ran> ran;
  size_t index = 0;
  bool started = false;
  uint64_t start = 0;
  shot_order::AfterShot after;
  uint64_t held = 0;   // plant 3: the ticket the step waits for
  s.frame = 1;
  s.Post();            // tick 1: the script starts at frame 2 with a tick already posted
  s.Host();
  for (s.frame = 2; s.frame <= frames; ++s.frame) {
    const shot_order::StepFrameScope scope(uint64_t(s.frame));   // InputScript::OnFrame(frame)
    const bool hold = g_sim_plant == 3 && held && !s.answered.count(held);
    if (g_sim_plant == 3 && !hold) held = 0;
    while (!hold && index < steps.size()) {
      const Step& st = steps[index];
      if (!started) { started = true; start = shot_order::StartFrame(after, index, st.op == Step::kWait, s.frame); }
      bool ends_frame = false;
      if (st.op == Step::kShot) {
        held = s.Arm(st.label, shot_order::WantNow());
        ran.push_back({"shot " + st.label, s.frame});
        ends_frame = shot_order::g_plant != 1;   // plant 1 = the old order: the step ends nothing, the next step runs in the same frame
      } else if (st.op == Step::kClip) {
        s.Arm("clip", 0);
        ran.push_back({"clip", s.frame});
      } else if (st.op == Step::kCvar) {
        s.x = st.arg;
        ran.push_back({"cvar", s.frame});
      } else {
        if (int(s.frame - start) < st.arg) break;
        ran.push_back({"wait", s.frame});
      }
      ++index, started = false;
      if (ends_frame) { shot_order::Ended(after, index, s.frame); break; }
    }
    s.Post();
    s.Host();
  }
  s.Idle();
  return ran;
}

// Every labelled shot: answered once, the label is the tick it really is, and either it is the tick asked for, or that is said (Mismatch). `exact` = it must be the tick asked for.
int CheckShots(const Sim& s, const char* what, int lag, bool exact) {
  int shots = 0;
  for (const auto& kv : s.answered) {
    const Answer& a = kv.second;
    if (a.label == "cut" || a.label == "clip") continue;
    ++shots;
    CHECK(a.tick == a.pic, "%s lag %d: shot %s is labelled guest frame %llu, its picture is tick %llu", what, lag, a.label.c_str(), (unsigned long long)a.tick, (unsigned long long)a.pic);
    if (exact) CHECK(a.tick == a.want, "%s lag %d: shot %s is tick %llu, it asked for tick %llu", what, lag, a.label.c_str(), (unsigned long long)a.tick, (unsigned long long)a.want);
    else CHECK(a.tick == a.want || shot_order::Mismatch(a.want, a.tick), "%s lag %d: shot %s is tick %llu, asked %llu, and nothing says so", what, lag, a.label.c_str(), (unsigned long long)a.tick, (unsigned long long)a.want);
  }
  return shots;
}

}  // namespace

int main(int argc, char** argv) {
  const int plant = argc > 1 ? std::atoi(argv[1]) : 0;
  g_sim_plant = plant == 3 || plant == 6 || plant == 7 ? plant : 0;
  shot_order::g_plant = g_sim_plant ? 0 : plant;
  const int lags[] = {0, 1, 2, 5};

  // 1. the route: lines above a shot in, lines below out; the frame clock
  const std::vector<Step> route = {{Step::kShot, 0, "a"}, {Step::kCvar, 1, ""}, {Step::kWait, 2, ""}, {Step::kShot, 0, "c"}, {Step::kCvar, 0, ""}, {Step::kShot, 0, "d"}, {Step::kWait, 3, ""}, {Step::kCvar, 7, ""},
                                   {Step::kWait, 2, ""}, {Step::kCvar, 9, ""}, {Step::kShot, 0, "b"}, {Step::kWait, 2, ""}};
  std::vector<Ran> base;
  for (int lag : lags) {
    Sim s;
    s.lag = lag;
    shot_order::g_last_posted_tick.store(0);
    std::vector<Ran> ran = Run(s, route, 40);
    CHECK(s.answered.size() == 4, "lag %d: %zu of 4 shots answered", lag, s.answered.size());
    CheckShots(s, "route", lag, true);
    for (const auto& kv : s.answered) {
      const Answer& a = kv.second;
      if (a.label == "a") CHECK(a.x == 0, "lag %d: shot a shows X = %d (the cvar of the next step), want 0", lag, a.x);
      if (a.label == "c") CHECK(a.x == 1, "lag %d: shot c (two frames after `cvar X 1`) shows X = %d, want 1", lag, a.x);
      if (a.label == "d") CHECK(a.x == 0, "lag %d: shot d (after `cvar X 0` in its own frame) shows X = %d, want 0", lag, a.x);
      if (a.label == "b") CHECK(a.x == 9, "lag %d: shot b (`cvar X 9; screenshot b` in one frame) shows X = %d, want 9 (the line above the shot)", lag, a.x);
    }
    if (base.empty()) base = ran;
    bool same = ran.size() == base.size();
    for (size_t i = 0; same && i < ran.size(); ++i) same = ran[i].frame == base[i].frame && ran[i].what == base[i].what;
    CHECK(same, "lag %d: the route's frame clock differs from lag 0 (a variable cost per shot)", lag);
    if (ran.size() >= 3) CHECK(ran[1].frame == ran[0].frame + 1, "lag %d: the step after shot a ran at +%d frames, want +1", lag, ran[1].frame - ran[0].frame);
    if (ran.size() == route.size()) CHECK(ran[7].frame == ran[5].frame + 3, "lag %d: `screenshot d; wait_frames 3; cvar` ran the cvar at +%d, want +3", lag, ran[7].frame - ran[5].frame);
  }

  // 2. an unkeyed request (a clip frame) armed just before the shot, with and without a copy in flight
  for (int lat : {0, 2})
    for (int lag : lags) {
      Sim s;
      s.lag = lag, s.latency = lat, s.cut_watch = lat > 0;
      shot_order::g_last_posted_tick.store(0);
      const std::vector<Step> route2 = {{Step::kWait, 3, ""}, {Step::kClip, 0, ""}, {Step::kShot, 0, "e"}, {Step::kCvar, 5, ""}, {Step::kClip, 0, ""}, {Step::kShot, 0, "f"}, {Step::kClip, 0, ""},
                                        {Step::kShot, 0, "g"}, {Step::kWait, 4, ""}};
      Run(s, route2, 30);
      CHECK(CheckShots(s, lat ? "unkeyed ahead, copy in flight" : "unkeyed ahead", lag, true) == 3, "unkeyed ahead lag %d: not 3 shots answered", lag);
    }

  // 3. a copy in flight (screenshot_on_cut: a copy on every free tick): latency 2 = one tick in two is drawn with a copy in flight; the serve from F before the next draw keeps every shot exact
  for (int lag : lags) {
    Sim s;
    s.lag = lag, s.latency = 2, s.cut_watch = true;
    shot_order::g_last_posted_tick.store(0);
    const std::vector<Step> route3 = {{Step::kWait, 3, ""}, {Step::kShot, 0, "p"}, {Step::kShot, 0, "q"}, {Step::kCvar, 3, ""}, {Step::kShot, 0, "r"}, {Step::kShot, 0, "s"}, {Step::kWait, 4, ""}};
    Run(s, route3, 30);
    CHECK(CheckShots(s, "copy in flight", lag, true) == 4, "copy in flight lag %d: not 4 shots answered", lag);
  }
  {   // ... latency 3: two ticks in flight; the shot cannot be exact, it must be labelled truly and said
    Sim s;
    s.latency = 3, s.cut_watch = true;
    shot_order::g_last_posted_tick.store(0);
    const std::vector<Step> route3 = {{Step::kWait, 3, ""}, {Step::kShot, 0, "p"}, {Step::kShot, 0, "q"}, {Step::kShot, 0, "r"}, {Step::kWait, 4, ""}};
    Run(s, route3, 30);
    CHECK(CheckShots(s, "copy in flight longer", 0, false) == 3, "copy in flight longer: not 3 shots answered");
  }

  // 4. a dropped tick: the shot's own tick never reaches the host
  for (int lag : lags) {
    Sim s;
    s.lag = lag;
    s.drop = {5};   // the shot below runs at frame 5 (wait_frames 3 from frame 2)
    shot_order::g_last_posted_tick.store(0);
    const std::vector<Step> route4 = {{Step::kWait, 3, ""}, {Step::kShot, 0, "h"}, {Step::kCvar, 4, ""}, {Step::kWait, 3, ""}};
    Run(s, route4, 20);
    CHECK(CheckShots(s, "dropped tick", lag, false) == 1, "dropped tick lag %d: not 1 shot answered", lag);
    for (const auto& kv : s.answered)
      if (kv.second.label == "h") CHECK(kv.second.want == 5 && shot_order::Mismatch(kv.second.want, kv.second.tick), "dropped tick lag %d: shot h (want %llu) answered as tick %llu, not said", lag,
                                        (unsigned long long)kv.second.want, (unsigned long long)kv.second.tick);
  }

  // 5. the prefix rule: a request for a later tick does not hold up or get an earlier tick's picture; one for an earlier tick is not answered by a later draw
  {
    shot_order::ShotWants w;
    w.Add(1, 5), w.Add(2, 9);
    CHECK(w.Covers(0, 2, 5, true) == 1, "a draw of tick 5 must answer ticket 1 only (got %llu)", (unsigned long long)w.Covers(0, 2, 5, true));
    CHECK(w.Covers(0, 2, 4, true) == 0, "a picture of tick 4 answered a request for tick 5");
    CHECK(w.Covers(0, 2, 9, true) == 2, "a draw of tick 9 must answer both");
    CHECK(w.Covers(0, 3, 9, false) == 2 && w.Covers(0, 3, 9, true) == 3, "an unkeyed ticket is served only when asked for (got %llu / %llu)", (unsigned long long)w.Covers(0, 3, 9, false), (unsigned long long)w.Covers(0, 3, 9, true));
    shot_order::ShotWants b;   // before a draw: ticket 1 unkeyed (a clip frame), ticket 2 wants tick 5, ticket 3 unkeyed
    b.Add(2, 5);
    CHECK(b.BeforeDraw(0, 2, 5) == 2, "before a draw, F (tick 5) must answer the keyed ticket behind an unkeyed one (got %llu)", (unsigned long long)b.BeforeDraw(0, 2, 5));
    CHECK(b.BeforeDraw(0, 3, 5) == 2, "before a draw, an unkeyed ticket after the last keyed one is left to the draw (got %llu)", (unsigned long long)b.BeforeDraw(0, 3, 5));
    CHECK(b.BeforeDraw(0, 1, 5) == 0 && b.BeforeDraw(0, 2, 4) == 0, "before a draw, unkeyed tickets alone, or a keyed one for a later tick, are not drained");
    CHECK(!shot_order::Mismatch(5, 5) && !shot_order::Mismatch(0, 7) && !shot_order::Mismatch(5, ~0ull) && shot_order::Mismatch(5, 6) && shot_order::Mismatch(5, 4), "Mismatch: says exactly a keyed answer of another tick");
    // off the step (a bookmark): the last tick posted; on the step: its own frame
    CHECK(shot_order::Want(41, 0) == 41 && (shot_order::g_plant == 8 || shot_order::g_plant == 1 || shot_order::Want(41, 42) == 42), "Want: off the step the last tick posted, on it the step's frame");
  }
  if (g_fail) { std::printf("shot_order unit: %d FAILED (plant %d)\n", g_fail, plant); return 1; }
  std::printf("shot_order unit: PASS (plant %d)\n", plant);
  return 0;
}
