// Create an Arena EDIT PARTS: two game bugs fixed on purpose (S112 CAARACE; docs\research\s112\CAARACE.md; GBF-7 and GBF-8 in
// docs\GAME_BUG_FIXES.md). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Header only, pure: no game, SDK or engine includes (the hooks in src\caa_edit_fix.h and the unit tools\game_fixes\caa_edit_fix_unit.cpp run
// THESE functions).
//
// GBF-7, the edit job. The paint manager's edit machine (sub_822A5E08) builds a callback-job descriptor on its stack
//   +0 the callback (the edit job sub_822A5DC8), +4 a second callback (0), +8 the argument (the machine)
// and hands it to the job constructor sub_82372EE8, which queues the job on the worker pool. The job swaps the category's texture words
// to the machine's temporaries through the paint data's one shared view, encodes, then copies back and restores through the view's
// current-record word, read AGAIN after the encode; game-thread code moves that word meanwhile, so the originals can go back into another
// category's record. PlanEditJob names the machine whose job runs NOW, on the constructor's thread, and the descriptor word to clear so the
// job the game still queues runs no callback (its runner sub_822A1890 calls +8, else +12, and with both 0 only deletes itself).
//
// GBF-8, the confirm's category. Every placement open stores, as the page's category (+384), the category the host's words name
// ((part +284, row +292) through sub_822AAA68; sub_83381970, and sub_83381A28 in host state 19). The controller (sub_83378DF8, host state 21)
// reads the host's words again at the confirm, but
// an A on the host list (sub_83379D18 +0x34) rewrites the row word, so after a stray press the confirm repaints another category while the
// close closes the page's. PlanRealign gives the words that name the page's category again, with the EDIT PARTS pick's own functions
// (sub_822A9F38 / sub_822AA090, as sub_83378930 +0x1A0..+0x1C8 stores them), checked by the game's own (part, row) -> category map.
#pragma once
#include <cstdint>

namespace wwe2k14::caa_edit_fix {

// Guest memory as the rules see it: big-endian values at guest addresses.
struct Mem {
  virtual ~Mem() = default;
  virtual uint8_t U8(uint32_t a) const = 0;
  virtual uint32_t U32(uint32_t a) const = 0;
};

inline bool PtrOk(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }

// ---- GBF-7: the edit job ----
inline constexpr uint32_t kEditJobFn = 0x822A5DC8u;              // the edit machine's job callback
inline constexpr uint32_t kDescFn = 0, kDescFn2 = 4, kDescArg = 8;  // the descriptor's words
inline constexpr uint32_t kMachineCategory = 28;                  // the machine's category (the job's sub_822B1620 r4)

struct JobPlan {
  uint32_t machine = 0;   // non-zero: run the edit job for this machine now
  uint32_t clear_at = 0;  // the descriptor word to write 0 before the game builds its job (its callback)
};

// The plan for one call of the job constructor (desc = its r4). Only the edit machine's own descriptor is touched: callback = the edit job,
// no second callback, a plausible machine. Any other job is the game's, untouched.
inline JobPlan PlanEditJob(const Mem& m, uint32_t desc) {
  JobPlan p;
  if (!PtrOk(desc)) return p;
  if (m.U32(desc + kDescFn) != kEditJobFn || m.U32(desc + kDescFn2) != 0) return p;
  const uint32_t machine = m.U32(desc + kDescArg);
  if (!PtrOk(machine)) return p;
  p.machine = machine;
  p.clear_at = desc + kDescFn;
  return p;
}

// ---- GBF-8: the confirm's category ----
inline constexpr uint32_t kHostPage = 904, kHostPart = 284, kHostRow = 292;  // host words (the row is a byte)
inline constexpr uint32_t kPageCategory = 384;                               // the open placement's category
inline constexpr uint32_t kCategories = 28;                                  // categories 0..27 (sub_822B1620 refuses 28 and up)

struct Realign {
  bool apply = false;    // write part / row into the host's words
  bool refused = false;  // the words differ but no pair of the pick's names the page's category: left as the game has them
  uint32_t part = 0;
  uint8_t row = 0;
};

// list_cat: the category the host's words name now; page_cat: the open placement's; part / row: the pick's words for page_cat;
// pair_cat: the category (part, row) names; zero_cat: the category (part, 0) names (the pick stores row 0 for category 3, +0x274).
inline Realign PlanRealign(uint32_t list_cat, uint32_t page_cat, uint32_t part, uint32_t row, uint32_t pair_cat, uint32_t zero_cat) {
  Realign r;
  if (page_cat >= kCategories || list_cat == page_cat) return r;
  if (pair_cat == page_cat) {
    r.apply = true;
    r.part = part;
    r.row = uint8_t(row);
    return r;
  }
  if (zero_cat == page_cat) {
    r.apply = true;
    r.part = part;
    r.row = 0;
    return r;
  }
  r.refused = true;
  return r;
}

}  // namespace wwe2k14::caa_edit_fix
