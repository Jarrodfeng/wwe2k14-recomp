// wwe2k14 - S113 CPUOUT (docs\research\s113\CPUOUT.md): the unbound memory layout's boot plan. Pure logic, no SDK includes (unit test
// tools\tests\mem_unbound_test.cpp); the boot step, the two cvars and the log lines are in src\mem_unbound.h, which the one
// sub_8225F0F0 hook (src\mem_plan.h) calls first.
//
// What changes (the evidence for each line is in the note):
// - The CYMem heap block (heaps 0..55, the game's 0x0BD00000 bytes) is taken from guest VIRTUAL memory (the SDK's 64 KB-page heap at
//   0x40000000) instead of guest physical memory. It holds CPU data only: every GPU resource's data (texture data, vertex and index
//   buffers, shader microcode, the ring) is allocated by the D3D library with the physical bit (bit 31 of the allocation attributes),
//   which sub_8225FB30 sends to the physical windows; without the bit it goes to CYMem (headers, shader and effect objects, file data).
//   sub_8225F0F0 must still allocate a block under pool 1 (its loop cannot be skipped), so it is asked for kStubBlock bytes, and the hook
//   then puts the virtual block's address and size into the out block before sub_827FE8A8 reads them (+170 / +178) for the heap cut.
// - Pool 1 (the GPU windows) is asked [kPoolFloor, 0x1FC00000): 480 MB instead of the game's 260 MB. sub_8225F0F0 only reserves it to
//   place the block under it and frees it again (+1EC); sub_8225F2F8 cuts windows 0..54 upward from its base at their table sizes, so
//   the room the block gave back lands in the remainder window (window 55 at boot, 54 / 55 after a re-cut), which no allocation id maps
//   to (S110 REPLAN): it is the room the overflow path for full windows (lane GPUGROW) takes from.
// - kPoolFloor keeps today's free physical room above the SDK's GPU writeback block free (0x01000000..0x01BF0000, the 12,224 KB the
//   S110 plan leaves); the stub takes [0x01BF0000, 0x01C00000), the lowest 64 KB the S110 plan's block already takes at boot.
// - No table is raised (rule 6: the elastic overflow paths of lanes CPUGROW / GPUGROW replace REPLAN's fixed raises).
// - Test switch squeeze = N: every heap / window KB of the seven pair tables divided by N, boot tables rounded up and mode tables down
//   (so every re-cut still fits inside the boot layout it re-cuts, the invariant REPLAN keeps: the 22..43 re-cuts have no bound against
//   heap 54), except the budgets whose fullness the game acts on (Exempt).
#pragma once

#include <cstdint>
#include <string>

#include "mem_plan_core.h"

