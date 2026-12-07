// S111 CENSUS: the function-entry memory census, host half (COVERAGE BUILD ONLY; included by src\coverage.h after the trace code, before wwe2k14_cov_hit).
// The grammar and the evaluator are src\census.h (pure). This file arms `--wwe2k14_census` (also live: `cvar wwe2k14_census ...`) on the SAME slow path the trace
// and the probe plugins use: the recompiled prologue (src\coverage_prologue.h) already calls wwe2k14_cov_hit for any function whose "last epoch seen" word is not
// the current epoch, so arming bumps the epoch once and an armed function keeps its word at kTraced until its hit budget is spent. No codegen change, no
// [[midasm_hook]]: any of the game's functions can be named at run time. While a spec wants calls the census takes them (no trace line, no return line; the
// function is recorded in the coverage window once per epoch); the call that spends the budget, or the first past the window end, is handed on to the rest of
// the slow path (traced if armed there, recorded, back on the fast path). census::OnHit (census.h) is that decision.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include <rex/logging.h>

#include "census.h"
#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "guest_read.h"
#include "probe_plugin.h"  // probe::Gpr (the context's register view)

extern "C" uint32_t wwe2k14_cov_epoch;

namespace wwe2k14::census {

// The copy itself runs under SEH on Windows (the guest_read.h GuestLoadBe32Guarded pattern: a call through a volatile pointer, clang's synchronous SEH catches a
// fault in the callee): the page table check below passes a DECOMMITTED page (BaseHeap::Decommit keeps its protection, guest_read.h GuestWordCommitted), so a
// stale pointer into freed memory would otherwise fault on a guest thread. Off Windows there is no SEH: the table check is the only guard there.
inline bool CopyGuarded(uint8_t* out, const uint8_t* host, uint32_t n) {
  static void* (*volatile copy)(void*, const void*, size_t) = std::memcpy;
#ifdef _WIN32
  __try {
    copy(out, host, n);
  } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_GUARD_PAGE ? EXCEPTION_EXECUTE_HANDLER
                                                                                                           : EXCEPTION_CONTINUE_SEARCH) {
    return false;
  }
#else
  copy(out, host, n);
#endif
  return true;
}

// Bounds-checked guest reads: every 4 KiB page of the range is checked in the guest page table before a byte is copied, and the copy is fault-guarded
// (CopyGuarded); either failing = false = `bad ptr` in the line. The last page passed is remembered for the hit (one HostMem per hit), so n small reads of one
// page check it once.
struct HostMem final : Mem {
  uint8_t* base = nullptr;
  mutable uint32_t ok_page = 0;  // page (address >> 12) last checked readable in this hit, 0 = none (no guest page 0 is ever read: addr >= 0x1000)
  bool Read(uint32_t addr, uint8_t* out, uint32_t n) const override {
    if (!base || addr < 0x1000 || n == 0 || uint64_t(addr) + n >= 0xE0000000ull) return false;
    for (uint64_t a = addr & ~3u; a < uint64_t(addr) + n; a = (a & ~0xFFFull) + 0x1000) {
      const uint32_t page = uint32_t(a >> 12);
      if (page == ok_page) continue;
      if (!GuestWordReadable(uint32_t(a), base + a)) return false;
      ok_page = page;
    }
    return CopyGuarded(out, base + addr, n);
  }
};

struct HostState {
  std::mutex mutex;  // never held together with the trace or coverage mutexes
  std::vector<Spec> specs;
  std::atomic<bool> any{false};
};
inline HostState& H() {
  static HostState* h = new HostState;  // never destroyed (guest threads at exit)
  return *h;
}

// Parses and arms the cvar value (empty = disarm). Called at start and from the cvar's change callback.
inline void Arm(const std::string& value) {
  std::string err;
  std::vector<Spec> specs = ParseAll(value, err);
  {
    auto& h = H();
    std::lock_guard<std::mutex> lock(h.mutex);
    h.specs = std::move(specs);
    h.any.store(!h.specs.empty(), std::memory_order_relaxed);
  }
  uint32_t next = __atomic_load_n(&wwe2k14_cov_epoch, __ATOMIC_RELAXED) + 1;
  if (!next || next == coverage::kTraced) next = 1;
  __atomic_store_n(&wwe2k14_cov_epoch, next, __ATOMIC_RELAXED);
  if (!err.empty()) REXLOG_WARN("[wwe2k14][census] could not read: {}(format 0xADDR[/N][@F0-F1]:[label=]KIND(args),...)", err);
  std::string list;
  {
    auto& h = H();
    std::lock_guard<std::mutex> lock(h.mutex);
    for (const Spec& s : h.specs) list += fmt::format(" 0x{:08X}/{}", s.addr, s.limit);
  }
  REXLOG_INFO("[wwe2k14][census] armed:{}", list.empty() ? std::string(" nothing (census off)") : list);
}

inline bool Any() { return H().any.load(std::memory_order_relaxed); }

// The slow path's call for an entered function: true = the census takes this call (the caller returns nullptr: no trace; the census recorded the function in
// the coverage window itself). false = not a census function, or the call that ends its spec: the rest of the slow path handles the call as for any function.
inline bool OnEntry(const char* func, uint32_t* seen, void* ctx_ptr, uint8_t* base, uint32_t epoch) {
  const uint32_t addr = coverage::FuncAddress(func);
  if (!addr) return false;
  auto& h = H();
  std::unique_lock<std::mutex> lock(h.mutex);
  Spec* sp = nullptr;
  for (Spec& s : h.specs) {
    if (s.addr == addr && !s.done) sp = &s;
  }
  if (!sp) return false;
  const uint64_t frame = g_guest_frame.load();
  const Entry e = OnHit(*sp, frame, epoch);
  // Kept: the word stays kTraced (stored under the lock, so no kTraced store can follow the ending call's epoch store, which comes after done is set).
  if (e.keep) __atomic_store_n(seen, coverage::kTraced, __ATOMIC_RELAXED);
  const uint64_t f1 = sp->f1;
  const int hits = sp->hits;
  Spec copy;
  if (e.log) copy = *sp;
  lock.unlock();
  if (e.record) {  // coverage recording, once per epoch as for any function (the census holds the function off the path that records it)
    auto& s = coverage::St();
    std::lock_guard<std::mutex> slock(s.mutex);
    if (s.enabled) s.hits.push_back(func);
  }
  if (e.log) {
    Env env;
    for (int i = 0; i < 32; ++i) env.gpr[i] = probe::Gpr(ctx_ptr, i).u32;
    HostMem mem;
    mem.base = base;
    env.mem = &mem;
    const std::string vals = Run(copy, env);
    const uint32_t lr = uint32_t(static_cast<PPCContext*>(ctx_ptr)->lr);
    REXLOG_INFO("[wwe2k14][census] 0x{:08X} #{} from 0x{:08X} (frame {}, thread {}) {}", addr, e.hit, lr, frame, GetCurrentThreadId(), vals);
  }
  if (e.passed) {
    REXLOG_INFO("[wwe2k14][census] 0x{:08X} done ({} hits logged; frame {} is past the window end {})", addr, hits, frame, f1);
  } else if (!e.keep) {
    REXLOG_INFO("[wwe2k14][census] 0x{:08X} done ({} hits logged)", addr, hits);
  }
  return e.keep;
}

}  // namespace wwe2k14::census
