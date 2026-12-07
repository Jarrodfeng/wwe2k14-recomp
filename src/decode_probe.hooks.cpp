// decode_probe.hooks.cpp: the strong definitions of decode_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of decode_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "decode_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=14
// S101 lane17: CData::Copy's BPE output (r3 = block: tag +0, expanded size LE at +12; r4 = destination) is guest memory written by the host
// (native BPE is default on), so it is reported to the reader with its input block as the source: the output keeps the block's FILE owner.
// ORIGINAL-IN: BpeDispatch
REX_HOOK_RAW(sub_82C41918) {
  const uint32_t block = ctx.r3.u32, dst = ctx.r4.u32;
  uint32_t expanded = 0;
  if (block && dst) {
    const uint8_t* b = wwe2k14::decode_probe::GuestPtr(base, block);  // (the file's own rule for a guest address)
    expanded = uint32_t(b[12]) | (uint32_t(b[13]) << 8) | (uint32_t(b[14]) << 16) | (uint32_t(b[15]) << 24);
  }
  BpeDispatch(ctx, base);
  if (expanded && expanded < (64u << 20)) wwe2k14::host_write::NoteDecoded(dst, expanded, block);
}


//@ hook_units: after=da39a3ee5e6b#48 replaces=0 wrap=0 lines=8
// S101 lane17: the zlib block decoder (r3 = destination, r4 = its length, r5 = the stored block, r6 = its length), reported like the BPE one.
// ORIGINAL-IN: ZlibDispatch
REX_HOOK_RAW(sub_82C41738) {
  const uint32_t dst = ctx.r3.u32, dst_len = ctx.r4.u32, src = ctx.r5.u32;
  ZlibDispatch(ctx, base);
  // (r3 = 0: a failed decode, nothing was written)
  if (ctx.r3.u32 != 0 && dst && src && dst_len && dst_len < (64u << 20)) wwe2k14::host_write::NoteDecoded(dst, dst_len, src);
}
