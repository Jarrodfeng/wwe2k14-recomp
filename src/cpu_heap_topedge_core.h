// wwe2k14 - S113 TOPEDGE (docs\research\s113\TOPEDGE.md): the one free block the game's top-down CYMem search misreads. Pure logic,
// no SDK includes (unit test tools\tests\cpu_heap_topedge_test.cpp); the hook is src\cpu_heap_topedge.h.
//
// The heap structure is in src\cpu_heap_overflow_core.h (16-byte cells; a header's +0 = the next block's index, +4 the previous
// block's, +8 the next FREE block's, 0 = in use; cell 0 is the head, its +8 the first free block; the free list rises and its last
// block's +8 is the cell count n).
// The game's top-down search (sub_82C2F3E0) starts at the free list's last block and steps down the blocks, testing each block i
// (next block index `next`) as (next - (next == n ? 1 : 0)) - i - 1 >= units UNSIGNED: a block that ends at the heap's end keeps the
// heap's last cell out of the new block. For a free block whose header IS that last cell (i = n - 1, next = n, no payload) the value
// is -1 = 0xFFFFFFFF: it "fits" any request, and the split carves the new block's header at n - 2 - units, inside the live block
// below, with its previous index n - 1 above it; every later top-down request carves again below the last (run 7418: the
// [heapfree] bad frees of heap 3, previous index n - 1). The bottom-up allocators (sub_82C2F5A8 / sub_82C2DCD8) leave that block
// whenever they split the heap's top free block with exactly one cell to spare (the remainder's header is i + units + 1).
// The corrected test gives that block -1 cells: it fits nothing. The block below it is always in use (the game's free merges a freed
// block with a free next block, both of its paths), so the corrected search's answer is the game's own search over the free list
// WITHOUT that block: Hide unlinks it before the game's search, Restore links it back as the list's tail after.
#pragma once

#include <cstdint>

namespace wwe2k14::cpu_heap_topedge {

inline constexpr uint32_t kIndexMask = 0x0FFFFFFFu;
inline constexpr uint32_t kCell = 16;

// True when heap [start, start + 16 n)'s free list ends at the last cell n - 1 as a block of no payload (next = n); *pred = the
// block that links to it (0 = the head cell: the top cell is the heap's only free block). False for any other heap, or a list that
// does not walk (not rising, past the heap, or longer than the heap): the game's search then runs as it is.
// rd(address) -> the guest big-endian word.
template <class Rd>
bool TopCellFree(Rd&& rd, uint32_t start, uint32_t n, uint32_t* pred) {
  *pred = 0;
  if (n < 3) return false;
  const uint32_t top = start + kCell * (n - 1);
  if ((rd(top) & kIndexMask) != n || rd(top + 8) != n) return false;  // the top cell's words are not that block's
  uint32_t p = 0, i = rd(start + 8);
  for (uint32_t steps = 0; steps < n; ++steps) {
    if (i == n - 1) {
      *pred = p;
      return true;
    }
    if (i >= n || i <= p) return false;  // the list ends (n) below the top cell, or does not rise
    p = i;
    i = rd(start + kCell * i + 8);
  }
  return false;
}

// Unlinks the top cell: the block that links to it (TopCellFree's *pred, not 0) becomes the list's tail. wr(address, word).
template <class Wr>
void Hide(Wr&& wr, uint32_t start, uint32_t n, uint32_t pred) {
  wr(start + kCell * pred + 8, n);
}

// After the game's search: the top cell linked back as the free list's tail (behind the block whose next free index is n, or the
// head cell when the list is now empty); its own +8 is still n. False when the list does not walk (nothing written).
template <class Rd, class Wr>
bool Restore(Rd&& rd, Wr&& wr, uint32_t start, uint32_t n) {
  uint32_t c = 0;
  for (uint32_t steps = 0; steps < n; ++steps) {
    const uint32_t i = rd(start + kCell * c + 8);
    if (i == n) {
      wr(start + kCell * c + 8, n - 1);
      return true;
    }
    if (i <= c || i >= n - 1) return false;
    c = i;
  }
  return false;
}

}  // namespace wwe2k14::cpu_heap_topedge
