// The crowd members' thin record, game side (Session 101, lane 272; docs\renderer\SKIP_GAME_WORK_MAP.md section 20). Decision logic: member_thin_core.h (unit-tested by tools\crowd\member_thin_test.cpp).
// This file is the glue and nothing else: no function of the game is replaced, no instruction of it, no guest memory is written.
//
// Observers, all in hooks that already exist (a function takes one hook):
//   sub_82519508 (crowd_hooks.h)   the crowd draw entry: a RUN begins (OnCrowdDraw; carries the ring the draw reads, for the palette test)
//   sub_82BB0F30 (scene_crowd.h)   the op-14 recorder: at lr 0x82518450 (stands group) / 0x8276EC14 (floor object) a member run begins (OnOp14)
//   sub_82BB27D8 (crowd_hooks.h)   the op-21 recorder, observed by OnOp21: each member's world goes into the frame's per-site tally and its (LOD, type) class is remembered (OnMemberOp21)
//   sub_82BB10C0 (scene_crowd.h)   the op-15 recorder: for the two member call sites only (lr 0x82518578 / 0x8276ED64) asks DropMember()
//   sub_82509CB8 (crowd_hooks.h)   the palette copy: the class's palette exists in the ring (OnPalette)
// Dropping is "return without calling the recorder": the record is not written (RecordTag restores the scratch record, as for the cards). The member's op 21 is NEVER touched: the register file, the scene
// record's feed and the replay bookkeeping stay the game's, the game's cull flags and the ultrawide widening (lanes 176 / 180 / 234) run as ever.
//
//   --wwe2k14_rdr_crowd_member_thin=0 (default)  the hooks call the original and nothing else; the observers do one cvar read.
//   =1  CENSUS: the decision is made and counted, nothing is dropped.
//   =2  SKIP (lane 295: kSkipBuilt = true, stamp offset 1 proven by run 7200): the op 15 of every non-first member of a run is not recorded while the gate AND the stamp proof (recent full frames matched offset 1 only) hold. A refusal
//       (stamp unproven, gate not proven, latched, tiled, no palette, unknown class) records in full and is logged once per reason.
// Needs --wwe2k14_rdr_crowd_ours (+ --wwe2k14_rdr_crowd_floor for the floor site) and --wwe2k14_scene_records. Refused (census only) with the legacy --wwe2k14_scene_crowd queue path (same sites).
// Not for a determinism run (the records change: the det hash) and never while the crowd draw is tiled (MSAA / predicated tiling: one crowd draw per tile, the tally would be twice the record).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "../guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "../run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "../renderer_adapter/skips_auto.h"   // S102 K3
#include "../renderer_adapter/rdr_switches.h"   // S102 T13: the per-frame switch table (no game includes)
#include "member_thin_core.h"

#include "../renderer_game/removed_switches.h"   // S103 P9: with the stream left out the switch is a constant false defined there
REXCVAR_DECLARE(bool, wwe2k14_scene_records);
REXCVAR_DECLARE(int32_t, wwe2k14_scene_crowd);   // the legacy queue path (scene_crowd.h): same sites, exclusive

REXCVAR_DECLARE(int32_t, wwe2k14_rdr_crowd_member_thin);

REXCVAR_DECLARE(bool, wwe2k14_rdr_member_cut);

