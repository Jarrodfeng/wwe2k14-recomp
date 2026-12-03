// wwe2k14 - S113 ENTPRE (docs\research\s113\ENTPRE.md): an entrance model row of any size is pre-read. The numbers and decisions are in
// src\entrance_preread_core.h. The hook sits on sub_82C35FC0 (a row's directory size) and acts only when it returns to sub_827E48E0's
// compare (entrance_preread::kGateReturn): when the row is bigger than the slot's buffer, the buffer is swapped for one the row's size
// rounded up to whole 2 KB sectors (entrance_preread::SectorBytes: the loader writes whole sectors),
// made the way sub_827E47B0 makes it (its heap, its allocator choice, tag 2) and the old one freed the way sub_827E4C08 frees it; the
// reader's buffer and size words follow (the read sub_827E5528 posts takes both); then the gate's limit register r20 is this slot's buffer
// size, so the game's own compare marks the row. The allocators are called through their public symbols, so a full heap is served from
// the overflow heaps (S113 CPUGROW).
// --wwe2k14_mem_unbound (default on); off: the original only (the game's 5 MB buffers and refusal).
#pragma once

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include "entrance_preread_core.h"
#include "guest_call.h"        // scene_director::Caller: guest calls with every register saved and restored
#include "native_mem_probe.h"  // native_mem_probe::Ld32 / St32 (guest big-endian words)

REXCVAR_DECLARE(bool, wwe2k14_mem_unbound);

REX_EXTERN(__imp__sub_82C35FC0);  // a row's directory size in bytes (r3 = its path), 0 when absent
REX_EXTERN(sub_827D75A0);         // sub_827E47B0's test for putting the third buffer in the common heap
REX_EXTERN(sub_82C2D808);         // the common heap id
REX_EXTERN(sub_82C2D8C0);         // the current thread's heap id
REX_EXTERN(sub_82C2DE28);         // make heap r3 current
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_82C2EA58);         // CYMem free (r3 block, r4 tag)

namespace wwe2k14::entrance_preread {

// After the original, at the gate only: grow slot r29's buffer to the row's size (r3) when it is bigger, then r20 = the slot's buffer.
inline void AtGateLookup(PPCContext& ctx, uint8_t* base, uint32_t return_address) {
  namespace nmp = wwe2k14::native_mem_probe;
  const uint32_t slot = ctx.r29.u32;
  if (!AtGate(return_address, slot)) return;
  const uint32_t row_word = ctx.r27.u32;
  const uint32_t buffer_word = row_word - kBufferBack;
  const uint32_t reader = nmp::Ld32(base, row_word + kReaderAhead);
  if (reader == 0u) return;
  const uint32_t have = nmp::Ld32(base, reader + kReaderSize);
  const uint32_t row = ctx.r3.u32;
  const uint32_t bytes = SectorBytes(row);  // what the loader will write: the row in whole 2 KB sectors
  uint32_t granted = 0u;
  if (NeedsGrow(row, have)) {
    scene_director::Caller call(ctx, base);
    const bool third_in_common = slot == 2u && call(sub_827D75A0, {}) != 0u;
    const uint32_t heap = HeapFor(slot, third_in_common, third_in_common ? call(sub_82C2D808, {}) : kGameHeap);
    const uint32_t previous = call(sub_82C2D8C0, {});
    call(sub_82C2DE28, {heap});
    granted = call(sub_82C2E1E0, {}) != 0u ? call(sub_82C2DCD8, {bytes, kTag, 0u}) : call(sub_82C2F5A8, {UnitsFor(bytes), kTag, 0u});
    call(sub_82C2DE28, {previous});
    if (granted != 0u) {
      const uint32_t old = nmp::Ld32(base, buffer_word);
      if (old != 0u) call(sub_82C2EA58, {old, kTag});
      nmp::St32(base, buffer_word, granted);
      nmp::St32(base, reader + kReaderBuffer, granted);
      nmp::St32(base, reader + kReaderSize, bytes);
      REXLOG_INFO("[wwe2k14][entpre] entrance pre-read slot {}: row of {} bytes, buffer grown from {} to {} (heap {})", slot, row, have,
                  bytes, heap);
    } else {
      REXLOG_WARN("[wwe2k14][entpre] entrance pre-read slot {}: row of {} bytes, no room for its buffer (the game refuses it)", slot, row);
    }
  }
  ctx.r20.u64 = GateSize(have, row, granted);
}

}  // namespace wwe2k14::entrance_preread

// sub_82C35FC0 (r3 = a row's path): the original; then, at sub_827E48E0's gate only, the slot's buffer sized by the row (switch on only).
REX_HOOK_RAW(sub_82C35FC0) {
  const bool grow = REXCVAR_GET(wwe2k14_mem_unbound);
  const uint32_t return_address = uint32_t(ctx.lr);
  __imp__sub_82C35FC0(ctx, base);
  if (grow) wwe2k14::entrance_preread::AtGateLookup(ctx, base, return_address);
}
