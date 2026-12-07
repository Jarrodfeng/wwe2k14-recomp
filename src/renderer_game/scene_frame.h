// The scene switch: the whole 3D scene is ours, or the game's, per frame (Session 103, lane S; docs\renderer\FRAME_CONTRACT.md).
// Decision logic only: no game includes, no guest memory, no REX, no renderer. Built on node_switch.h (OWN_THE_PASS.md): one pass,
// rdr_own::Pass::Scene3D, decided once per frame by the first scene hook that runs in it; every other scene hook reads that decision.
//
//   game side (lane H):   if (scene_frame::Ours(frame)) { <the side effects the walk must still do>; return; }   // else call the original
//   inputs (lane A):      scene_frame::RequireInputLag(bit, lag) once; rdr_own::InputCaptured(Scene3D, bit, frame) where the game computes it
//   render side (lane S): scene_frame::DrawOurs(stamps, n, frame)  -> draw record j through our graph; scene_frame::Miss(frame) on a miss
//
// Unit-testable standalone (tools\scene\scene_frame_unit.cpp builds it).
#pragma once

#include <atomic>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "node_switch.h"
#include "scene_kind.h"   // S103 L2d: per-scene required masks, the flat frame, the per-kind census
#include "../renderer_scene/plane_game_gate.h"   // S103 SMX (LP): the latch saw no plane module in the game

