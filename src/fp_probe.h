// wwe2k14 - determinism probes (Session 8, tasks A and 2). Everything here is default off. Settings:
//   --wwe2k14_fp_probe            the pairwise character distance probe (this comment);
//   --wwe2k14_alloc_trace_frames  boot allocation trace (second section below);
//   --wwe2k14_det_boot_alloc      holds one racing boot allocation so it always comes after the 0x836F3AAC object
//                                 (fixes that one word only, not the whole boot layout; third section).
//                                 Findings: docs/systems/determinism.md, Result 5.
//   --wwe2k14_det_boot_alloc_place=N  places that allocation at a fixed point (task 2; fourth section);
//   --wwe2k14_skel_probe (+ _dump_from / _dump_frames)  skeleton update probe (task 2; fifth section);
//   --wwe2k14_det_inline_motion   waits for the motion decompression worker after each post (task 2; last section).
//                                 Findings: docs/systems/determinism.md, Result 6.
//
// Why: two same-seed CPU vs CPU runs (docs/systems/determinism.md) first differ in the float at character object
// +2812, one bit apart. +2812 is a copy of one entry of a 9x9 float table at 0x837683D8 (row = the lower of the two
// characters' slot numbers at +1220, column = the higher; reader sub_82665E38, its callers sub_8259F9B0 and
// sub_824D2B30 store the result at +2812). The table is filled by sub_82666310: for every slot pair i < j of the
// slot table 0x836F38D0 (9 words) whose both slots are set, entry i*9+j = sub_82C327C8(slot_i[+176], slot_j[+176]),
// the distance in the x/z plane, sqrt((ax-bx)^2 + (az-bz)^2) on the floats at +0 and +8 of the two objects.
// (Addresses from the generated code: generated/default/wwe2k14_recomp.171.cpp sub_82666310,
// wwe2k14_recomp.45.cpp sub_82C327C8, wwe2k14_recomp.157.cpp sub_82665E38; `py tools/q/q.py imm 0x837683D8`.)
//
// What it does, with --wwe2k14_fp_probe=true (config/fp_probe_hooks.toml: one hook in sub_82666310 at 0x8266637C,
// right after `bl 0x82c327c8` returns, before the result is stored with stfsx):
//   - reads the host MXCSR of this thread and the guest context's cached copy (ctx.fpscr.csr: what the recompiled
//     code believes the rounding / flush bits are; it only rewrites MXCSR when the cached copy disagrees with what
//     it wants);
//   - re-reads the four input floats (the callee does not touch r3/r4) and recomputes the distance with the same
//     operation sequence as the generated sub_82C327C8, (a) under the thread's current MXCSR and (b) under round to
//     nearest with flush-to-zero / denormals-are-zero off (what PowerPC code outside VMX expects);
//   - writes one TSV row per call to out/harness/determinism/fp_NNN.tsv (NNN = log number): guest frame, host and
//     guest thread, i, j, both object pointers, the four inputs and the result as hex, MXCSR, the cached csr and
//     flags (A = recompute under the current MXCSR differs from the result: the inputs changed between the call
//     and this hook, i.e. another thread wrote them; C = the canonical recompute differs: the floating-point
//     environment changed the result; S = the cached csr disagrees with the real MXCSR in the rounding / flush
//     bits; N = rounding mode not nearest or a flush bit set);
//   - logs the first kMaxAnomalyLines rows with a flag ([wwe2k14][fpprobe] lines) and a summary every
//     kSummaryCalls calls.
// Two runs' TSVs line up by (call order within the pair, frame); tools/determinism/fp_compare.py compares them.
//
// Cost: off = one cvar read per call of the hook (a few calls per frame, only in scenes with characters). On = a
// few microseconds per call plus a buffered fprintf.
//
// Game-derived output (positions and distances of real frames): stays under out/harness/.

#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>

#include "scene_live/wrestler_hook.h"  // S101 lane29
#include "scene_live/model_release_hook.h"  // S108 RDS: the game destroys a model -> our containers forget its address (the only include: one definition of the hook)
#include "scene_live/guest_model_contrib.h"  // S103 CW-2: the guest model reader's one call at the model entry
#include "scene_live/model_hooks.h"   // S101 lane43
#include "scene_live/model_file_note.h"  // S110 SEATREL: the descriptor's note of the file its model was built from (wwe2k14_model_link)
#include "scene_live/build_levels_note.h"  // S111 LEVELSBYTE: the texture level count each descriptor's model was built with (wwe2k14_model_link)
#include "scene_live/light_index_hook.h"  // S103 A3 (bit 4): the per-node install table (called from the model-entry hooks below)
#include "scene_live/light_state_glue.h"  // S101 lane 109: the per-draw light state (LS1), read at the model call
#include "scene_live/arena_world_glue.h"  // lane 130: the arena's evaluated object worlds, read at the model call
#include "scene_live/ring_rows_glue.h"  // lane 194: the ring's per-call node rows (Ring D3 R1), read at the model call (read only, default off)
#include "scene_live/weapon_rows_glue.h"  // S103 PW-2: the weapons' per-call rows (read only), at the model call
#include "scene_live/belt_colour.h"  // S111 STOCKBELT / BELTMASKNAME: the R5 block of a created title on a stock belt (the hooks on sub_83327660, sub_82590ED8, sub_825771E8 below)

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <mutex>
#include <string>

