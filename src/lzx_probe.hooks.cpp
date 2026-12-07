// lzx_probe.hooks.cpp: the strong definitions of lzx_probe.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of lzx_probe.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "lzx_probe.h"

//@ hook_units: mark replaces=1 wrap=0 lines=8
// ORIGINAL-IN: LzxCallBody
REX_HOOK_RAW(sub_82CA4088) {
  const uint32_t dst = ctx.r4.u32, len_ptr = ctx.r5.u32;
  LzxCallBody(ctx, base);
  if (dst && len_ptr) {
    wwe2k14::host_write::NoteBy(dst, wwe2k14::lzx_probe::Be32(wwe2k14::lzx_probe::GuestPtr(base, len_ptr)), wwe2k14::host_write::Writer::Decompress);  // S101 A1c
  }
}
