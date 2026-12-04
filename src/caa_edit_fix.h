// wwe2k14 - S112 CAARACE: two Create an Arena EDIT PARTS game bugs, fixed on purpose. The rules are src\caa_edit_fix_core.h (unit
// tools\game_fixes\caa_edit_fix_unit.cpp, run by tools\game_fixes\caa_edit_fix_check.py); the finding is docs\research\s112\CAARACE.md.
//
// THESE DEPART FROM THE ORIGINAL GAME ON PURPOSE (GBF-7 and GBF-8 in docs\GAME_BUG_FIXES.md; the owner's decision 2026-12-04: legitimate game
// bugs, fixed by default in every build, no toggle).
//
// GBF-7: the edit machine sub_822A5E08 queues its edit job (sub_822A5DC8 -> sub_822A5218) on the worker pool through the job constructor
// sub_82372EE8. The job restores a category's texture words through the shared view's current-record word, which game-thread code moves while
// the job encodes; the originals then go into another category's record, the edited one keeps temporaries the machine deletes later (the logo
// is lost, and the next placement open of that category calls into a deleted texture: the run 7454 abort). At the job constructor the edit job
// now runs at once on this thread, the same function the worker would run, as the machine's own in-tick path already does while placing; the
// job the game then queues has no callback and only deletes itself (sub_822A1890). The machine finds its busy word (+140) clear and goes on.
// GBF-8: the part-placement controller sub_83378DF8 (host state 21) repaints, places and re-opens the category the host's (part, row) words name,
// while the close closes the page's own category (+384). Every open set the page's category from those words; an A on the host list
// (sub_83379D18) rewrites the row word, so a stray press while the carousel comes up made the confirm repaint another category (run 7457: the
// logo lost at edit 3). Before the controller runs, with the placement up (its own two tests), the host's words are set back to the page's
// category with the EDIT PARTS pick's own functions.
// Log: [wwe2k14][caa_edit_fix] lines, one per inline job and one per realign.
// Function-entry hooks (REX_HOOK_RAW) on sub_82372EE8 and sub_83378DF8: no codegen, no toml line.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "caa_edit_fix_core.h"

REX_EXTERN(__imp__sub_82372EE8);  // the callback-job constructor (r3 = the job block, r4 = the descriptor); queues the job on the worker pool
REX_EXTERN(__imp__sub_83378DF8);  // Create an Arena: the part-placement controller (r3 = the host), run in host state 21
REX_EXTERN(sub_822A5DC8);         // the edit machine's job callback (r3 = the machine): the edit job, then the machine's busy word cleared
REX_EXTERN(sub_822AAA68);         // (part, row) -> paint category
REX_EXTERN(sub_822A9F38);         // category -> part (the EDIT PARTS pick's own)
REX_EXTERN(sub_822AA090);         // category -> row (the EDIT PARTS pick's own)
REX_EXTERN(sub_83381888);         // the controller's first placement test (r3 = the page)
REX_EXTERN(sub_83381830);         // its second: the preview is up (r3 = the page)

namespace wwe2k14::caa_edit_fix {

inline constexpr uint32_t kPaintManager = 0x836F2C04u;  // the paint manager pointer the controller tests first

struct GuestMem final : Mem {
  const uint8_t* base;
  explicit GuestMem(const uint8_t* b) : base(b) {}
  uint8_t U8(uint32_t a) const override { return base[a]; }
  uint32_t U32(uint32_t a) const override {
    uint32_t v;
    std::memcpy(&v, base + a, 4);
    return __builtin_bswap32(v);
  }
};

inline void PutU32(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + a, &v, 4);
}

// A guest call with r3 / r4 set (the rest as on entry), every register restored after it; -> r3.
inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a0, uint32_t a1 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0;
  ctx.r4.u64 = a1;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r3 = ctx.r3.u32;
  ctx = saved;
  return r3;
}

inline std::atomic<uint32_t> g_inline_jobs{0};
inline std::atomic<uint32_t> g_realigned{0};

// GBF-8: with the placement up (the controller's own two tests, both pure reads of the page), set the host's (part, row) back to the words
// that name the page's category when they name another. The controller runs right after, so every use it makes of the words (the repaint
// flag, the place test, the re-open on B) is the page's category, as in a confirm with no stray press.
inline void RealignHost(PPCContext& ctx, uint8_t* base, uint32_t host) {
  const GuestMem m(base);
  if (!PtrOk(host) || m.U32(kPaintManager) == 0) return;
  const uint32_t page = m.U32(host + kHostPage);
  if (!PtrOk(page)) return;
  if (Call(ctx, base, sub_83381888, page) == 0 || Call(ctx, base, sub_83381830, page) == 0) return;
  const uint32_t page_cat = m.U32(page + kPageCategory);
  const uint32_t list_cat = Call(ctx, base, sub_822AAA68, m.U32(host + kHostPart), m.U8(host + kHostRow));
  if (page_cat >= kCategories || list_cat == page_cat) return;
  const uint32_t part = Call(ctx, base, sub_822A9F38, page_cat);
  const uint32_t row = Call(ctx, base, sub_822AA090, page_cat) & 0xFFu;
  const uint32_t pair_cat = Call(ctx, base, sub_822AAA68, part, row);
  const uint32_t zero_cat = Call(ctx, base, sub_822AAA68, part, 0);
  const Realign r = PlanRealign(list_cat, page_cat, part, row, pair_cat, zero_cat);
  if (r.apply) {
    PutU32(base, host + kHostPart, r.part);
    base[host + kHostRow] = r.row;
    const uint32_t n = ++g_realigned;
    REXLOG_INFO("[wwe2k14][caa_edit_fix] placement confirm: the host's words named category {}, the open placement is {}: set to part {} row {} "
                "(GBF-8, #{})", list_cat, page_cat, r.part, unsigned(r.row), n);
  } else if (r.refused) {
    REXLOG_WARN("[wwe2k14][caa_edit_fix] placement confirm: the host's words name category {}, the open placement is {}, and no pick pair names it "
                "(part {} row {} -> {}, row 0 -> {}): left as the game has them (GBF-8)", list_cat, page_cat, part, row, pair_cat, zero_cat);
  }
}

}  // namespace wwe2k14::caa_edit_fix

// GBF-7 (see the head of this file).
REX_HOOK_RAW(sub_82372EE8) {
  using namespace wwe2k14::caa_edit_fix;
  const JobPlan p = PlanEditJob(GuestMem(base), ctx.r4.u32);
  if (p.machine) {
    const uint32_t cat = GuestMem(base).U32(p.machine + kMachineCategory);
    Call(ctx, base, sub_822A5DC8, p.machine);  // the edit job, now, on this thread (it clears the machine's busy word +140)
    PutU32(base, p.clear_at, 0);               // the job queued below runs no callback
    const uint32_t n = ++g_inline_jobs;
    REXLOG_INFO("[wwe2k14][caa_edit_fix] edit job run on the editor's thread, not the worker (category {}, #{}) (GBF-7)", cat, n);
  }
  __imp__sub_82372EE8(ctx, base);
}

// GBF-8 (see the head of this file).
REX_HOOK_RAW(sub_83378DF8) {
  wwe2k14::caa_edit_fix::RealignHost(ctx, base, ctx.r3.u32);
  __imp__sub_83378DF8(ctx, base);
}