#if defined(_WIN32)  // Session 63 (Android port): Windows / x86 only
#include <xmmintrin.h>
#else
// Session 63 (Android port): no MXCSR on ARM. The probe (off by default) reads 0 and leaves the FP state alone.
inline uint32_t _mm_getcsr() { return 0; }
inline void _mm_setcsr(uint32_t) {}
#endif

#ifdef _WIN32
#if defined(_WIN32)  // Session 63 (Android port): Windows / x86 only
#include <share.h>
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "platform/compat.h"  // <windows.h> on Windows (Session 63)
#endif

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "feed_seen.h"   // S110 FEEDREC

REXCVAR_DECLARE(bool, wwe2k14_fp_probe);

namespace wwe2k14::fpprobe {

constexpr uint32_t kMaxAnomalyLines = 24;
constexpr uint64_t kSummaryCalls = 20000;
constexpr uint32_t kRoundBits = 0x6000;  // MXCSR RC
constexpr uint32_t kFlushBits = 0x8040;  // MXCSR FTZ | DAZ

inline uint32_t GuestU32(uint32_t address WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(address, 4);
  return rex::memory::load_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(address));
}
inline float AsFloat(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}
inline uint32_t AsBits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// The generated sub_82C327C8, operation for operation (lfs, fsubs, lfs, lfs, fsubs, fmuls, fmadds, fsqrts).
// noinline + volatile inputs so it runs under whatever MXCSR the caller set and is not folded or moved.
__attribute__((noinline)) inline uint32_t Distance(uint32_t ax, uint32_t az, uint32_t bx, uint32_t bz) {
  volatile uint32_t in[4] = {ax, az, bx, bz};
  const double f0 = double(AsFloat(in[0]));
  const double f13 = double(AsFloat(in[2]));
  const double f12 = double(float(f0 - f13));
  const double f11 = double(AsFloat(in[1]));
  const double f10 = double(AsFloat(in[3]));
  const double f9 = double(float(f11 - f10));
  const double f8 = double(float(f12 * f12));
  const double f7 = double(float(std::fma(f9, f9, f8)));
  const double f1 = double(float(std::sqrt(f7)));
  return AsBits(float(f1));
}

struct Probe {
  std::mutex mutex;
  FILE* file = nullptr;
  bool opened = false;
  uint64_t calls = 0, flag_a = 0, flag_c = 0, flag_s = 0, flag_n = 0;
  uint32_t anomaly_lines = 0;

  void OpenLocked() {
    opened = true;
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const std::filesystem::path exe = std::filesystem::path(std::wstring(buf, n));
    const std::string folder = exe.parent_path().filename().string();
    std::error_code ec;
    const std::filesystem::path dir =
        std::filesystem::weakly_canonical(exe.parent_path() / ".." / ".." / "harness" / "determinism", ec);
    std::filesystem::create_directories(dir, ec);
    char num[16];
    std::snprintf(num, sizeof(num), "%03d", std::max(CurrentLogNumber(), 0));
    const std::string stem = folder == "win-amd64-release" ? "fp_" + std::string(num)
                                                           : "fp_" + folder + "_" + std::string(num);
    const std::filesystem::path path = dir / (stem + ".tsv");
    file = _fsopen(path.string().c_str(), "w", _SH_DENYNO);
    if (!file) {
      REXLOG_WARN("[wwe2k14][fpprobe] cannot write {}", path.string());
      return;
    }
    std::fprintf(file,
                 "frame\thtid\tgtid\ti\tj\ta\tb\tax\taz\tbx\tbz\tresult\trecomp_cur\trecomp_canon\tmxcsr\tcached\t"
                 "flags\n");
    REXLOG_INFO("[wwe2k14][fpprobe] writing {}", path.string());
#endif
  }
};

inline Probe& Instance() {
  static Probe p;
  return p;
}

}  // namespace wwe2k14::fpprobe

// hooks: fp_probe.hooks.cpp
// ---------------------------------------------------------------------------------------------------------------
// Boot allocation trace (--wwe2k14_alloc_trace_frames=N, default 0 = off). Task A found that which of the two
// values the slot-1 position takes at the divergence follows the boot-time heap layout (the pointer at 0x836F3AAC
// is 0xAF4A0400 or 0xAF4A0450 in different boots, docs/systems/determinism.md). This logs every request to the
// game's two allocator entry points while the guest frame is below N, so two boots with different layouts can be
// compared request by request (tools/determinism/alloc_compare.py).
// Hooks (config/fp_probe_hooks.toml), each on the second instruction (after `mflr r12`, so r12 = the caller's
// return address; r3 = size in bytes, r4 = second argument, alignment or flags, unconfirmed):
//   sub_82C2DCD8 at 0x82C2DCDC and sub_82C2F5A8 at 0x82C2F5AC (sub_827E0F90, the function that stores
//   0x836F3AAC, calls one or the other depending on sub_82C2E1E0). Both pick a heap with sub_82C2D8C0 and round the
//   size up to 16 bytes (0x82C2DD20-0x82C2DD28). Other allocation paths are not traced.
// Output: out/harness/determinism/alloc_NNN.tsv (frame, host thread, guest thread, path, size, r4, caller), and
// at the first traced call at or after frame N one [wwe2k14][alloctrace] line with the words at 0x836F3A54,
// 0x836F3A98 and 0x836F3AAC (the boot heap pointers that vary), after which tracing stops.
REXCVAR_DECLARE(int32_t, wwe2k14_alloc_trace_frames);

