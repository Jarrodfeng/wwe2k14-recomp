// S103 lane H: the scene skips' decision wiring (src\renderer_game\scene_skip_core.h on scene_frame.h / node_switch.h), GPU-free, no game.
// Built and run by tools\renderer\scene_skip_unit.py. `scene_skip_unit.exe PLANT` runs one planted fault; the process must exit 1 (the check CAUGHT it); no argument = the real checks, exit 0.
//   1 hook_decides_alone    a hook calls scene_frame::DecideNow itself (no board): a readiness flip inside a frame makes two hooks disagree
//   2 clock_off_by_one      a hook reads the frame clock + 1: its stamp is for another frame than the one the walks are in
//   4 hold_ignored          the hook answers Ours inside a hold (the render side reported a miss)
//   5 thread_cache_stale    the per-thread answer is not keyed on the frame: frame j+1 reads frame j's answer
//   7 clk_rule            (S103 CLK2) the model-class hook asks with CLK's rule (g - 1 before latch(g)): its walks of period g are skipped by decision g - 1, the render side draws stream g + 1 from decision g
//  11 ring_model_class    (S103 CLK2 H1) the ring ask is mapped to g (a wrong phase): its stream disagrees with the decision DrawOurs draws from
//   8 lag1_latch_inputs   (S103 CLK2) the latch-stamped inputs are registered with lag 1: the first decider of frame f sees latch(f - 1)'s stamps (labelled f - 2): every bit missing (run 37's signature)
//   6 two_stamps            each hook decides again (no memo): the board holds more than one stamp for one frame
// S115 STREAMRIGS: the one build. The mode is the constant Ours (no cvar, no snapshot): plant 3 (mode 0 skips) and the mode 0 / 1 / snapshot checks are gone; the stream census
// (NoteHook / NoteStream, plants 9 and 10, the slot checks) went with the stream. A missing input never walks a frame (S103 ONF: OURS, counted): the input checks assert that.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "../../src/renderer_game/scene_skip_core.h"

using namespace scene_skip;

static int g_fail = 0;
static int g_plant = 0;
static void Check(bool ok, const char* name, const char* what) {
  std::printf("%s  %s: %s\n", ok ? "ok  " : "FAIL", name, what);
  if (!ok) ++g_fail;
}

static std::atomic<uint64_t> g_frame{1};   // the fake frame clock
static thread_local int t_bias = 0;   // S103 CLK2 (review L2): a walk-time hook is asked with the clock at g + 1 and must answer the same as a model-class hook at g
static uint64_t FakeClock() { return g_frame.load() + uint64_t(t_bias); }

static void ResetAll() {
  rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
  s.ready.store(false), s.required_inputs.store(0), s.hold_until.store(0), s.miss_hold_until.store(0), s.latched.store(false);
  for (auto& f : s.input_frame) f.store(0);
  for (auto& f : s.strike_frames) f.store(0);
  s.strike_next.store(0), s.ours.store(0), s.walks.store(0), s.misses.store(0), s.holes.store(0), s.doubles.store(0);
  for (auto& l : scene_frame::g_input_lag) l.store(0);
  for (int i = 0; i < kHookCount; ++i) g_counts.ours[i].store(0), g_counts.walks[i].store(0), g_counts.clock_swap[i].store(0), g_counts.clock_other[i].store(0);   // S103 CLK2: the clock census too
  t_answer = ThreadAnswer{};
}