namespace wwe2k14::member_thin {

inline std::atomic<uint64_t> g_runs{0};
inline std::atomic<uint64_t> g_logged_runs{0};
inline thread_local Decider t_dec;
inline std::atomic<uint64_t> g_palettes[2];   // [ring] bit (lod * 20 + type): the class's palette was copied into that ring at least once (never cleared: the contributor's set only grows)
inline thread_local uint32_t t_read_ring = 0;
struct ClassNote { bool known = false; uint32_t type = 0, lod = 0; };
inline thread_local ClassNote t_class[kSites];   // the (LOD, type) of the member whose op 21 was just recorded, per site

inline int RawMode() { return REXCVAR_GET(wwe2k14_rdr_crowd_member_thin); }
inline bool CutRequested() { return REXCVAR_GET(wwe2k14_rdr_member_cut); }
// S102 T13: called ONCE per crowd draw run (OnCrowdDraw). The old census cvar at 2 keeps meaning the cut (lane 295's tools and tests drive it); the new switch is the per-frame one.
inline Mode EffectiveMode(bool cut) { return DecideRunMode(RawMode(), cut, REXCVAR_GET(wwe2k14_scene_crowd), REXCVAR_GET(wwe2k14_rdr_crowd_ours) /* OFF: false (member cut / census is a D3 skip of the stream's draws: inert) */ && REXCVAR_GET(wwe2k14_scene_records)); }
inline bool Observing() { return t_dec.mode != Mode::Off; }   // S102 T13: the run in progress on THIS thread is observed (census or cut)

// Lane 295: a refusal (the member is recorded although the cut is on) is logged ONCE per reason, with the reason (the 600-frame line counts them all).
inline std::atomic<uint32_t> g_refusal_logged{0};
inline void LogRefusalOnce(Reason r) {
  if (r == kProofRun || r == kFirstOfRun) return;   // by design, not a refusal
  const uint32_t bit = 1u << r;
  if (g_refusal_logged.load(std::memory_order_relaxed) & bit) return;   // (the common case: no read-modify-write on the recording thread)
  if (g_refusal_logged.fetch_or(bit, std::memory_order_relaxed) & bit) return;
  REXLOG_INFO("[rdr][crowd] member skip: refusing to drop (recording in full) because {} (logged once per reason; counts in the 600-frame line)", kReasonNames[r]);
}

inline void LogInertOnce() {   // S102 T13 review F6
  static std::atomic<bool> done{false};
  if (done.exchange(true)) return;
  REXLOG_INFO("[rdr][crowd] member cut / census requested but INERT: it needs --wwe2k14_rdr_crowd_ours and --wwe2k14_scene_records (no class is drawn from the scene record, nothing could be proven); the game records every member");
}

// S112 DEADGATES: in the stream-free build the run's mode is always Off (EffectiveMode: wwe2k14_rdr_crowd_ours is a constant false there), so nothing below that
// reads the cut's gate (g_gate) or its stamp proof (g_stamp) could run; their reporters (the binder, crowd_ours.cpp) are not compiled there either. Those reads
// are compiled out under #if WWE2K14_STREAM() (tools\scene\gate_reach_lint.py fails one left in).

// S102 UQ2 (wwe2k14_rdr_record_skip bits 2 / 4): census and the loop-exit tail. Plain per-thread counters, flushed at the next run's start; the line is every 600 armed runs.
inline thread_local MTally t_mtally;
inline thread_local Tail t_tails[kSites];
struct MSkipShared { std::atomic<uint64_t> taken[kSites]{}, declined[kSites]{}, forced[kSites]{}, tail[kSites]{}, runs{0}; };
inline MSkipShared g_mskip;
inline std::atomic<uint64_t> g_mskip_logged{0};
inline void FlushMTally() {
  MTally& t = t_mtally;
  for (int k = 0; k < kSites; ++k) {
    if (t.taken[k]) g_mskip.taken[k].fetch_add(t.taken[k], std::memory_order_relaxed);
    if (t.declined[k]) g_mskip.declined[k].fetch_add(t.declined[k], std::memory_order_relaxed);
    if (t.forced[k]) g_mskip.forced[k].fetch_add(t.forced[k], std::memory_order_relaxed);
    if (t.tail[k]) g_mskip.tail[k].fetch_add(t.tail[k], std::memory_order_relaxed);
  }
  t = MTally{};
}
inline void MaybeLogMSkip() {
  const uint64_t n = g_mskip.runs.load(std::memory_order_relaxed);
  static census_flush::Site cf_site;   // S102 CEN1: a flip phase end prints the census now (census_flush.h)
  if (n == 0 || (!census_flush::Due(cf_site) && (n % 600 != 1 || g_mskip_logged.exchange(n) == n))) return;
  const auto L = [](const std::atomic<uint64_t>& a) { return (unsigned long long)a.load(std::memory_order_relaxed); };
  REXLOG_INFO("[rdr][record_skip] members: frames {}, stands: taken {}, declined {}, forced pairings {}, loop-exit op-21 records {}; floor: taken {}, declined {}, forced pairings {}, loop-exit op-21 records {}", (unsigned long long)n,
              L(g_mskip.taken[kStands]), L(g_mskip.declined[kStands]), L(g_mskip.forced[kStands]), L(g_mskip.tail[kStands]), L(g_mskip.taken[kFloor]), L(g_mskip.declined[kFloor]), L(g_mskip.forced[kFloor]), L(g_mskip.tail[kFloor]));
}
// The op-21 recorder hook's question (scene_crowd.h, AFTER crowd_live::OnOp21 has read the member's world and class). true = do not record this member's op 21.
template <class TiledFn, class ReadFn>
inline bool SkipMemberOp21(uint32_t lr, bool floor_on, TiledFn tiled, uint32_t src, ReadFn read32, uint32_t r4 = 76, uint32_t r6 = 3) {
  (void)lr, (void)floor_on, (void)tiled, (void)src, (void)read32, (void)r4, (void)r6;
  return false;   // S112 DEADGATES: op21_armed needs a Skip run, and every run is Off in this build
}
inline thread_local bool t_replay = false;   // review F1, as card_thin::t_replay
inline bool TakeReplay() { const bool r = t_replay; t_replay = false; return r; }
inline void OnMemberLoopEntry(int site) { t_tails[site].pending = false; }
// Loop exit (the stands block draw / the floor object draw returned): true = the last member's op 21 was skipped, `out` holds its 12 words: the hook records ONE op 21 with them.
inline bool TakeMemberTail(int site, uint32_t* out) {
  if (!t_tails[site].pending) return false;
  t_tails[site].pending = false;
  std::memcpy(out, t_tails[site].w, sizeof(t_tails[site].w));
  ++t_mtally.tail[site];
  return true;
}

// The observers.
inline Mode OnCrowdDrawBegin() {   // sub_82519508 entry: the run's mode, decided ONCE (the guest manager is read only when the run is observed: OnCrowdDrawRun)
  // S102 T13: the switch is read here, ONCE per run, through the per-frame table (logs "[switch] seen"); the run's mode is stored in t_dec (Off included) and nothing else in the run reads a cvar.
  const uint64_t guest_frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  bool cut = rdr_sw::BoolSeen(rdr_sw::kMemberCut, CutRequested(), guest_frame);
  // S102 K3 (skips_auto.h): while the controller says our render thread cannot use the cuts, the run is observed as a census (raw 2 -> 1) or not at all; the binder flag is written for a Skip run only, so the frame is a full one.
  const bool auto_off = !skips_auto::Allows();
  if (auto_off) cut = false;
  // review F3b: Mode::Off, not a census: a census run still pays the observers (BeginRun, the per-member world tally, the palette notes) and keeps nothing warm that matters (the binder reports only for a Skip run, so the gate goes
  // stale either way and re-proves in 3 clean frames after an ON). A census the player asked for (raw == 1) is left as it is.
  const Mode m = auto_off ? (RawMode() == 1 ? EffectiveMode(false) : Mode::Off) : EffectiveMode(cut);
  t_dec.mode = m;
  {   // S102 UQ2: bits 2 / 4 of wwe2k14_rdr_record_skip, as card_thin's OnCrowdDraw (which runs first) read them this run
    const int64_t rs = ct::g_rs_mask.load(std::memory_order_relaxed);
    FlushMTally();
    t_dec.op21_armed[kStands] = (rs & 2) != 0 && m == Mode::Skip;
    t_dec.op21_armed[kFloor] = (rs & 4) != 0 && m == Mode::Skip;
    t_dec.op21_skipped[kStands] = t_dec.op21_skipped[kFloor] = false;
    if (t_dec.op21_armed[kStands] || t_dec.op21_armed[kFloor]) {
      g_mskip.runs.fetch_add(1, std::memory_order_relaxed);
      MaybeLogMSkip();
    }
  }
  if (m == Mode::Off) {
    if (!auto_off && (cut || RawMode() > 0)) LogInertOnce();   // S102 T13 review F6: asked for, but no class is drawn from the record: inert
    return m;
  }
  if (BinderFlag(m)) g_counts.MarkSkip(guest_frame);   // S102 T13 review F1 / F2: the binder's flag for THIS guest frame comes from the run's mode (Skip), not from the switch and never sticky
  g_observed.store(true, std::memory_order_relaxed);
  return m;
}
inline void OnCrowdDrawRun(uint32_t read_ring) {   // only when the run is observed (the mode is not Off): the ring the draw reads is the palette set the eligibility test uses
  (void)read_ring;   // S112 DEADGATES: every run is Off in this build
}
inline void OnOp14(uint32_t lr) {   // the op-14 recorder: a member run of a site begins at the site's own return address
  const int site = SiteOfOp14(lr);
  if (site < 0 || !Observing()) return;
  t_dec.BeginSiteRun(site, g_counters);
}
inline void OnPalette(uint32_t ring, uint32_t type, uint32_t lod) {   // crowd_hooks.h OnPalettes, per (type, LOD) written
  if (ring > 1 || type >= 20 || lod >= 3 || !g_observed.load(std::memory_order_relaxed)) return;
  g_palettes[ring].fetch_or(1ull << (lod * 20 + type), std::memory_order_relaxed);
}
// The op-21 observer (crowd_hooks.h OnOp21), once per member of a site: the world words as recorded (the delivery check), and the class (for the palette test of the op 15 that follows).
inline void OnMemberOp21(int site, const uint32_t words[12], bool class_known, uint32_t type, uint32_t lod) {
  if (!Observing()) return;
  g_counts.NoteWorld(wwe2k14::g_guest_frame.load(std::memory_order_relaxed), site, words);
  t_class[site] = ClassNote{class_known, type, lod};
}
// The op-15 recorder hook (scene_crowd.h): true = do not record this draw. lr = the recorder's return address; tiled = the crowd draw is tiled (MSAA / predicated tiling); floor_on = the floor is ours.
inline bool IsMemberSite(uint32_t lr) { return SiteOfOp15(lr) >= 0; }
inline bool DropMember(uint32_t lr, bool tiled, bool floor_on) {
  (void)lr, (void)tiled, (void)floor_on;
  return false;   // S112 DEADGATES: every run is Off in this build (the Off run's answer below)
}

}  // namespace wwe2k14::member_thin