namespace wwe2k14::fpprobe {

struct AllocTrace {
  std::mutex mutex;
  FILE* file = nullptr;
  bool opened = false;
  std::atomic<bool> done{false};
  uint64_t rows = 0;
};

inline AllocTrace& Allocs() {
  static AllocTrace t;
  return t;
}

inline void AllocTraceHit(int path, uint32_t size, uint32_t arg, uint32_t caller) {
  const int32_t limit = REXCVAR_GET(wwe2k14_alloc_trace_frames);
  if (limit <= 0) return;
  AllocTrace& t = Allocs();
  if (t.done.load(std::memory_order_relaxed)) return;  // checked again under the lock
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  const uint32_t gtid = rex::system::XThread::IsInThread() ? rex::system::XThread::GetCurrentThread()->thread_id() : 0;
#ifdef _WIN32
  const uint32_t htid = GetCurrentThreadId();
#else
  const uint32_t htid = 0;
#endif
  std::lock_guard<std::mutex> lock(t.mutex);
  if (t.done.load(std::memory_order_relaxed)) return;
  if (!t.opened) {
    t.opened = true;
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    const std::filesystem::path exe = std::filesystem::path(std::wstring(buf, n));
    const std::string folder = exe.parent_path().filename().string();
    std::error_code ec;
    const std::filesystem::path dir =
        std::filesystem::weakly_canonical(exe.parent_path() / ".." / ".." / "harness" / "determinism", ec);
    std::filesystem::create_directories(dir, ec);
    char num[16];
    std::snprintf(num, sizeof(num), "%03d", std::max(CurrentLogNumber(), 0));
    const std::string stem = folder == "win-amd64-release" ? "alloc_" + std::string(num)
                                                           : "alloc_" + folder + "_" + std::string(num);
    const std::filesystem::path path = dir / (stem + ".tsv");
    t.file = _fsopen(path.string().c_str(), "w", _SH_DENYNO);
    if (t.file) {
      std::fprintf(t.file, "frame\thtid\tgtid\tpath\tsize\targ\tcaller\n");
      REXLOG_INFO("[wwe2k14][alloctrace] writing {} (first {} frames)", path.string(), limit);
    } else {
      REXLOG_WARN("[wwe2k14][alloctrace] cannot write {}", path.string());
    }
#endif
  }
  if (frame >= uint64_t(limit)) {
    t.done.store(true, std::memory_order_relaxed);
    REXLOG_INFO("[wwe2k14][alloctrace] stopped at frame {} after {} rows; boot heap pointers [0x836F3A54]={:08X} "
                "[0x836F3A98]={:08X} [0x836F3AAC]={:08X}",
                frame, t.rows, GuestU32(0x836F3A54), GuestU32(0x836F3A98), GuestU32(0x836F3AAC));
    if (t.file) {
      std::fclose(t.file);
      t.file = nullptr;
    }
    return;
  }
  ++t.rows;
  if (t.file) {
    std::fprintf(t.file, "%llu\t%u\t%u\t%d\t%u\t%u\t%08X\n", (unsigned long long)frame, htid, gtid, path, size, arg,
                 caller);
    if ((t.rows & 255) == 0) std::fflush(t.file);
  }
}

}  // namespace wwe2k14::fpprobe

// ---------------------------------------------------------------------------------------------------------------
// Boot allocation order (--wwe2k14_det_boot_alloc=true, default off): pins one word of the boot heap layout, the
// pointer at 0x836F3AAC. Evidence (task A, boots 335-339 with --wwe2k14_alloc_trace_frames=120): before the 1-byte
// object whose address is stored at 0x836F3AAC (sub_827E0F90, request from return address 0x827E0FB8, path 1) the
// boot thread always makes the same 1,449 requests, and guest thread 10 makes one 52-byte path-1 request through
// sub_82250050 (return address 0x82250080) that lands before the marker in some boots (335, 338) and after it in
// the others. 52 bytes = four 16-byte blocks plus, probably, one header block = 0x50, the distance between the two
// marker values. With the setting on, a path-1 request of 52 bytes from 0x82250080 on any thread other than the boot
// thread (the thread of the first allocation request) waits, before the allocator runs, until the boot thread's
// next request after the marker request enters this hook (so the marker allocation has returned), at most
// kBootAllocWaitMs. It does NOT give the whole boot a fixed layout: once released, the held request still races
// the boot thread's later requests (32, 4, 30384, 344 ... bytes), so it lands at a varying point after the marker
// (held boots 342 / 345: 3 boot-thread requests after it, a placement no natural boot showed; natural boots: 8, 19,
// 24 or 32 after it, or before it). The fixed insertion point is --wwe2k14_det_boot_alloc_place below (task 2,
// which also found that the match divergence does not follow this layout). One [wwe2k14][detalloc] line per held
// request (at most 8). The hold is given up for the rest of the run (one warning line) on the first timeout, or
// if the marker has not been seen by guest frame kBootAllocMaxFrame. Other boot-time races (other threads, path 2)
// are not changed.
REXCVAR_DECLARE(bool, wwe2k14_det_boot_alloc);