// The hook's test with the planted faults applied.
static bool Q(Hook h) {
  if (g_plant == 1) {   // decides alone, per call, no board
    return scene_frame::DecideNow(Frame()).decision == uint8_t(rdr_own::Decision::Ours);
  }
  if (g_plant == 2) {   // the clock + 1
    return scene_frame::Ours(Frame() + 1);
  }
  if (g_plant == 4) {   // a hold is not honoured: ask the decision without the hold test
    const uint64_t frame = Frame();
    const rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
    return s.ready.load() && scene_frame::InputsMask(frame) == s.required_inputs.load();
  }
  if (g_plant == 5) {   // the per-thread answer is not keyed on the frame
    static thread_local bool have = false, ours = false;
    if (!have) have = true, ours = scene_frame::Ours(Frame());
    return ours;
  }
  if (g_plant == 6) {   // no memo: a second stamp for the same frame is written by every hook
    const rdr_own::OwnedPassStamp st = scene_frame::DecideNow(Frame());
    rdr_own::g_board.Put(st);
    return st.decision == uint8_t(rdr_own::Decision::Ours);
  }
  return Ours(h);
}

static void Arm(int bits) {   // register `bits` inputs (bit 0..bits-1), lag 0, and mark them captured for the current frame
  for (int b = 0; b < bits; ++b) scene_frame::RequireInputLag(b, 0);
}
static void Mark(int bits, uint64_t frame) {
  for (int b = 0; b < bits; ++b) rdr_own::InputCaptured(rdr_own::Pass::Scene3D, b, frame);
}

// The test of a hook with the plants; a walk-time hook is asked at the clock g + 1 (it maps to decision g), so every hook of a frame answers one decision.
static bool QW(int i) {
  const bool walk = kWalkTime[i];
  if (walk) t_bias = 1;
  const bool r = Q(Hook(i));
  t_bias = 0;
  return r;
}

static int StampsFor(uint64_t frame) {
  int n = 0;
  for (const rdr_own::OwnedPassStamp& s : rdr_own::g_board.Take(frame))
    if (s.pass == uint8_t(rdr_own::Pass::Scene3D)) ++n;
  return n;
}

// Every hook, `rounds` times, in frame `frame`: true = every answer equal to `want`.
static bool AllHooks(bool want, int rounds = 3) {
  for (int r = 0; r < rounds; ++r)
    for (int i = 0; i < kHookCount; ++i)
      if (QW(i) != want) return false;   // S103 CLK2: walk-time hooks asked at g + 1 map to decision g (L2); section 11 drives the real cycle
  return true;
}

