// wwe2k14 - S113 CPUGROW (docs\research\s113\CPUGROW.md): every CYMem CPU heap grows past its 360 size. Pure logic, no SDK
// includes (unit test tools\tests\cpu_heap_overflow_test.cpp); the hooks, the cvar and the log lines are in src\cpu_heap_overflow.h.
//
// How the game's CYMem heaps work (read from the listings; the addresses are in CPUGROW.md "What I read"):
// - 64 heap descriptors of 36 bytes at [0x8392FFE4] (= 0x8392ED70, set by sub_82C2E2F8) and 64 critical sections of 28 bytes from
//   0x8392F8B0 (sub_82C2D700 initialises all 64). The boot cuts 56 heaps (sub_82C2E2F8 is called with 56), so ids 56..63 have a
//   descriptor slot (up to the thread table at 0x8392F670) and a lock that the game never uses.
// - A descriptor: +0 the heap's first byte, +4 its end, +8 / +12 the same two as cut, +16 -1, +20 1 (the heap is live), +24 the
//   pair index, +28 an 8-byte name.
// - A heap is 16-byte cells; a block is one header cell and its payload. Header +0: the next block's cell index (low 28 bits; the
//   top 4 bits are the request's tag), +4 the previous block's index, +8 the next FREE block's index (0 = the block is in use),
//   +12 the heap id. Cell 0 is the head (+0 = 1, +8 = the first free block); the last block's next is the cell count. The three
//   allocators (sub_82C2DCD8 bytes, sub_82C2F5A8 16-byte units, sub_82C2F718 aligned: sub_82C2F5A8 then sub_82C2E208) take the
//   first free block that fits in the heap the CURRENT THREAD names (sub_82C2D8C0), and return 0 when none fits.
// - What reads a block's heap: the free (sub_82C2E808: [buf-4] & 255, then that id's descriptor and lock), the size query
//   (sub_82C2E990: the byte at buf-1), the loader's request (sub_82C2DE98: the byte at buf-1, compared with the loader's heap).
//   None of them reads the upper three bytes of word +12.
// - Re-cuts reset heaps whole (the cells re-laid, no block freed one by one): sub_82C2EA70(first, ...) heaps first..54 (all five
//   callers pass r6 = 1; [0x8392FFDC] = 55 bounds the loop), sub_82C2F000(22, 43) heaps 22..43; sub_82C2E0D0 resets heap 13 only.
//
// The structure: an overflow block is a GAME block in a GAME heap. The overflow room is heap ids 56..63 ("chunks"), each laid by us
// over guest virtual memory exactly as the game lays a heap (LayChunk) and then run by the game's own allocate / free / size code.
// A full elastic heap k asks once more with the current thread's heap answered as a chunk (src\cpu_heap_overflow.h); the block's
// word +12 then carries k + 1 in its second byte (Stamp), so a re-cut of heap k frees k's overflow blocks with the game's own free
// (OwnedBlocks) and the arena does not leak across matches. Heap 13 (the file loader's cache: on a full heap it evicts and asks
// again, sub_82C54BB0) stays bounded: its fullness is a signal the game acts on.
#pragma once

#include <cstdint>
#include <vector>