namespace wwe2k14::fpprobe {

constexpr uint32_t kMarkerCallerA = 0x827E0FB8;  // sub_827E0F90 after `bl 0x82c2dcd8` (path 1)
constexpr uint32_t kMarkerCallerB = 0x827E0FC0;  // sub_827E0F90 after `bl 0x82c2f5a8` (path 2)
constexpr uint32_t kRacingCaller = 0x82250080;   // sub_82250050 after `bl 0x82c2dcd8`
constexpr uint32_t kRacingSize = 52;
constexpr int kBootAllocWaitMs = 1000;
constexpr uint64_t kBootAllocMaxFrame = 30;  // the marker is set before frame 30 in every traced boot

inline std::atomic<uint32_t> g_boot_alloc_thread{0};  // host thread id of the first allocation request
// 0 before the marker request, 1 requested, 2 returned, 3 hold given up (timeout or no marker by kBootAllocMaxFrame)
inline std::atomic<int> g_marker_stage{0};
inline std::atomic<uint32_t> g_held_lines{0};
inline std::atomic<bool> g_heap_marker_logged{false};

// Stops all further holds this run; logs once, only if it was this call that gave up.
inline void AbandonBootAllocHold(const char* why, uint64_t frame) {
  int s = g_marker_stage.load(std::memory_order_acquire);
  while (s < 2 && !g_marker_stage.compare_exchange_weak(s, 3, std::memory_order_acq_rel)) {
  }
  if (s < 2) {
    REXLOG_WARN("[wwe2k14][detalloc] hold given up at frame {} ({}); no further requests are held this run", frame,
                why);
  }
}

inline void BootAllocOrder(int path, uint32_t size, uint32_t caller, uint32_t htid, uint64_t frame) {
  const int stage = g_marker_stage.load(std::memory_order_acquire);
  if (stage >= 2) return;  // plain load first: no locked read-modify-write once the marker is done
  if (frame >= kBootAllocMaxFrame) {
    AbandonBootAllocHold("the boot thread's 0x836F3AAC request was not seen", frame);
    return;
  }
  uint32_t boot = g_boot_alloc_thread.load(std::memory_order_acquire);
  if (boot == 0) {
    uint32_t none = 0;
    boot = g_boot_alloc_thread.compare_exchange_strong(none, htid, std::memory_order_acq_rel) ? htid : none;
  }
  if (htid == boot) {
    // CAS (boot thread only, at most twice per run) so a concurrent give-up (stage 3) is never overwritten.
    int expected = stage;
    if (caller == kMarkerCallerA || caller == kMarkerCallerB) {
      if (stage == 0) g_marker_stage.compare_exchange_strong(expected, 1, std::memory_order_acq_rel);
    } else if (stage == 1) {
      g_marker_stage.compare_exchange_strong(expected, 2, std::memory_order_acq_rel);
    }
    return;
  }
  if (path != 1 || size != kRacingSize || caller != kRacingCaller) return;
  const auto start = std::chrono::steady_clock::now();
  bool timed_out = false;
  const int before = stage;
  while (g_marker_stage.load(std::memory_order_acquire) < 2) {
    if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(kBootAllocWaitMs)) {
      timed_out = true;
      break;
    }
#ifdef _WIN32
    Sleep(0);
#endif
  }
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
  if (timed_out) AbandonBootAllocHold("a held request timed out", frame);
  if (g_held_lines.fetch_add(1) < 8) {
    const uint32_t gtid =
        rex::system::XThread::IsInThread() ? rex::system::XThread::GetCurrentThread()->thread_id() : 0;
    REXLOG_INFO("[wwe2k14][detalloc] {}-byte request from 0x{:08X} on guest thread {} {} the boot thread's 0x836F3AAC "
                "allocation (stage {} on entry, waited {} us{})",
                size, caller, gtid, timed_out ? "did NOT wait for" : "held until after", before, us.count(),
                timed_out ? ", timed out" : "");
  }
}

// Once per boot when either allocation setting is on: the boot heap pointers that vary between boots.
inline void LogHeapMarkers(uint64_t frame) {
  // Relaxed load first so allocations after the one log line do no locked read-modify-write.
  if (frame < 30 || g_heap_marker_logged.load(std::memory_order_relaxed) || g_heap_marker_logged.exchange(true)) {
    return;
  }
  REXLOG_INFO("[wwe2k14][alloctrace] heap markers at frame {}: [0x836F3A54]={:08X} [0x836F3A98]={:08X} "
              "[0x836F3AAC]={:08X}",
              frame, GuestU32(0x836F3A54), GuestU32(0x836F3A98), GuestU32(0x836F3AAC));
}

}  // namespace wwe2k14::fpprobe

// ---------------------------------------------------------------------------------------------------------------
// Fixed insertion point for the racing boot allocation (--wwe2k14_det_boot_alloc_place=N, default -1 = off; Session 8
// task 2). --wwe2k14_det_boot_alloc only keeps guest thread 10's 52-byte request (path 1, return address 0x82250080)
// after the 0x836F3AAC marker request; once released it still lands at a varying point. This setting places it at
// one chosen point instead: just before the boot thread's request number N after the marker request (the marker
// request itself is number 0, so N = 0 places it just before the marker: the layout of the boots that took the
// 0xAF4A0450 marker; N = 33 places it after 32 more boot-thread requests, the most common natural placement in the
// task A traces). Both threads wait for each other, each at most kBootAllocWaitMs:
//   - the racing request waits (before the allocator runs) until the boot thread has reached request N;
//   - the boot thread waits at the entry of request N until the racing request has returned (midasm hook at
//     0x82250080 in sub_82250050, the instruction after its `bl 0x82c2dcd8`; tools/analysis/list_function.py
//     0x82250050), so the two allocations cannot overlap in the allocator.
// If the boot thread passes request N before the racing request is seen, or either wait times out, or nothing is
// placed by guest frame kBootAllocMaxFrame, the placement is given up for the run (one warning line). One
// [wwe2k14][detplace] line per wait. Other threads' boot requests (and path 2) are not ordered by this.
// Takes precedence over --wwe2k14_det_boot_alloc when both are set.
REXCVAR_DECLARE(int32_t, wwe2k14_det_boot_alloc_place);

