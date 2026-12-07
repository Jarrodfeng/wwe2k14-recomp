// coverage.hooks.cpp: the strong definitions of coverage.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of coverage.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "coverage.h"

//@ hook_units: mark replaces=3 wrap=1 lines=155
#if defined(WWE2K14_COVERAGE)
// Slow path of the generated prologue: the first call of a function in the current window, or (Session 29) any call of
// an armed function. Returns the context when this call is traced (the prologue's guard then logs the return).
extern "C" void* wwe2k14_cov_hit(const char* func, uint32_t* seen, void* ctx_ptr, uint8_t* base, uint32_t* call) {
  using namespace wwe2k14::coverage;
  const uint32_t epoch = __atomic_load_n(&wwe2k14_cov_epoch, __ATOMIC_RELAXED);
  // S111 EQUIV-A: the headless equivalence tester (src\equiv\equiv_host.h) is running: every entered function is checked
  // against its allowlist (outside = an SEH exception the tester's guarded call turns into -1) and may be stubbed.
  if (wwe2k14::equiv::Cov().active.load(std::memory_order_relaxed)) {
    // S111 EQUIVSAFE: the caller's lr is logged with the entry (a bctrl's lr = its site + 4), and EVERY entry comes here (the word
    // stays kTraced, as a stub's): the report lists each (target, lr) the run really reached, for tools\equiv\equiv.py's comparison.
    switch (wwe2k14::equiv::OnEntry(FuncAddress(func), uint32_t(static_cast<PPCContext*>(ctx_ptr)->lr))) {
      case wwe2k14::equiv::Entry::kOutside:
        wwe2k14::equiv::RaiseOutside();
      case wwe2k14::equiv::Entry::kStubbed:
        __atomic_store_n(seen, kTraced, __ATOMIC_RELAXED);  // a stubbed function comes here on every call
        return WWE2K14_COV_STUBBED;
      case wwe2k14::equiv::Entry::kStubRan:
        __atomic_store_n(seen, kTraced, __ATOMIC_RELAXED);
        return nullptr;
      case wwe2k14::equiv::Entry::kRun:
        break;
    }
    __atomic_store_n(seen, kTraced, __ATOMIC_RELAXED);
    return nullptr;
  }
  // Session 30 (#4): a function the probe plugin took (src/probe_plugin.h): every call comes here (its word stays at
  // kTraced); enter() runs now, leave() from the prologue guard (call 0 = a plugin call, never a trace number).
  if (wwe2k14::probe::P().any.load(std::memory_order_relaxed)) {
    if (const uint32_t addr = wwe2k14::probe::ArmedAddress(func, seen, FuncAddress)) {
      __atomic_store_n(seen, kTraced, __ATOMIC_RELAXED);
      if (wwe2k14::probe::FirstInWindow(addr, epoch)) {  // coverage recording, once per window as for any function
        auto& s = St();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.enabled) s.hits.push_back(func);
      }
      wwe2k14::probe::Dispatch(true, ctx_ptr, addr);
      *call = 0;
      return ctx_ptr;
    }
  }
  if (wwe2k14::census::Any() && wwe2k14::census::OnEntry(func, seen, ctx_ptr, base, epoch)) return nullptr;  // S111 CENSUS
  auto& t = Tr();
  if (t.any.load(std::memory_order_relaxed)) {
    std::unique_lock<std::mutex> tlock(t.mutex);
    TraceSlot* slot = nullptr;
    if (auto it = t.by_seen.find(seen); it != t.by_seen.end()) {
      slot = it->second;
    } else if (const uint32_t addr = FuncAddress(func)) {
      if (auto a = t.armed.find(addr); a != t.armed.end() && a->second.remaining > 0) {
        slot = &a->second;
        t.by_seen[seen] = slot;
      }
    }
    if (slot && slot->remaining > 0) {
      const auto& ctx = *static_cast<PPCContext*>(ctx_ptr);
      const PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
      if (slot->filter_reg && regs[slot->filter_reg - 3]->u32 != slot->filter_value) {
        __atomic_store_n(seen, kTraced, __ATOMIC_RELAXED);  // not a matching call: stay armed, log nothing
        return nullptr;
      }
      if (slot->callers_mode) {  // @callers: count, one summary when the budget is spent
        ++slot->callers[uint32_t(ctx.lr)];
        ++slot->calls;
        const bool last = --slot->remaining == 0;
        __atomic_store_n(seen, last ? epoch : kTraced, __ATOMIC_RELAXED);
        if (last) {
          t.by_seen.erase(seen);
          std::vector<std::pair<uint32_t, uint32_t>> rows(slot->callers.begin(), slot->callers.end());
          std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
          std::string text;
          for (const auto& [lr, n] : rows) text += fmt::format(" 0x{:08X} x{}", lr, n);
          const uint32_t addr = slot->addr, n = slot->calls;
          tlock.unlock();
          REXLOG_INFO("[wwe2k14][trace] 0x{:08X} callers over {} calls ({} distinct, return addresses):{}", addr, n,
                      rows.size(), text);
        }
        return nullptr;
      }
      *call = ++slot->calls;
      const bool last = --slot->remaining == 0;
      const bool record = slot->cov_epoch != epoch;
      slot->cov_epoch = epoch;
      __atomic_store_n(seen, last ? epoch : kTraced, __ATOMIC_RELAXED);
      if (last) t.by_seen.erase(seen);
      const uint32_t addr = slot->addr, n = slot->calls;
      const std::vector<int> deref = slot->deref;
      const bool back = slot->back;
      tlock.unlock();
      std::string line = fmt::format(
          "[wwe2k14][trace] 0x{:08X} #{} from 0x{:08X} r3={} r4={} r5={} r6={} r7={} r8={} r9={} r10={} f1={} (frame {}, "
          "thread {})",
          addr, n, uint32_t(ctx.lr), Reg(ctx.r3.u64), Reg(ctx.r4.u64), Reg(ctx.r5.u64), Reg(ctx.r6.u64), Reg(ctx.r7.u64),
          Reg(ctx.r8.u64), Reg(ctx.r9.u64), Reg(ctx.r10.u64), ctx.f1.f64, wwe2k14::g_guest_frame.load(),
          GetCurrentThreadId());
      if (back) {
        // The caller's caller (best effort): the caller's frame top is the back chain word at r1; a non-leaf caller
        // saved its own return address 8 bytes below that (`mflr r12; stw r12,-8(r1)` before its stwu).
        const uint32_t sp = ctx.r1.u32;
        std::string via = "?";
        if (sp >= 0x1000 && sp < 0xE0000000u && !(sp & 3) && wwe2k14::GuestWordReadable(sp, base + sp)) {
          uint32_t chain_be = 0;
          std::memcpy(&chain_be, base + sp, 4);
          const uint32_t top = std::byteswap(chain_be), slot_addr = top - 8;
          if (top > sp && slot_addr < 0xE0000000u && !(slot_addr & 3) && wwe2k14::GuestWordReadable(slot_addr, base + slot_addr)) {
            uint32_t lr_be = 0;
            std::memcpy(&lr_be, base + slot_addr, 4);
            via = fmt::format("0x{:08X}", std::byteswap(lr_be));
          }
        }
        line += fmt::format(" via {}", via);
      }
      for (int reg : deref) {
        const uint32_t g = regs[reg - 3]->u32;
        line += fmt::format(" | *r{}=0x{:08X}: {}", reg, g, GuestWords(base, g));  // one log line (live.py filters)
      }
      REXLOG_INFO("{}", line);
      if (last) REXLOG_INFO("[wwe2k14][trace] 0x{:08X} done ({} calls logged)", addr, n);
      if (record) {  // coverage recording, once per window as for any function
        auto& s = St();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.enabled) s.hits.push_back(func);
      }
      return ctx_ptr;
    }
  }
  auto& s = St();
  std::lock_guard<std::mutex> lock(s.mutex);
  __atomic_store_n(seen, epoch, __ATOMIC_RELAXED);
  if (s.enabled) s.hits.push_back(func);  // Session 29: epochs also move for tracing, with recording off
  return nullptr;
}

// Session 29: the traced call returns (the prologue guard's destructor).
extern "C" void wwe2k14_trace_ret(void* ctx_ptr, const char* func, uint32_t call) {
  using namespace wwe2k14::coverage;
  if (call == 0) {  // Session 30 (#4): a probe plugin's call returns
    wwe2k14::probe::Dispatch(false, ctx_ptr, FuncAddress(func));
    return;
  }
  const auto& ctx = *static_cast<PPCContext*>(ctx_ptr);
  const uint32_t addr = FuncAddress(func);
  bool dump = false;
  {
    auto& t = Tr();
    std::lock_guard<std::mutex> lock(t.mutex);
    if (auto a = t.armed.find(addr); a != t.armed.end()) dump = a->second.deref_ret;
  }
  std::string extra;
  if (dump) {
    uint8_t* base = REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0);
    extra = fmt::format(" | *ret: {}", GuestWords(base, ctx.r3.u32));
  }
  REXLOG_INFO("[wwe2k14][trace] 0x{:08X} #{} -> r3={} f1={}{}", addr, call, Reg(ctx.r3.u64), ctx.f1.f64, extra);
}

#endif
