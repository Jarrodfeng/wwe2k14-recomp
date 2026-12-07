// wwe2k14 - GuestCallerForLog (moved verbatim from kernel_overrides.h, S115 SPLIT-3: table_act_log.h logs it and must compile on its
// own, in a hooks part, without kernel_overrides.h).
#pragma once

#include <cstdint>
#include <string>

#include <fmt/format.h>

#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xthread.h>
#include <rex/system/xtypes.h>

#include "guest_read.h"        // GuestWordReadable, GuestWordCommitted, GuestLoadBe32Guarded
#include "guest_stack_walk.h"  // WalkGuestStack

namespace wwe2k14 {

// S110 CASCRASH review: who asked for the failing request: the guest thread, the lr its import call site set (0x82261704 = the
// pool allocator sub_822616C0), then the guest return addresses above it, innermost first (the pool path: 0x8225F6E4 in
// sub_8225F650, then its requester's chain). The walk is FlightGuestThreads' guarded one (guest_stack_walk.h: every word
// table-checked, bounded by the thread's KPCR stack range); a bad word ends it with a marker. Failure path only.
inline std::string GuestCallerForLog() {
  auto* thread = rex::system::XThread::GetCurrentThread();
  auto* ts = thread ? thread->thread_state() : nullptr;
  const PPCContext* c = ts ? ts->context() : nullptr;
  if (!c) return "caller: no guest thread";
  std::string s = fmt::format("guest_thread=0x{:X} lr=0x{:08X}", thread->thread_id(), uint32_t(c->lr));
  auto* memory = REX_KERNEL_MEMORY();
  auto* pcr = thread->pcr_ptr() ? memory->TranslateVirtual<rex::system::X_KPCR*>(thread->pcr_ptr()) : nullptr;
  if (!pcr || !GuestWordReadable(thread->pcr_ptr() & ~3u, pcr)) return s + " (KPCR unreadable)";
  const uint32_t stack_high = pcr->stack_base_ptr, stack_low = pcr->stack_end_ptr;
  auto read = [&](uint32_t a, uint32_t* v) {
    if ((a & 3) != 0 || a < 0x1000) return false;
    const void* host = memory->TranslateVirtual(a);
    if (!host || !GuestWordReadable(a, host) || !GuestWordCommitted(a)) return false;
    return GuestLoadBe32Guarded(host, v);
  };
  const GuestWalkResult walk = WalkGuestStack(c->r1.u32, stack_low, stack_high, 8, read);
  for (uint32_t ret : walk.callers) s += fmt::format(" <- 0x{:08X}", ret);
  if (*walk.end) s += fmt::format(" <- ({})", walk.end);
  return s;
}

}  // namespace wwe2k14