namespace wwe2k14::fpprobe {

// 0 idle; 1 the racing request waits for the boot thread; 2 the boot thread waits at request N; 3 the racing request
// is allocating; 4 placed (it returned); 5 given up.
inline std::atomic<int> g_place_state{0};
inline std::atomic<int64_t> g_place_boot_count{-1};  // boot-thread requests since the marker request (= 0); -1 before
inline thread_local bool t_place_inflight = false;
inline std::atomic<uint32_t> g_place_lines{0};

inline uint32_t GuestThreadId() {
  return rex::system::XThread::IsInThread() ? rex::system::XThread::GetCurrentThread()->thread_id() : 0;
}

inline void PlaceAbandon(const char* why, uint64_t frame) {
  int s = g_place_state.load(std::memory_order_acquire);
  while (s < 4 && !g_place_state.compare_exchange_weak(s, 5, std::memory_order_acq_rel)) {
  }
  if (s < 4) {
    REXLOG_WARN("[wwe2k14][detplace] placement given up at frame {} ({}); boot-thread requests since the marker: {}",
                frame, why, g_place_boot_count.load(std::memory_order_relaxed));
  }
}

inline void BootAllocPlace(int path, uint32_t size, uint32_t caller, uint32_t htid, uint64_t frame, int32_t place) {
  if (g_place_state.load(std::memory_order_acquire) >= 4) return;  // plain load once placed or given up
  if (frame >= kBootAllocMaxFrame) {
    PlaceAbandon("nothing placed by guest frame 30", frame);
    return;
  }
  uint32_t boot = g_boot_alloc_thread.load(std::memory_order_acquire);
  if (boot == 0) {
    uint32_t none = 0;
    boot = g_boot_alloc_thread.compare_exchange_strong(none, htid, std::memory_order_acq_rel) ? htid : none;
  }
  if (htid == boot) {
    int64_t n = g_place_boot_count.load(std::memory_order_relaxed);  // only the boot thread writes it
    if (n < 0) {
      if (caller != kMarkerCallerA && caller != kMarkerCallerB) return;
      n = 0;
    } else {
      ++n;
    }
    g_place_boot_count.store(n, std::memory_order_release);
    if (n != place) return;
    int s = g_place_state.load(std::memory_order_acquire);
    while (s < 2 && !g_place_state.compare_exchange_weak(s, 2, std::memory_order_acq_rel)) {
    }
    if (s >= 2) return;  // given up already
    const auto start = std::chrono::steady_clock::now();
    bool timed_out = false;
    while (g_place_state.load(std::memory_order_acquire) < 4) {
      if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(kBootAllocWaitMs)) {
        timed_out = true;
        break;
      }
#ifdef _WIN32
      Sleep(0);
#endif
    }
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
    if (timed_out) PlaceAbandon("the boot thread timed out waiting for the racing request", frame);
    const bool placed = g_place_state.load(std::memory_order_acquire) == 4;
    if (g_place_lines.fetch_add(1) < 8) {
      REXLOG_INFO("[wwe2k14][detplace] boot thread (guest thread {}) waited {} us at its request {} after the marker "
                  "(caller 0x{:08X}, {} bytes) for the racing request: {}",
                  GuestThreadId(), us.count(), n, caller, size,
                  placed ? "placed" : (timed_out ? "NOT placed (timed out)" : "NOT placed (given up)"));
    }
    return;
  }
  if (path != 1 || size != kRacingSize || caller != kRacingCaller) return;
  int s = 0;
  g_place_state.compare_exchange_strong(s, 1, std::memory_order_acq_rel);  // 0 -> 1: waiting
  if (s >= 3) return;  // another request is being placed, or given up
  if (g_place_boot_count.load(std::memory_order_acquire) > place) {
    PlaceAbandon("missed: the boot thread had passed the target request before the racing request came", frame);
    return;
  }
  const auto start = std::chrono::steady_clock::now();
  bool timed_out = false;
  for (;;) {
    int cur = g_place_state.load(std::memory_order_acquire);
    if (cur == 2) {
      if (g_place_state.compare_exchange_strong(cur, 3, std::memory_order_acq_rel)) break;
      continue;
    }
    if (cur >= 3) return;  // given up meanwhile
    if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(kBootAllocWaitMs)) {
      timed_out = true;
      break;
    }
#ifdef _WIN32
    Sleep(0);
#endif
  }
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
  if (timed_out) {
    PlaceAbandon("the racing request timed out waiting for the boot thread", frame);
  } else {
    t_place_inflight = true;  // the return hook (0x82250080) on this thread releases the boot thread
  }
  if (g_place_lines.fetch_add(1) < 8) {
    REXLOG_INFO("[wwe2k14][detplace] {}-byte request from 0x{:08X} on guest thread {} waited {} us for the boot "
                "thread's request {} after the marker: {}",
                size, caller, GuestThreadId(), us.count(), place, timed_out ? "NOT placed (timed out)" : "placing");
  }
}