int main(int argc, char** argv) {
  g_plant = argc > 1 ? std::atoi(argv[1]) : 0;
  g_clock.store(&FakeClock);

  // 2. ready, inputs stamped: every hook skips; ONE stamp per frame for any number of hooks and calls
  ResetAll();
  Arm(3), rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
  g_frame = 100, Mark(3, 100);
  Check(AllHooks(true), "ours", "ready, inputs stamped for this frame: every hook skips");
  Check(StampsFor(100) == 1, "one_stamp", "one stamp for the frame after 16 hooks x 3 calls");
  const rdr_own::OwnedPassStamp st = rdr_own::g_board.Take(100)[0];
  Check(st.guest_frame == 100 && st.decision == uint8_t(rdr_own::Decision::Ours), "stamp_frame", "the stamp carries the hook clock (frame 100) and says Ours");

  // 3. readiness flips INSIDE the frame: the answer of frame 100 does not change for any hook; the next frame decides again
  rdr_own::SetReady(rdr_own::Pass::Scene3D, false);
  Check(AllHooks(true), "memo_ready_flip", "ready cleared mid-frame: every hook still answers the frame's first decision");
  g_frame = 101, Mark(3, 101);
  Check(AllHooks(false), "next_frame_walks", "frame 101 (not ready): every hook walks");
  Check(StampsFor(101) == 1, "one_stamp_walk", "one stamp for frame 101 (GameWalks)");
  rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
  Check(AllHooks(false), "memo_walks", "ready set mid-frame 101: the frame stays the game's");

  // 4. a missing input never walks the frame (S103 ONF): ours, the bit absent from the stamp's mask (counted)
  g_frame = 102, Mark(2, 102);   // bit 2 missing
  Check(AllHooks(true), "input_missing", "an input without this frame's stamp: every hook still skips (ONF: counted, never walked)");
  Check(StampsFor(102) == 1 && rdr_own::g_board.Take(102)[0].inputs_mask == 3u, "input_missing_mask", "the stamp of frame 102 names the missing bit (mask 0x3 of 0x7)");
  g_frame = 103, Mark(3, 103);
  Check(AllHooks(true), "inputs_back", "all inputs stamped again: ours");

  // 5. a hold after a render-side miss: every hook walks for 60 frames, then ours again
  g_frame = 110, Mark(3, 110);
  Check(AllHooks(true), "pre_hold", "frame 110 ours");
  rdr_own::ReportMiss(rdr_own::Pass::Scene3D, 110);
  g_frame = 111, Mark(3, 111);
  Check(AllHooks(false), "hold", "after a miss: every hook walks (the hold)");
  g_frame = 110 + rdr_own::g_policy.hold_frames, Mark(3, 110 + rdr_own::g_policy.hold_frames);
  Check(AllHooks(true), "hold_ends", "the hold ends after hold_frames");

  // 6. two threads: the same answer for every hook, one stamp
  ResetAll();
  Arm(3), rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
  g_frame = 200, Mark(3, 200);
  Check(Q(Hook::Model), "decide_main", "the first caller (main thread) decides frame 200: Ours");   // F4: decide once BEFORE the threads start, so the readiness flipper cannot race the first decision
  std::atomic<int> wrong{0};
  auto worker = [&] {
    for (int r = 0; r < 200; ++r)
      for (int i = 0; i < kHookCount; ++i)
        if (!QW(i)) ++wrong;
  };
  std::vector<std::thread> th;
  for (int t = 0; t < 4; ++t) th.emplace_back(worker);
  std::thread flipper([&] { for (int r = 0; r < 50; ++r) rdr_own::SetReady(rdr_own::Pass::Scene3D, (r & 1) != 0); });
  for (auto& t : th) t.join();
  flipper.join();
  Check(wrong == 0, "threads_same", "4 threads x 16 hooks x 200 calls (ready flipping): every answer equals the frame's first decision (Ours)");
  Check(StampsFor(200) == 1, "threads_one_stamp", "one stamp for frame 200 after the threaded run");

  // 7. a run of frames: the answer is decided once per frame (stamps == frames), counters add up
  ResetAll();
  Arm(1), rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
  int ours_frames = 0;
  for (uint64_t f = 300; f < 340; ++f) {
    g_frame = f;
    Mark(1, f);
    rdr_own::SetReady(rdr_own::Pass::Scene3D, f % 4 != 0);   // every 4th frame not ready (the render side)
    const bool a = Q(Hook::Model);
    const bool all = AllHooks(a);
    if (!all) break;
    ours_frames += a ? 1 : 0;
    if (StampsFor(f) != 1) { ours_frames = -1000; break; }
  }
  Check(ours_frames == 30, "frame_run", "40 frames, every 4th not ready: 30 ours, 10 walks; every hook agrees; one stamp per frame");
  rdr_own::SetReady(rdr_own::Pass::Scene3D, true);

  // 8. the hook table: names and count
  Check(kHookCount == 16 && std::string(HookName(Hook::Count)) == "?", "hooks", "16 hooks, names defined");
  Check(scene_frame::kHookToStream == 1 && scene_frame::HookFrameOf(101) == 100, "offset", "the stream frame is the hook frame + 1: scene_frame::HookFrameOf, applied by DrawOurs only");

  // 10. NotSkipped moves one call from skipped to walked (the crowd / particle early outs)
  ResetAll();
  g_counts.ours[int(Hook::Crowd)].store(5);
  NotSkipped(Hook::Crowd);
  Check(g_counts.ours[int(Hook::Crowd)] == 4 && g_counts.walks[int(Hook::Crowd)] == 1, "not_skipped", "an early-out call is counted walked");

  // 11. S103 CLK2: the real cycle, per-hook phase and per-bit input lag (FRAME_CONTRACT.md 3). One PERIOD j (the clock reads j after OnSwap(j)): the model-class hook asks on the UPDATE thread
  // (decision j, the first decider of j: it sees latch(j - 1)'s stamps, labelled j - 2), a walk-time hook (ring, plane) asks on the SWAP thread (decision j - 1, made in period j - 1), then
  // latch(j) stamps every latch input with label j - 1 (latch 13 stamps nothing: decision 14 is still OURS, its stamp naming the missing bits, S103 ONF). Decision 20 is made while the render
  // side is not ready (a walk). STREAM s holds the walks of the model-class hooks of period s - 1 and the ring of period s, and the render side draws it from decision s - 1 (DrawOurs(s) =
  // HookFrameOf(s)): the three must agree for every s, across the walk (disagreement = a hole (nothing draws it) or a double (both draw it)).
  ResetAll();
  const int kBits = 17;
  for (int b = 0; b < kBits; ++b) scene_frame::RequireInputLag(b, g_plant == 8 ? 1 : 2);   // plant 8: the lag CLK left in place for latch inputs
  scene_frame::RequireInputLag(kBits, 1);   // sphere_occ: stamped by the update thread with its own frame (lag 1)
  rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
  scene_frame::g_swap_thread_hash.store(scene_frame::ThisThreadHash());   // this thread = the swap thread; the model-class asks run on a spawned (update) thread
  uint64_t latched = 0;   // plant 7 only: the "latched record" clock of CLK's rule
  bool ring_ans[64] = {}, model_ans[64] = {}, dec_ours[64] = {};
  uint32_t dec_mask[64] = {};
  int agree_bad = 0, plane_bad = 0, ours_frames2 = 0;
  for (uint64_t j = 10; j < 30; ++j) {
    g_frame = j;                                           // OnSwap(j)
    if (j == 20) rdr_own::SetReady(rdr_own::Pass::Scene3D, false);   // decision 20 is made not ready (a walk)
    std::thread update([&] {                               // the update thread's walk + update: the first decider of decision j
      if (g_plant == 7) {   // CLK's rule on a model-class hook: g - 1 before the latch
        const uint64_t f = latched < j ? j - 1 : j;
        model_ans[j] = scene_frame::Ours(f);
      } else {
        model_ans[j] = Q(Hook::Model);
        if (Q(Hook::Crowd) != model_ans[j] || Q(Hook::ShadowModule) != model_ans[j]) ++agree_bad;
      }
      rdr_own::InputCaptured(rdr_own::Pass::Scene3D, kBits, j);   // sphere_occ: the update hook stamps its own frame (after the first decision of the period here)
    });
    update.join();
    if (j == 20) rdr_own::SetReady(rdr_own::Pass::Scene3D, true);
    if (g_plant == 11) {   // a wrong phase: the ring mapped to g like a model-class hook
      ring_ans[j] = scene_frame::Ours(j);
    } else {
      ring_ans[j] = Q(Hook::RingColour);                   // the swap thread: the walk-time hooks ask decision j - 1
    }
    if (Q(Hook::Plane) != ring_ans[j] || Q(Hook::RingColour2) != ring_ans[j]) ++plane_bad;
    if (j != 13) Mark(kBits, j - 1);                       // latch(j): the latch inputs stamped at hook j - 1
    latched = j;
    for (const rdr_own::OwnedPassStamp& x : rdr_own::g_board.Take(j))
      if (x.pass == uint8_t(rdr_own::Pass::Scene3D)) dec_ours[j] = x.decision == uint8_t(rdr_own::Decision::Ours), dec_mask[j] = x.inputs_mask;
  }
  int stream_bad = 0;
  for (uint64_t s2 = 12; s2 < 30; ++s2) {   // stream s: the ring of period s, the model-class walks of period s - 1 and the render side's decision s - 1 are one answer
    if (ring_ans[s2] != dec_ours[s2 - 1] || model_ans[s2 - 1] != dec_ours[s2 - 1]) ++stream_bad;
    if (dec_ours[s2 - 1]) ++ours_frames2;
  }
  Check(stream_bad == 0 && agree_bad == 0 && plane_bad == 0, "stream_agree", "every stream s: ring (period s) == model-class (period s - 1) == decision s - 1 (what DrawOurs draws): no hole, no double across the walk of 20");
  const uint32_t all_bits = (1u << (kBits + 1)) - 1, latch_bits = (1u << kBits) - 1;
  Check(ours_frames2 == 17 && !dec_ours[20] && dec_ours[14] && dec_ours[13] && dec_ours[15] && dec_ours[11] && (dec_mask[14] & latch_bits) == 0 && dec_mask[15] == all_bits, "cycle_decides",
        "decisions 11..28 are OURS except 20 (not ready); 14 is OURS with every latch bit missing from its stamp (latch 13 stamped nothing: ONF) and 15 has all of them. A lag-1 latch input misses every bit (run 37)");
  Check(g_counts.clock_swap[int(Hook::RingColour)] == 20 && g_counts.clock_other[int(Hook::RingColour)] == 0 && g_counts.clock_swap[int(Hook::Model)] == 0 && g_counts.clock_other[int(Hook::Model)] > 0,
        "census_by_thread", "the clock census splits asks by thread: the ring on the swap thread, the model hook on the update thread");
  Check(CensusLine().find("ring 20/0(walk)") != std::string::npos && CensusLine().find("model 0/") != std::string::npos, "census_line", "the census line names each hook's thread split and its phase");
  Check(kWalkTime[int(Hook::RingColour)] && kWalkTime[int(Hook::RingColour2)] && kWalkTime[int(Hook::Plane)] && !kWalkTime[int(Hook::Model)] && !kWalkTime[int(Hook::Crowd)], "phase_table", "ring, ring2, plane are walk-time; model and crowd are model-class");
  if (g_plant == 8 && (dec_mask[15] & latch_bits) == 0) std::printf("      (run 37 signature seen: decision 15 misses every latch bit, mask 0x%x)\n", dec_mask[15]);
  // the lag windows: lag 2 takes f - 2 .. f and not f - 3; lag 1 (the sphere) takes f - 1 and f, not f - 2; the frame 0 / 1 clamp never wraps
  ResetAll();
  scene_frame::RequireInputLag(0, 2), scene_frame::RequireInputLag(1, 1);
  rdr_own::InputCaptured(rdr_own::Pass::Scene3D, 0, 98), rdr_own::InputCaptured(rdr_own::Pass::Scene3D, 1, 99);
  Check(scene_frame::InputsMask(100) == 3u, "lag_window_ok", "f = 100: lag-2 stamp 98 and lag-1 stamp 99 both count");
  rdr_own::InputCaptured(rdr_own::Pass::Scene3D, 0, 97), rdr_own::InputCaptured(rdr_own::Pass::Scene3D, 1, 98);
  Check(scene_frame::InputsMask(100) == 0u, "lag_window_old", "f = 100: lag-2 stamp 97 and lag-1 stamp 98 are too old");
  rdr_own::InputCaptured(rdr_own::Pass::Scene3D, 1, 100);
  Check((scene_frame::InputsMask(100) & 2u) == 2u, "lag_window_same", "f = 100: a lag-1 input the update hook already stamped this period (frame 100) counts");
  Check(scene_frame::InputsMask(0) == 0u && scene_frame::InputsMask(1) == 0u, "lag_clamp", "frames 0 / 1: no unsigned wrap lets an old stamp pass");

  std::printf("%s\n", g_fail ? "FAILED" : "all checks passed");
  return g_fail ? 1 : 0;
}