namespace scene_frame {

// THE frame clock rule (lane H, SCENE_SKIPS.md "frame clock" [C]): the scene hooks decide with the HOOK clock (wwe2k14::g_guest_frame,
// stored in OnSwap); the stream frame that carries those walks is hook + 1 (d3_arena.h kHookToStreamOffset), and record j (EndFrame(j),
// paired with stream frame j) carries the stamps of hook frame j - 1. Every lane uses these two functions, never its own offset:
// the writer puts the board's stamps of HookFrameOf(j) into record j; the render side asks DrawOurs for HookFrameOf(stream j); lane A
// stamps InputCaptured with the hook clock.
inline constexpr uint64_t kHookToStream = 1;
inline uint64_t HookFrameOf(uint64_t stream_frame) { return stream_frame >= kHookToStream ? stream_frame - kHookToStream : 0; }

// S103 CLK2: which thread is the swap thread (the one FrameStats::OnSwap runs on): SnapshotMode (called there) notes it; the per-hook clock census splits asks by it (walk-time hooks run on the
// swap thread, model-class hooks on the update thread: FRAME_CONTRACT.md 3). 0 = not noted yet.
inline std::atomic<size_t> g_swap_thread_hash{0};
inline size_t ThisThreadHash() { return std::hash<std::thread::id>()(std::this_thread::get_id()) | size_t(1); }   // the | 1 keeps it non-zero
inline bool OnSwapThread() {
  const size_t h = g_swap_thread_hash.load(std::memory_order_relaxed);
  return h != 0 && h == ThisThreadHash();
}

// S103 CLK2 (run 38: ours 81 decisions, DrawLive drew 1 frame): the STREAM census. Per decision frame f one packed 64-bit slot word: bits 0-30 f, bit 31 "paired" (the render side read it), bits 32-47 the
// hooks that SKIPPED (answered OURS), bits 48-63 the hooks that WALKED (answered GameWalks) for f. One CAS word, no separate count: a slot is replaced atomically (review M2). Hooks write it once per hook
// per thread per frame (the thread-local `seen` mask in scene_skip::Ours), never per model call. Stream s = decision s - 1 (HookFrameOf): NoteStream(s, drawn) reads slot s - 1 and pairs "which hooks skipped
// this stream's walks" with "our picture of record s reached the binder". skip-only = a HOLE nobody draws, draw-only = a DOUBLE (ours over the game's walk), partial = one decision with both skipping and
// walking hooks (the memo makes that impossible unless a hook bypasses it), evicted = the render side read a slot a newer frame had taken (more than 64 frames behind: not counted as anything else),
// never_rendered = a slot with skips replaced before any NoteStream read it (a skipped stream the render side never reached: dropped message, NoRecord, queue skip).

// The per-frame read of --wwe2k14_rdr_scene. The game sets this pointer at start (the cvar's storage); tests set it to a local.
// Read at the point of use, every frame (never copied once at start).
inline void SnapshotMode() {
  g_swap_thread_hash.store(ThisThreadHash(), std::memory_order_relaxed);   // S103 CLK2: SnapshotMode runs in OnSwap, on the swap thread
}
// S103 OFFT / S115 STREAMLEFT: a build without the stream has one scene mode (the old mode 2, Ours): no Mode enum, no cvar, no per-frame snapshot of it.

// S103 S: DEV ONLY: decide OURS without the inputs (the integration test of mode 2 while lanes still build inputs: the frame is drawn with whatever the
// record carries). Set by live.cpp from --wwe2k14_rdr_scene_force_inputs, which a release (non +dev) build ignores. Never a player path.
#if defined(RDR_DEV)   // (RDR_DEV: the offline host rig, tools\scene\build_host_rig.ps1, is an OFF build that forces its fixtures; the game exe never defines it)
inline std::atomic<bool> g_force_inputs{false};
inline bool ForceInputs() { return g_force_inputs.load(std::memory_order_relaxed); }
#else
inline constexpr bool ForceInputs() { return false; }   // S103 OFFT: the dev override does not exist in a build without the stream
#endif

// S103 CLK2: the decision lag of each input, per bit: Decide(f) accepts a stamp labelled in [f - lag, f] (a fresher stamp is never worse; ~0 = never stamped is outside). FRAME_CONTRACT.md 3 derives
// the numbers: the first decider of frame f runs in period f BEFORE latch(f), so a latch-stamped input holds latch(f - 1)'s stamp, labelled f - 2 (lag 2); an input the update thread stamps with its
// own frame (sphere_occ) holds f - 1 (lag 1) or already f (still inside); a lag-0 input must carry f.
inline std::atomic<uint8_t> g_input_lag[32] = {};
inline void RequireInputLag(int bit, int lag) {
  rdr_own::RequireInput(rdr_own::Pass::Scene3D, bit);
  if (bit >= 0 && bit < 32) g_input_lag[bit].store(uint8_t(lag < 0 ? 0 : lag > 3 ? 3 : lag), std::memory_order_relaxed);
}
// S103 SMX (HOL2 LP): the CENSUS of missing inputs. The game never builds the plane module in some scenes (a ladder match, the Rumble: the latch says plane_no_module), so plane_constants (bit 9, scene_inputs::kInPlaneConstants)
// can never be stamped there and the census read it as missing on every frame while the frame drew. Census only: the decision, the stamp and the draw keep the full required mask. `twin_off` = the planted twin (the old census).
inline constexpr int kCensusPlaneConstantsBit = 9;
inline constexpr uint32_t CensusMissing(uint32_t missing, bool plane_no_module, bool twin_off = false) {
  return (plane_no_module && !twin_off) ? missing & ~(1u << kCensusPlaneConstantsBit) : missing;
}
inline uint32_t InputsMask(uint64_t frame) {
  rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
  const uint32_t req = s.required_inputs.load(std::memory_order_relaxed);
  uint32_t have = 0;
  for (int b = 0; b < 32; ++b) {
    if (!((req >> b) & 1u)) continue;
    const uint64_t lag = g_input_lag[b].load(std::memory_order_relaxed);
    const uint64_t lo = frame >= lag ? frame - lag : 0;
    const uint64_t got = s.input_frame[b].load(std::memory_order_acquire);
    if (got >= lo && got <= frame) have |= 1u << b;
  }
  return have;
}

// S103 X1 (docs/renderer/S103_AUDIT_REVIEW.md 2 row 2): the SET of missing required input bits, per frame, per census window. The first failing reason hides the others (trap 2): when a frame is
// InputsMissing the decision notes the whole set (required & ~stamped) under ONE key = the full mask, so a window reads {3,4}:900 {10}:300, and tools/scene/run_triage.py can say "frames freed if bit X (or X + Y)
// were stamped" (a frame is freed when its whole set is inside the stamped-now bits). One line per window (MissingLine drains the window; the caller logs it next to the [scene][render] line and at exit).
// S103 ONF: per input bit, frames decided OURS although the bit was missing (decision side), and records drawn although the record's own stamp for the bit was not fresh (render side, scene_host.cpp).
inline std::atomic<uint64_t> g_ours_missing_bit[32] = {};
inline std::atomic<uint64_t> g_ours_stale_bit[32] = {};
inline void NoteOursMissing(uint32_t missing) {
  for (int b = 0; b < 32; ++b)
    if ((missing >> b) & 1u) g_ours_missing_bit[b].fetch_add(1, std::memory_order_relaxed);
}
inline void NoteOursStale(uint32_t stale) {
  for (int b = 0; b < 32; ++b)
    if ((stale >> b) & 1u) g_ours_stale_bit[b].fetch_add(1, std::memory_order_relaxed);
}
// "[scene][ours_missing] decision: bit 10:594 bit 4:12; record: bit 10:594" (cumulative, "-" = none).
inline std::string OursMissingLine() {
  std::string d, r;
  for (int b = 0; b < 32; ++b) {
    const uint64_t a = g_ours_missing_bit[b].load(std::memory_order_relaxed), c = g_ours_stale_bit[b].load(std::memory_order_relaxed);
    if (a) d += " bit " + std::to_string(b) + ":" + std::to_string((unsigned long long)a);
    if (c) r += " bit " + std::to_string(b) + ":" + std::to_string((unsigned long long)c);
  }
  return "[scene][ours_missing] decision:" + (d.empty() ? std::string(" -") : d) + "; record:" + (r.empty() ? std::string(" -") : r);
}
namespace missing_hist {
inline std::mutex g_mu;
inline std::map<uint32_t, uint64_t> g_sets;   // missing-bits mask -> frames (this window)
inline uint64_t g_frames = 0, g_ours = 0, g_other = 0, g_missing = 0, g_first = 0, g_last = 0;   // this window
inline uint64_t g_windows = 0;
#ifdef RDR_X1_PLANTS
inline int g_plant = 0;   // test only: 1 = a set is counted under its lowest bit alone (the wrong key: {3,4} and {3} merge)
#endif
inline uint32_t KeyOf(uint32_t missing) {
#ifdef RDR_X1_PLANTS
  if (g_plant == 1 && missing) return missing & (~missing + 1u);
#endif
  return missing;
}
// One decided frame (frame = the hook frame; missing = required & ~stamped, 0 when none; ours / other say how the frame was decided).
inline void Note(uint64_t frame, bool ours, bool inputs_missing, uint32_t missing) {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_frames == 0) g_first = frame;
  g_last = frame;
  ++g_frames;
  if (ours) ++g_ours;
  else if (!inputs_missing) ++g_other;
  if (inputs_missing) { ++g_missing; ++g_sets[KeyOf(missing)]; }   // (S103 ONF: an OURS frame can carry missing bits in a build without the stream; in the stream build the two never meet)
}
inline std::string SetName(uint32_t m) {
  std::string s = "{";
  bool first = true;
  for (int b = 0; b < 32; ++b)
    if ((m >> b) & 1u) { if (!first) s += ","; s += std::to_string(b); first = false; }
  return s + "}";
}
// "[scene][missing] window N: hook frames A-B, decided F, ours O, inputs_missing M, other W; sets {3,4}:900 {10}:300 (sum ok)" (sets by frames, most first; "-" = none; a sum that does not match M prints SUM MISMATCH).
inline std::string MissingLine(bool drain = true) {
  std::lock_guard<std::mutex> l(g_mu);
  std::vector<std::pair<uint64_t, uint32_t>> v;
  uint64_t sum = 0;
  for (const auto& kv : g_sets) { v.push_back({kv.second, kv.first}); sum += kv.second; }
  std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
  std::string out = "[scene][missing] window " + std::to_string((unsigned long long)(g_windows + 1)) + ": hook frames " + std::to_string((unsigned long long)g_first) + "-" + std::to_string((unsigned long long)g_last) +
                    ", decided " + std::to_string((unsigned long long)g_frames) + ", ours " + std::to_string((unsigned long long)g_ours) + ", inputs_missing " + std::to_string((unsigned long long)g_missing) +
                    ", other " + std::to_string((unsigned long long)g_other) + "; sets";
  if (v.empty()) out += " -";
  for (size_t i = 0; i < v.size(); ++i) out += " " + SetName(v[i].second) + ":" + std::to_string((unsigned long long)v[i].first);
  out += sum == g_missing ? " (sum ok)" : " (SUM MISMATCH)";
  if (drain) {
    g_sets.clear();
    g_frames = g_ours = g_other = g_missing = 0;
    ++g_windows;
  }
  return out;
}
}  // namespace missing_hist