inline void AllocHook(int path, uint32_t size, uint32_t arg, uint32_t caller) {
  const bool order = REXCVAR_GET(wwe2k14_det_boot_alloc);
  const int32_t place = REXCVAR_GET(wwe2k14_det_boot_alloc_place);
  if (!order && place < 0 && REXCVAR_GET(wwe2k14_alloc_trace_frames) <= 0) return;
#ifdef _WIN32
  const uint32_t htid = GetCurrentThreadId();
#else
  const uint32_t htid = 0;
#endif
  const uint64_t frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);
  if (place >= 0) {
    BootAllocPlace(path, size, caller, htid, frame, place);
  } else if (order) {
    BootAllocOrder(path, size, caller, htid, frame);
  }
  LogHeapMarkers(frame);
  AllocTraceHit(path, size, arg, caller);
}

}  // namespace wwe2k14::fpprobe

// ---------------------------------------------------------------------------------------------------------------
// Skeleton update probe (--wwe2k14_skel_probe=true, default off; Session 8 task 2). Task A found that the first
// one-bit difference of a same-seed match pair is in slot 1's position x, written only by guest thread 7 in
// sub_82BD30E8 (about 2.5 calls per frame) and sub_82BD3620 (rare). Read from the listing
// (py tools/analysis/list_function.py 0x82BD30E8): this = r31; r28 = bone count; for each bone k it multiplies the
// 4x4 matrix at [this+180] + 64k (local) by the root matrix at this+96 (parent index -1) or by the already computed
// matrix of its parent (parent index = word at P+48+80k, P = r3 at 0x82BD31C8), with VMX vmulfp/vmaddfp, and stores
// the result at [this+192] + 64k; then (r27 != 0) it subtracts an offset (x at r1+80, z at r1+88, computed by
// sub_82280008 / sub_82C32BC0) from the translation x / z (+48 / +56) of every bone. Meaning of the matrices:
// interpretation from the code shape (bone transforms), unconfirmed.
// The recompiled vmaddfp is a separate multiply and add (no fma), so for equal inputs and equal MXCSR the result
// is the same in every run. This probe records, per call, a hash of every input and output and the MXCSR, so the
// first call where two runs differ shows which input differs first (or none: then the computation or the
// floating-point state):
//   0x82BD31C8 (bone loop start)  r3 = parent table, r28 = count, r31 = this, r27: hashes of the root matrix, the
//                                 parent indices and the local matrices; MXCSR and the cached csr;
//   0x82BD339C (loop done)         hash of the local matrices again (another thread writing them mid-call would show
//                                 here) and of the output matrices; MXCSR (VMX code: flush mode on);
//   0x82BD344C (offset computed)   the offset vector at r1+80 (16 bytes);
//   0x82BD35A4 (exit)              hash of the output matrices; MXCSR; writes the row.
//   0x82BD362C (sub_82BD3620 entry, after its prologue) r3 = this, r4 = a delta vector it adds to this+80..88 and to
//                                 every bone translation: one row with the delta and the old this+80..88.
// Output: out/harness/determinism/skel_NNN.tsv. With --wwe2k14_skel_probe_dump_from=F (and _dump_frames, default
// 300) the raw bytes of every call in frames F..F+frames-1 also go to skel_NNN.bin (record layout: see
// SkelWriteRecordLocked). Compare two runs with tools/determinism/skel_compare.py. Cost when off: one cvar read per
// hook call. sub_82BD30E8 runs for every skeleton object, not only the wrestlers: run 403 logged 969,642 calls over
// the 7,252 frames that had any (about 134 per frame; about 137 per frame in the match), 3 or 4 hooks each (the
// offset hook only runs when r27 != 0), so at most about 550 cvar reads per frame (each a call returning a static
// bool), plus the rare sub_82BD3620 hook.
REXCVAR_DECLARE(bool, wwe2k14_skel_probe);
REXCVAR_DECLARE(int32_t, wwe2k14_skel_probe_dump_from);
REXCVAR_DECLARE(int32_t, wwe2k14_skel_probe_dump_frames);

namespace wwe2k14::fpprobe {

constexpr uint32_t kSkelMaxBones = 1024;

// memcpy from guest memory that returns false instead of crashing (as SafeCopy in src/frame_hash.h).
inline bool SkelSafeCopy(void* dst, const void* src, size_t n) {
  static void* (*volatile copy)(void*, const void*, size_t) = std::memcpy;
#ifdef _WIN32
  __try {
    copy(dst, src, n);
  } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
    return false;
  }
  return true;
#else
  copy(dst, src, n);
  return true;
#endif
}

inline bool SkelCopy(uint32_t guest, uint32_t length, std::string& out) {
  out.assign(length, '\0');
  if (length == 0) return true;
  if (guest < 0x10000 || uint64_t(guest) + length > 0x100000000ull) return false;
  if (uint64_t(guest) + length > 0x7F000000ull && guest < 0x80000000u) return false;  // MMIO heap
  if (wwe2k14::safe_pages::CrossesE0View(guest, length)) return false;   // BH3-5
  auto* host = REX_KERNEL_MEMORY()->TranslateVirtual<const uint8_t*>(guest);
  if (!host || !wwe2k14::wrestlers::GuestRangeReadable(guest, length)) return false;
  return SkelSafeCopy(out.data(), host, length);
}