namespace wwe2k14::mem_unbound {

namespace mpl = wwe2k14::mem_plan;

inline constexpr uint32_t kPoolFloor = 0x01C00000u;                // pool 1's base in the unbound layout
inline constexpr uint32_t kStubBlock = 0x00010000u;                // the block sub_8225F0F0 is asked for (64 KB, never used)
inline constexpr uint32_t kSpanTo = mpl::kSpanTop - kPoolFloor;     // cfg + 24 asked: 0x1E000000 (480 MB)
inline constexpr uint32_t kPoolEnd = 0x836EE414u;                  // pool 1's end: written by sub_8225F0F0 +188, read by sub_8225F410
inline constexpr uint32_t kMaxSqueeze = 1u << 20;
inline constexpr uint32_t kMaxWords = 256;                         // the seven tables hold 192 pairs
static_assert(kPoolFloor - kStubBlock - mpl::kGuestFloor == 12224u * 1024u, "the free room above the GPU writeback block is the S110 plan's");
static_assert(kSpanTo == 0x1E000000u, "pool 1 is [0x01C00000, 0x1FC00000)");

// The budgets the squeeze leaves at the game's size: their fullness changes what the game does (not only whether an allocation fits).
// - heap 2 (S113 SQZCRASH): sub_827E2108 sizes the render command-list manager's two record buffers from heap 2's largest free block
//   at boot ((rounded down to 1 MB) - 0x1C4800, unsigned): below 2 MB it wraps to a ~2 GB ask, the allocator returns 0 and the first
//   recorded command is written at guest 0 (runs 7399 / 7400, squeeze 8). Boot table only (no re-cut table holds it).
// - heap 13: the file loader's RAM cache evicts when full and is the loader's working room for its reads in flight. A read that can never
//   fit it is served from the overflow heaps (src\cpu_heap_overflow.h, docs\research\s113\LOADBIG.md), but squeezed to 1,408 KB the
//   loader stalled at boot with every read fitting (runs 7406-7409: the loader worker and the read-end job both waiting on the request
//   queue's lock; docs\research\s113\HANGSQZ.md settles it), so the squeeze leaves it at the game's size; boot table only.
// - heap 43 in the boot table: sub_82722A88 moves its 4.5 MB allocation to another heap when heap 43's largest free block is smaller
//   (+3C..+50). The 22..43 re-cut tables' heap 43 also takes the rows they leave at 0, so it is squeezed there like the rest: kept at the
//   game's size it would make those re-cuts larger than the boot layout's 22..43 (heap 54 overrun).
// - windows 22..33 and 54: sub_825AB5E0 sizes the attire composite from the free room of window 22 + slot or 54 (+380): a picture change.
inline bool Exempt(mpl::Kind kind, bool boot_table, uint32_t id) {
  if (kind == mpl::Kind::kWindow) return (id >= 22 && id <= 33) || id == 54;
  return boot_table && (id == 2 || id == 13 || id == 43);
}

// --wwe2k14_mem_squeeze as a divisor: 0 (off) below 2.
inline uint32_t SqueezeOf(int64_t n) { return n < 2 ? 0u : n > int64_t(kMaxSqueeze) ? kMaxSqueeze : uint32_t(n); }

// A table's KB divided by n: rounded up in a boot table (never 0 for a row the game gives room), down in a mode table.
inline uint32_t Squeezed(uint32_t kb, uint32_t n, bool boot_table) {
  if (!kb || n < 2) return kb;
  return boot_table ? uint32_t((uint64_t(kb) + n - 1) / n) : kb / n;
}

struct Plan {
  bool ok = false;
  const char* why = "";
  uint32_t block_bytes = 0;            // the game's cfg + 28: the virtual block's size
  uint32_t span_from = 0, span_to = 0; // cfg + 24: the game's, asked
  uint32_t squeeze = 0;                // 0 = off
  uint32_t words = 0, exempt = 0;      // KB words squeezed; pair rows left at the game's size by Exempt
  uint32_t word_addr[kMaxWords] = {};
  uint32_t game_kb[kMaxWords] = {};
  uint32_t new_kb[kMaxWords] = {};
};

// rd(address, &word): guest big-endian words; cfg = sub_8225F0F0's r3. Reads and decides; writes nothing. Not ok (the caller keeps the
// console layout) unless both config words and every 22..42 row of the seven tables are the game's (REPLAN's own check).
template <class Rd>
Plan Decide(Rd&& rd, uint32_t cfg, uint32_t squeeze) {
  Plan p;
  uint32_t block = 0, span = 0;
  if (!rd(cfg + mpl::kBlockWord, &block) || !rd(cfg + mpl::kSpanWord, &span)) return p.why = "config words unreadable", p;
  if (block != mpl::kGameBlock || span != mpl::kGameSpan) return p.why = "config words are not the game's (changed already?)", p;
  for (const mpl::Table& t : mpl::kTables) {
    for (uint32_t i = 0; i < mpl::kIdCount; ++i) {
      const uint32_t at = mpl::FindKbWord(rd, t.addr, t.pairs, mpl::kIdFirst + i);
      if (at == ~0u) return p.why = "a pair table is not the game's (an id twice, or unreadable)", p;
      uint32_t kb = 0;
      if (at && !rd(at, &kb)) return p.why = "a pair table is unreadable", p;
      if (kb != t.game_kb[i]) return p.why = "a pair table is not the game's (changed already?)", p;
    }
  }
  p.block_bytes = block;
  p.span_from = span;
  p.span_to = kSpanTo;
  p.squeeze = squeeze;
  if (squeeze) {
    for (const mpl::Table& t : mpl::kTables) {
      for (uint32_t k = 0; k < t.pairs; ++k) {
        uint32_t id = 0, kb = 0;
        if (!rd(t.addr + 8 * k, &id) || !rd(t.addr + 8 * k + 4, &kb)) return p.why = "a pair table is unreadable", p;
        if (Exempt(t.kind, t.boot, id)) {
          ++p.exempt;
          continue;
        }
        const uint32_t to = Squeezed(kb, squeeze, t.boot);
        if (to == kb) continue;
        if (p.words == kMaxWords) return p.why = "too many words", p;
        p.word_addr[p.words] = t.addr + 8 * k + 4;
        p.game_kb[p.words] = kb;
        p.new_kb[p.words++] = to;
      }
    }
  }
  p.ok = true;
  return p;
}

// Before the original: the squeezed words, then the two config words (the stub block, pool 1's span).
template <class Wr>
void Write(Wr&& wr, uint32_t cfg, const Plan& p) {
  for (uint32_t w = 0; w < p.words; ++w) wr(p.word_addr[w], p.new_kb[w]);
  wr(cfg + mpl::kBlockWord, kStubBlock);
  wr(cfg + mpl::kSpanWord, p.span_to);
}

// After the original. sub_8225F0F0 stores the size its pool 1 reservation got ([kSpanGranted], +184) and the pool's end (+188), then
// frees the reservation (+1EC): the pool is a range, never held. A short grant (a page of the range in use at boot: not expected, the
// range is free at boot in today's layout) would leave sub_8225F2F8 a pool of the granted size; the range asked is written instead.
// A guard for that [L] fact, not a layout rule. Returns true when it wrote.
template <class Rd, class Wr>
bool FixSpan(Rd&& rd, Wr&& wr, const Plan& p) {
  uint32_t granted = 0;
  if (!rd(mpl::kSpanGranted, &granted) || granted == p.span_to) return false;
  wr(mpl::kSpanGranted, p.span_to);
  wr(kPoolEnd, mpl::kSpanTop);
  return true;
}

// "off" or "every heap / window KB / 4 (...)" (the boot log line).
inline std::string DescribeSqueeze(const Plan& p) {
  if (!p.squeeze) return "off";
  return "every heap / window KB / " + std::to_string(p.squeeze) + " (" + std::to_string(p.words) + " words; " + std::to_string(p.exempt) +
         " rows at the game's size: heaps 2, 13, boot heap 43, windows 22..33 and 54)";
}

}  // namespace wwe2k14::mem_unbound
