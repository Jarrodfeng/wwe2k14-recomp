// wwe2k14 - S112 RECSKIP: the render-state recorder's one state that nothing reads is no longer recorded or replayed (docs/research/s112/RECSKIP.md).
// A unit of its own (the blood_keep.cpp pattern); the hook compiles in the stream-free build only, Android too.
//
// The recorder (vtable 0x8206C6D0) records every state change as an op-3 / op-4 record that the render thread replays into the device setter of that
// state. Of the 23 render states and 5 sampler states it records, one reaches nothing: slot 6 (sub_82C22CD0) records render state 360 (row 90 of the
// device's state table 0x8362EFB0), whose setter sub_82CAA778 only sets bit 3 of the device's hierarchical-Z control word +10560 and its dirty bit 0x100.
// That word is never decoded by our renderer (reader/state_decode.inc reads depth, blend, colour control, clip, SC mode, VTE, stencil ref/mask, scissor,
// viewport; not +10560), and the game's own readers of +10560 only copy it into the RB_HIZCONTROL ring register, which the SDK never reads
// (d3d_hiz.h; docs/renderer/GAME_RULES_DRAWS.md D18). The one other reader that tests a bit of the word (the depth/stencil clear value setter) tests
// bit 5, not bit 3. The slot's cache word (recorder +72) decides nothing but the slot's own change test (the recorder's slot 37, sub_82C2C358, only
// copies it between recorders). So the slot is replaced by a return: no cache store, no record, no replay, no device store, no dirty bit. Without
// that dirty bit the next draw no longer meets the device +40 pre-pass selector for it, so it takes d3d_layer.h OwnerNullDraw instead of the library
// writer, whose packets owner mode never draws. r3 stays the recorder (the original's own unchanged-value return); the observed caller
// (sub_82BB7708, from the plane shadow pass sub_827EE190) and its callers read no result.
// Not in the stream build: that build is the reference that runs the game's recorder as it is.
#include <rex/hook.h>
#include <rex/ppc/context.h>

#include "keep_stream.h"

#if !WWE2K14_STREAM()

// SKIP-ORIGINAL: render state 360 (the HiZ control word's bit 3) is read by nothing that draws; its record and replay are dropped (RECSKIP)
REX_HOOK_RAW(sub_82C22CD0) {
  (void)ctx;
  (void)base;
}

#endif  // !WWE2K14_STREAM()
