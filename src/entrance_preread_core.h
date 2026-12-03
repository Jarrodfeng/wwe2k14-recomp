// wwe2k14 - S113 ENTPRE (docs\research\s113\ENTPRE.md): the entrance pre-read's buffer sized by the row it is about to read. Pure: no
// hook, no cvar, no guest memory (unit test tools\tests\entrance_preread_test.cpp); the hook and the grow are in src\entrance_preread.h.
// The game: sub_827E47B0 gives each of the three pre-read slots a 0x500000-byte buffer (manager + 276 + 4 i) and writes that size into
// the slot's reader (reader = [manager + 312 + 4 i], +56 buffer, +60 size); sub_827E48E0, called right after it, looks each row up with
// sub_82C35FC0 and marks it for the pre-read only when the size is at most the 0x500000 it holds in r20. A bigger row was never loaded.
// Here the slot's buffer becomes the row's size, rounded up to whole 2 KB sectors (the loader, sub_82C37070, writes whole sectors into a
// caller's buffer), and the gate compares with that slot's own buffer: no cap.
#pragma once

#include <cstdint>

namespace wwe2k14::entrance_preread {

// The return address of sub_827E48E0's first sub_82C35FC0 call; the instruction there compares r3 (the size) with r20 (the limit).
inline constexpr uint32_t kGateReturn = 0x827E4A50u;
// The size sub_827E47B0 gives each buffer and records in the reader; sub_827E48E0 loads the same number into r20.
inline constexpr uint32_t kGameSize = 0x500000u;
// At the gate r27 is the slot's row word, manager + 300 + 4 i, and r29 the slot index i.
inline constexpr uint32_t kRowWord = 300u;
inline constexpr uint32_t kBufferBack = 24u;    // the buffer word, manager + 276 + 4 i = r27 - 24
inline constexpr uint32_t kReaderAhead = 12u;   // the reader word, manager + 312 + 4 i = r27 + 12
inline constexpr uint32_t kReaderBuffer = 56u;  // the read's destination
inline constexpr uint32_t kReaderSize = 60u;    // the read's size (sub_827E47B0 records the buffer's capacity there)
inline constexpr uint32_t kSlots = 3u;
inline constexpr uint32_t kGameHeap = 43u;      // sub_827E47B0's heap for every slot but the third's common-heap case
inline constexpr uint32_t kTag = 2u;            // the allocation tag sub_827E47B0 passes and sub_827E4C08 frees with

// True at the gate's lookup only: the one call site the hook acts on, with a slot index the gate's loop can hold.
inline bool AtGate(uint32_t return_address, uint32_t slot) { return return_address == kGateReturn && slot < kSlots; }

// The heap sub_827E47B0 allocates slot `slot` in: 43, the third slot in the common heap when sub_827D75A0 answers non-zero.
inline uint32_t HeapFor(uint32_t slot, bool third_in_common, uint32_t common_heap) {
  return (slot == 2u && third_in_common) ? common_heap : kGameHeap;
}

// The loader reads a request that names its own buffer in whole 2 KB sectors: sub_82C37070 posts ((size units + 7) >> 3) sectors into
// request +96 (sub_82C3D7A8 / sub_82C3D738: bytes = sectors << 11) and never bounds the read by the request's size word. So a buffer must
// hold the row rounded up to 2048 (the stock 0x500000 is a whole number of sectors). 0 = a row no 32-bit size can hold rounded.
inline constexpr uint32_t kSector = 2048u;
inline uint32_t SectorBytes(uint32_t row_bytes) {
  return row_bytes > 0u - kSector ? 0u : (row_bytes + (kSector - 1u)) & ~(kSector - 1u);
}

// The slot needs a bigger buffer when the sectors the loader will write for the row do not fit the buffer it holds.
inline bool NeedsGrow(uint32_t row_bytes, uint32_t have_bytes) { return SectorBytes(row_bytes) > have_bytes; }

// sub_82C2F5A8 counts 16-byte units (a directory size is a multiple of 256; rounded up anyway).
inline uint32_t UnitsFor(uint32_t bytes) { return (bytes + 15u) >> 4; }

// The slot's buffer size after the decision, which is also what the gate compares the row with: the row's sectors when a bigger buffer
// was granted, the buffer it already holds otherwise (a refused grow leaves the game's own refusal).
inline uint32_t GateSize(uint32_t have_bytes, uint32_t row_bytes, uint32_t granted_block) {
  return (NeedsGrow(row_bytes, have_bytes) && granted_block != 0u) ? SectorBytes(row_bytes) : have_bytes;
}

}  // namespace wwe2k14::entrance_preread