inline uint64_t Fnv(const std::string& s) {
  uint64_t h = 1469598103934665603ull;
  for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
  return h;
}

inline uint32_t BeWord(const std::string& s, size_t off) {
  uint32_t v = 0;
  if (off + 4 <= s.size()) std::memcpy(&v, s.data() + off, 4);
  return _byteswap_ulong(v);
}

struct SkelCall {
  bool active = false, mid = false, off = false, ok_root = false, ok_par = false, ok_loc = false;
  uint64_t frame = 0;
  uint32_t self = 0, count = 0, flag27 = 0, parents = 0, local = 0, out = 0;
  uint64_t h_root = 0, h_par = 0, h_loc_in = 0, h_loc_mid = 0, h_out_mid = 0, h_out_exit = 0;
  uint32_t offset[4] = {0, 0, 0, 0};
  uint32_t mx_in = 0, mx_mid = 0, mx_exit = 0, csr_in = 0, csr_exit = 0;
  std::string root, par, loc;  // raw copies (big-endian guest bytes), kept for the dump
};
inline thread_local SkelCall t_skel;

struct SkelLog {
  std::mutex mutex;
  FILE* tsv = nullptr;
  FILE* bin = nullptr;
  bool opened = false;
  uint64_t rows = 0;
};
inline SkelLog& Skel() {
  static SkelLog s;
  return s;
}

inline void SkelOpenLocked(SkelLog& s) {
  s.opened = true;
#ifdef _WIN32
  wchar_t buf[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
  const std::filesystem::path exe = std::filesystem::path(std::wstring(buf, n));
  const std::string folder = exe.parent_path().filename().string();
  std::error_code ec;
  const std::filesystem::path dir =
      std::filesystem::weakly_canonical(exe.parent_path() / ".." / ".." / "harness" / "determinism", ec);
  std::filesystem::create_directories(dir, ec);
  char num[16];
  std::snprintf(num, sizeof(num), "%03d", std::max(CurrentLogNumber(), 0));
  const std::string stem =
      folder == "win-amd64-release" ? "skel_" + std::string(num) : "skel_" + folder + "_" + std::string(num);
  const std::filesystem::path path = dir / (stem + ".tsv");
  s.tsv = _fsopen(path.string().c_str(), "w", _SH_DENYNO);
  if (!s.tsv) {
    REXLOG_WARN("[wwe2k14][skelprobe] cannot write {}", path.string());
  } else {
    std::fprintf(s.tsv,
                 "kind\tframe\tgtid\tself\tcount\tr27\tparents\tlocal\tout\th_root\th_par\th_loc_in\th_loc_mid\t"
                 "h_out_mid\toff_x\toff_y\toff_z\toff_w\th_out_exit\tmx_in\tmx_mid\tmx_exit\tcsr_in\tcsr_exit\n");
    REXLOG_INFO("[wwe2k14][skelprobe] writing {}", path.string());
  }
  if (REXCVAR_GET(wwe2k14_skel_probe_dump_from) >= 0) {
    const std::filesystem::path bpath = dir / (stem + ".bin");
    s.bin = _fsopen(bpath.string().c_str(), "wb", _SH_DENYNO);
    if (s.bin) REXLOG_INFO("[wwe2k14][skelprobe] raw dump {}", bpath.string());
  }
#endif
}

inline bool SkelDumpFrame(uint64_t frame) {
  const int32_t from = REXCVAR_GET(wwe2k14_skel_probe_dump_from);
  const int32_t frames = std::max(0, REXCVAR_GET(wwe2k14_skel_probe_dump_frames));
  return from >= 0 && frame >= uint64_t(from) && frame < uint64_t(from) + uint64_t(frames);
}

// skel_NNN.bin record: "SKL1", u32 kind (1 = sub_82BD30E8 call, 2 = sub_82BD3620 call), u64 frame, u32 gtid,
// u32 self, u32 count (little-endian), then for kind 1: root matrix (64), parent table span (count * 80 from P),
// local matrices (count * 64, at the loop start), output matrices (count * 64, at exit), offset (16); for kind 2:
// delta (16), old this+80..+95 (16). Guest bytes as in memory (big-endian).
inline void SkelWriteRecordLocked(SkelLog& s, uint32_t kind, uint64_t frame, uint32_t gtid, uint32_t self,
                                  uint32_t count, std::initializer_list<const std::string*> parts) {
  if (!s.bin) return;
  std::fwrite("SKL1", 1, 4, s.bin);
  std::fwrite(&kind, 4, 1, s.bin);
  std::fwrite(&frame, 8, 1, s.bin);
  std::fwrite(&gtid, 4, 1, s.bin);
  std::fwrite(&self, 4, 1, s.bin);
  std::fwrite(&count, 4, 1, s.bin);
  for (const std::string* p : parts) std::fwrite(p->data(), 1, p->size(), s.bin);
}

}  // namespace wwe2k14::fpprobe