// The decision for frame j (record side). OURS only when the mode is Ours, the render side is ready, every input is stamped for this frame
// (or j - 1 for a lag-1 input), and the pass is not held or latched. Same rules and counters as rdr_own::Decide, with the lag rule.
inline rdr_own::OwnedPassStamp DecideNow(uint64_t frame) {
  using rdr_own::WhyNot;
  rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
  rdr_own::OwnedPassStamp st;
  st.pass = uint8_t(rdr_own::Pass::Scene3D);
  st.guest_frame = frame;
  st.inputs_mask = InputsMask(frame);
  // S103 L2d (scene_kind.h): the inputs of THIS frame's kind (match / entrance = every registered input, as before; CAW = without the parts the editor has none of).
  // Nothing published = Match. The stamp's inputs_mask keeps every registered bit that was stamped (the record's census reads it as before).
  const scene_kind::Kind kind = scene_kind::KindFor(frame);
  const uint32_t req = scene_kind::RequiredFor(kind, s.required_inputs.load(std::memory_order_relaxed));
  WhyNot why = WhyNot::None;
  if (s.latched.load(std::memory_order_acquire)) why = WhyNot::Latched;
  else if (frame < s.hold_until.load(std::memory_order_acquire)) why = WhyNot::Hold;
  else if (!s.ready.load(std::memory_order_acquire)) why = WhyNot::NotReady;
  else if (ForceInputs()) why = WhyNot::None;   // S103 S: DEV ONLY (--wwe2k14_rdr_scene_force_inputs, +dev builds): the inputs are not required
  // S103 ONF (Jarrod, DECISIONS.md: "in the player build every frame is ours"): with no stream a Walk draws NOTHING, so a frame is OURS whenever the pass is READY and not under the planned light hold
  // (above). A missing required input (or the crowd presence hold, which only withholds bit 10) is COUNTED per bit (missing_hist, ours_missing_bit, the census) and never turns the frame into a Walk.
  // Garbage is kept out by the drawer's own refusals (DrawLive: not built / not resident / holes / post inputs missing), which hold our last picture, not by this decision.
  else if (true) why = WhyNot::None;
  else if (req == 0) why = WhyNot::NoInputsRegistered;
  else if ((st.inputs_mask & req) != req) why = WhyNot::InputsMissing;   // (S103 L2d: inputs_mask holds only registered bits, so for match / entrance this is the old `!= req`)
  st.why_not = uint8_t(why);
  st.decision = uint8_t(why == WhyNot::None ? rdr_own::Decision::Ours : rdr_own::Decision::GameWalks);
  st.pad = uint8_t(kind);   // S103 L2d: the kind travels in the stamp (match = 0: a match record is byte-identical to before); the render side's freshness check asks the same kind's mask
  {
    const uint32_t cen_missing = CensusMissing(req & ~st.inputs_mask, rdr_scene::g_plane_game_no_module.load(std::memory_order_relaxed));   // S103 SMX (LP): census only
    missing_hist::Note(frame, why == WhyNot::None, cen_missing != 0 && why == WhyNot::None, cen_missing);   // S103 ONF: OURS with inputs missing is counted (the set of bits), never walked
    if (why == WhyNot::None) NoteOursMissing(cen_missing);
    scene_kind::NoteGame(kind, st.why_not, req & ~st.inputs_mask);   // S103 L2d: per scene kind, OURS share and first reason
  }
  (why == WhyNot::None ? s.ours : s.walks).fetch_add(1, std::memory_order_relaxed);
  return st;
}