namespace wwe2k14::cpu_heap_overflow {

inline constexpr uint32_t kHeapTablePtr = 0x8392FFE4u;  // [this] = the descriptors (sub_82C2E2F8 +12C stores 0x8392ED70)
inline constexpr uint32_t kDescStride = 36;
inline constexpr uint32_t kLocks = 0x8392F8B0u;  // heap id k's critical section = kLocks + 28 k (sub_82C2D700, sub_82C2DCD8 +30)
inline constexpr uint32_t kLockStride = 28;
inline constexpr uint32_t kGameHeaps = 56;  // the heaps the boot cuts (sub_827FE8A8 +1CC calls sub_82C2E2F8 with r4 = 56)
inline constexpr uint32_t kHeapSlots = 64;  // descriptor slots / locks the game reserves
inline constexpr uint32_t kFirstChunk = kGameHeaps;
inline constexpr uint32_t kMaxChunks = kHeapSlots - kGameHeaps;
inline constexpr uint32_t kCommonHeap = 54;  // [0x8392FFD8] ('common', sub_82C2D7E8(54)): the last heap a full re-cut resets
inline constexpr uint32_t kRestHeap = 55;    // [0x8392FFDC] ('Debug', sub_82C2D7F8(55)): never reset by a re-cut
inline constexpr uint32_t kLoaderHeap = 13;  // the file loader's read buffer / RAM file cache (bounded: it evicts when full)
inline constexpr uint32_t kLoaderObject = 0x839400ACu;  // [this] + 76 = the loader's heap id (sub_82C36298)
inline constexpr uint32_t kChunkBytes = 128u << 20;  // one overflow heap; a bigger single request gets a chunk of its own size
inline constexpr uint32_t kChunkAlign = 64u << 10;
// The room the game holds back past a heap's end (sub_827FE8A8 +1A8..+1CC cuts its heaps over [block, block + size - 512)): a block
// split at a heap's top writes the following cell's words AT the heap's end (its +4 link), which in the game's layout is that slack or
// the next heap's head. A chunk keeps the same slack, or that write lands past the chunk (runs 7403-7405: the loader's top-down never-fit
// read faulted writing 0x70000004, the end of overflow heap 56 at 0x68000000 + 128 MB, + 4).
inline constexpr uint32_t kChunkSlack = 512;
inline constexpr uint32_t kIndexMask = 0x0FFFFFFFu;

// A heap whose full state is served from overflow room: the game's 56 heaps except the loader's evicting cache.
inline bool Elastic(uint32_t heap, uint32_t loader_heap) {
  return heap < kGameHeaps && heap != kLoaderHeap && heap != loader_heap;
}

inline bool IsChunk(uint32_t id) { return id >= kFirstChunk && id < kHeapSlots; }

// A 0 from `heap` is asked again in the overflow heaps: an elastic game heap, or an overflow heap the game named itself (the file
// loader keeps a destination block's heap byte at request +116, sub_82C36600 -> sub_82C363D8, and asks its read buffer in that
// heap: sub_82C36DA0 / sub_82C37070 -> sub_82C36308 -> sub_82C2DE28 + sub_82C2F718).
inline bool Retried(uint32_t heap, uint32_t loader_heap) { return Elastic(heap, loader_heap) || IsChunk(heap); }

// The owner a retried block is stamped with: the game heap that was full, or -1 when the game asked an overflow heap itself (the
// owner is not known; such a block is the game's to free, as the loader frees its read buffer, and no re-cut frees it).
inline int OwnerOf(uint32_t heap) { return heap < kGameHeaps ? int(heap) : -1; }

// A request's true size in bytes, saturated at 0xFFFFFFFF (sub_82C2F5A8 asks in 16-byte units; sub_82C2F718 asks bytes plus the
// alignment): a 32-bit wrap would make a 4 GB+ request look small.
inline uint32_t UnitBytes(uint32_t units) { return units >= 0x10000000u ? 0xFFFFFFFFu : units << 4; }
inline uint32_t AlignedBytes(uint32_t bytes, uint32_t align) {
  if (!bytes) return 0;
  const uint64_t sum = uint64_t(bytes) + align;
  return sum > 0xFFFFFFFFu ? 0xFFFFFFFFu : uint32_t(sum);
}

// S113 LOADBIG (docs\research\s113\LOADBIG.md): the 16-byte cells sub_82C2F718 asks sub_82C2F5A8 for (the size and the alignment,
// each rounded up to 16 bytes), saturated; whether a heap of `cells` cells can EVER place that many (its largest block is cells - 2:
// cell 0 is the head, cell 1 the one block's header; sub_82C2F5A8 places a block when next - i - 1 >= units); and the loader's
// read buffer / RAM cache heap (13, or the id the loader object names).
inline uint32_t AlignedUnits(uint32_t bytes, uint32_t align) {
  const uint64_t units = (uint64_t(bytes) + 15) / 16 + (uint64_t(align) + 15) / 16;
  return units > 0xFFFFFFFFu ? 0xFFFFFFFFu : uint32_t(units);
}
inline bool NeverFits(uint32_t units, uint32_t cells) { return cells < 2 || units > cells - 2; }
inline bool IsLoaderHeap(uint32_t heap, uint32_t loader_heap) {
  return heap < kGameHeaps && (heap == kLoaderHeap || heap == loader_heap);
}

inline uint32_t Desc(uint32_t table, uint32_t id) { return table + kDescStride * id; }
inline uint32_t Lock(uint32_t id) { return kLocks + kLockStride * id; }

// Word +12 of an overflow block: the low byte stays the chunk's id (all the game reads), the second byte is owner + 1.
inline uint32_t Stamp(uint32_t chunk, uint32_t owner) { return (((owner + 1u) & 0xFFu) << 8) | (chunk & 0xFFu); }

// The owning heap of a block's word +12, or -1 (not a chunk's block, or a chunk block no retry stamped).
inline int Owner(uint32_t word) {
  if (!IsChunk(word & 0xFFu)) return -1;
  const uint32_t o = (word >> 8) & 0xFFu;
  return o ? int(o) - 1 : -1;
}

// The size of a new chunk for a request of `ask` bytes: kChunkBytes, or the request plus 1 MB of headers / alignment rounded up to
// 64 KB when that is bigger; 0 when it cannot be a guest allocation.
inline uint32_t ChunkBytes(uint32_t ask) {
  uint64_t need = uint64_t(ask) + (1u << 20);
  need = (need + kChunkAlign - 1) / kChunkAlign * kChunkAlign;
  if (need <= kChunkBytes) return kChunkBytes;
  return need > 0x40000000u ? 0 : uint32_t(need);
}

// What the retry does when every overflow heap it has is full: lay a new one; give the game its 0 because no chunk can hold the
// request (it spends nothing); or give the 0 because the 8 slots are used.
enum class Grow { kLay, kTooBig, kSpent };
inline Grow NextStep(uint32_t chunks, uint32_t ask) {
  if (!ChunkBytes(ask)) return Grow::kTooBig;
  return chunks >= kMaxChunks ? Grow::kSpent : Grow::kLay;
}

// A chunk the guest memory refused ends the growth for the session only when it was a standard one: a bigger own-size chunk
// refused says nothing about the next ordinary request.
inline bool RefusalEndsGrowth(uint32_t ask) { return ChunkBytes(ask) == kChunkBytes; }

// Lays heap `id` over [start, start + bytes) exactly as the game's reset does (sub_82C2EA70 +104..+134, sub_82C2E0D0 +A8..+E0: cell
// 0 = {1, 0, 1, 0}, cell 1 = {n, 0, n, 0}) and fills its descriptor as the boot cut does (sub_82C2E2F8 +154..+184, +204..+254, +338).
// The range words go last, so a reader that sees them sees a laid heap. wr(address, word): a guest big-endian word.
template <class Wr>
void LayChunk(Wr&& wr, uint32_t table, uint32_t id, uint32_t start, uint32_t chunk_bytes) {
  const uint32_t bytes = chunk_bytes - kChunkSlack;  // the heap's range; the slack after it holds the end cell's words (kChunkSlack)
  const uint32_t d = Desc(table, id), n = bytes >> 4;
  wr(start + 0, 1u);
  wr(start + 4, 0u);
  wr(start + 8, 1u);
  wr(start + 12, 0u);
  wr(start + 16, n);
  wr(start + 20, 0u);
  wr(start + 24, n);
  wr(start + 28, 0u);
  wr(d + 8, start);
  wr(d + 12, start + bytes);
  wr(d + 16, 0xFFFFFFFFu);
  wr(d + 20, 1u);
  wr(d + 24, 0u);
  wr(d + 28, 0u);
  wr(d + 32, 0u);
  wr(d + 0, start);
  wr(d + 4, start + bytes);
}

// The payload addresses of chunk `id`'s blocks in use whose owner is in [first, last], walking the game's own block chain (every
// header the chain reaches is a live block start). rd(address) -> the guest big-endian word. False when the chain is broken (then
// `out` holds what was found before the break; the caller frees nothing).
template <class Rd>
bool OwnedBlocks(Rd&& rd, uint32_t table, uint32_t id, uint32_t first, uint32_t last, std::vector<uint32_t>* out) {
  const uint32_t d = Desc(table, id);
  const uint32_t start = rd(d), end = rd(d + 4);
  if (!start || end <= start) return true;
  const uint32_t n = (end - start) >> 4;
  uint32_t i = rd(start) & kIndexMask;
  for (uint32_t steps = 0; steps <= n; ++steps) {
    if (i >= n) return true;
    const uint32_t hdr = start + 16u * i;
    const uint32_t next = rd(hdr) & kIndexMask;
    if (next <= i || next > n) return false;
    if (rd(hdr + 8) == 0) {
      const uint32_t w = rd(hdr + 12);
      const int o = Owner(w);
      if ((w & 0xFFu) == id && o >= 0 && uint32_t(o) >= first && uint32_t(o) <= last) out->push_back(hdr + 16);
    }
    i = next;
  }
  return false;
}

}  // namespace wwe2k14::cpu_heap_overflow