// S101 lane43: sub_82C04DF0 at 0x82C04E1C (after the prologue, before `mr r23,r3`): r3 = model object (= the skeleton), r5 = [model+200], the array the
// draw's c76 rows are cut from. Read only (src/scene_live/model_hooks.h).
// lane 245: the wrestler half of the model-entry readers (the palette copy and its first-hit log), shared by the mid-asm hook below and by the D3 wrestler scope's skip path (g_wentry, which must run it itself because a skipped
// call never reaches the mid-asm hook). `frame` = the frame the caller decided in. Read only.
inline void WrestlerModelEntryRead(uint32_t model, uint32_t palette, uint32_t r13, uint64_t frame) {
  if (!rdr_scene::live::WrestlersRegistered()) return;
  {  // R1 section 5: which thread runs sub_82C04DF0 is [U]; log it once at the first hit (guest thread id and the recording-list key [[r13]+1048]+32,
     // the chain sub_82BB10C0 reads at 0x82BB10C4-0x82BB1108: r13 -> thread block -> +1048 -> list block -> +32)
    static std::atomic<bool> logged{false};
    if (!logged.load(std::memory_order_relaxed) && !logged.exchange(true)) {
      uint32_t tls = 0, blk = 0, key = 0;
      const bool ok = wwe2k14::wrestlers::ReadWord(r13, tls) && tls && wwe2k14::wrestlers::ReadWord(tls + 1048, blk) && blk &&
                      wwe2k14::wrestlers::ReadWord(blk + 32, key);
      REXLOG_INFO("[wwe2k14][wrestlers] sub_82C04DF0 first hit: guest thread {} recording key {:08X}{} (model {:08X}, frame {})",
                  wwe2k14::fpprobe::GuestThreadId(), key, ok ? "" : " (unreadable)", model,
                  (unsigned long long)frame);
    }
  }
  if (!rdr_scene::live::Enabled()) return;
  wwe2k14::wrestlers::ModelEntry(
      rdr_scene::live::Wrestlers(), model, palette, frame,
      [](uint32_t a, uint32_t& v) { return wwe2k14::wrestlers::ReadWord(a, v); },
      [](uint32_t a, uint32_t n, std::vector<rdr_scene::Mat4>& out) { return wwe2k14::wrestlers::ReadMatrices(a, n, out); },
      wwe2k14::wrestlers::t_palette, !wwe2k14::upd_lean::On(wwe2k14::upd_lean::kEntry),   // S102 U2: no unknown-model census counters under the lean entry
      wwe2k14::upd_lean::On(wwe2k14::upd_lean::kEntry2));   // S102 U3: the consumer palette written in place
}

// lane 138 (D3): when the hook on sub_82C04DF0 skips a call, the mid-asm hook above does not run (it sits inside the function), so the D3 glue calls the same two read-only readers itself.
// lane 245: the same readers for a skipped WRESTLER colour call, plus the wrestler palette copy (the wrestler chain's bones come from it; the arena's skip does not need it).
// lane 152 (D3-F item 16): the pre-read of the call's light state, asked before the decision

REXCVAR_DECLARE(bool, wwe2k14_rdr_attire_compose);

// ---------------------------------------------------------------------------------------------------------------
// Make the motion decompression synchronous (--wwe2k14_det_inline_motion=true, default off; Session 8 task 2
// experiment; the hook function is wwe2k14_det_sync_motion). The skeleton probe and a memory watch (run 392) found
// that the local bone matrices the update thread (guest thread 7) reads in sub_82BD30E8 are also written by the motion decompression worker thread (sub_823B7AE0 ->
// sub_823FA818 -> sub_823DB1C0 -> sub_82296630; guest thread 42 in run 392) while thread 7 is reading them: a race
// that causes transient skeleton differences between runs; whether it causes the one-bit match divergence is
// unconfirmed (docs/systems/determinism.md, Result 6). The update thread posts a
// character slot to the worker in sub_823FABB8 (bl sub_823B7B90 at 0x823FACB4: clears the slot's event, sets its
// in-flight word worker+64+4*slot, sets its pending word worker+100+4*slot to 0, wakes the worker); the worker
// decompresses, signals the slot's event and sets the pending word to 1 (sub_823B7AE0 0x823B7B50-0x823B7B60); the
// update thread later waits for the event and finishes in sub_823B7C38. With this setting on, the hook right after
// the post (0x823FACB8) waits until the slot's pending word is non-zero, so the worker's writes always land at the
// same point of the update thread's frame (as if the worker were infinitely fast); everything else runs as before.
// Worker pointer: the word at 0x836F3A98 (db/cutscene_motion.json); slot: owner +1220 (the value the post used).
// At most kSyncMotionWaitMs per post; the first 4 timeouts are logged and the setting keeps trying on later posts.
// Log: one line at the first post, then a summary every kSyncMotionLogFrames guest frames while posts happen
// (posts seen, posts that had to wait, spins, total and longest wait, timeouts; counts are for the whole run).
REXCVAR_DECLARE(bool, wwe2k14_det_inline_motion);

namespace wwe2k14::fpprobe {
constexpr int kSyncMotionWaitMs = 100;
constexpr uint64_t kSyncMotionLogFrames = 600;  // summary cadence (guest frames, about 10 s at 60 fps)
inline std::atomic<uint64_t> g_sync_waits{0}, g_sync_spins{0}, g_sync_timeouts{0};
inline std::atomic<uint64_t> g_sync_waited{0}, g_sync_wait_us{0}, g_sync_max_us{0};
inline std::atomic<uint64_t> g_sync_next_log_frame{0};
}  // namespace wwe2k14::fpprobe