// Game side: the first scene hook of frame j decides, every later one (any thread) reads the same answer.
inline rdr_own::OwnedPassStamp Decide(uint64_t frame) {
  return rdr_own::g_board.Once(rdr_own::Pass::Scene3D, frame, [&] { return DecideNow(frame); });
}
// The one test every scene hook makes.
inline bool Ours(uint64_t frame) {
  return Decide(frame).decision == uint8_t(rdr_own::Decision::Ours);
}

// Render side.
inline void SetReady(bool ready) { rdr_own::SetReady(rdr_own::Pass::Scene3D, ready); }
// Record j (the present's own record) carries the stamps of hook frame j - 1; draw ours only for {Scene3D, Ours, HookFrameOf(j)}.
inline bool DrawOurs(const rdr_own::OwnedPassStamp* stamps, uint64_t n, uint64_t stream_frame) {
  return rdr_own::DrawOurs(stamps, n, rdr_own::Pass::Scene3D, HookFrameOf(stream_frame));
}
// A frame stamped OURS that our graph could not draw: the caller repeats the last presented picture; this counts the hole and starts a hold.
// Returns true when this miss latched the scene off for the session (the caller logs the ERROR line once).
inline bool Miss(uint64_t frame, bool loading = false) {   // S103 L31A: loading = waiting for a resource: a hole + hold, never a strike
  // S103 P7 H1 (P7_DESIGN.md 3.2 R4, COMPILE_OUT_LIST.md 4): with no command stream a latched or held pass would leave the frame to a walk nothing can draw. A miss is counted (misses /
  // holes) and the host repeats its last picture; the pass never latches and no hold is raised. Returns false: no "latched off" line exists in this build.
  (void)frame, (void)loading;
  rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
  s.misses.fetch_add(1, std::memory_order_relaxed);
  s.holes.fetch_add(1, std::memory_order_relaxed);
  return false;
}
// S103 L31A: true once when loading episodes keep coming (the caller logs one WARN).
inline bool TakeLoadingWarn() { return rdr_own::TakeLoadingWarn(rdr_own::Pass::Scene3D); }
// Stream frame j held scene-class draws although record j says OURS (a hook did not return): the binder drops them; must stay 0.
inline void Double() { rdr_own::ReportDouble(rdr_own::Pass::Scene3D); }


// The census line, every 600 frames and at exit (the caller logs it).
inline std::string CensusLine() {
  rdr_own::PassState& s = rdr_own::S(rdr_own::Pass::Scene3D);
  char b[256];
  std::snprintf(b, sizeof b, "[scene][frame] mode 2, ours %llu, walks %llu, holes %llu, doubles %llu, latched %d, inputs req 0x%08x",   // mode 2 = Ours, the one mode (the line keeps its field)
                (unsigned long long)s.ours.load(), (unsigned long long)s.walks.load(),
                (unsigned long long)s.holes.load(), (unsigned long long)s.doubles.load(), int(s.latched.load()),
                s.required_inputs.load());
  std::string out = b;
  return out;
}

}  // namespace scene_frame
