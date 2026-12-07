// d3d_noring.hooks.cpp: the strong definitions of d3d_noring.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of d3d_noring.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "d3d_noring.h"
#include "d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)
#include "owner_timing.h"  // hook_units: defines wwe2k14::owner_timing::Fence (declared only in d3d_noring.h)

//@ hook_units: mark replaces=1 wrap=1 lines=256
namespace wwe2k14::d3d_noring {
// Ring submit 0x82CB5EF0 (r3 device, r4 an array of {size | flags << 24, address} pairs, r5 the count): with the queue on, the pieces
// go to the queue; nothing is written to the ring, no WPTR (so the library's ring-space wait, reason 1, is never reached).
// SKIP-ORIGINAL: with the queue on (Level >= 1) the pieces go to the queue and nothing is written to the ring (the comment above); owner_timing::Submit answers first in owner mode
REX_HOOK_RAW(sub_82CB5EF0) {
  if (wwe2k14::owner_timing::Submit(ctx, base)) return;
  const uint32_t dev = ctx.r3.u32;
  // (Review A1: at Level >= 1 a kick NEVER reaches the real ring - not from the fallbacks that run an original under t_original_depth, not in
  // the recording modes: queued work is pending and an early fence would free segment memory (Session 51, failure 1). The debug objects
  // make TickTransition leave the mode instead, below.)
  if (Level() < 1 || dl::Ld32(base, dev + kDevDebugObject) || dl::Ld32(base, dev + kDevSubmitCallback)) {
    if (Level() >= 1) Count(kFbDebugObject);
    __imp__sub_82CB5EF0(ctx, base);
    return;
  }
  const uint32_t desc = ctx.r4.u32, count = ctx.r5.u32;
  const bool pfd = count && (dl::Ld32(base, desc) >> 24) == 0x8F;  // r21 of the listing: the first byte 143 = INDIRECT_BUFFER_PFD
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t header = dl::Ld32(base, desc + 8 * i), address = dl::Ld32(base, desc + 8 * i + 4);
    const uint32_t length = header & 0x00FFFFFFu;
    JustPublished& jp = t_just_published;
    if (jp.valid && length == jp.length && address == jp.gpu) {  // the kick's second submit of the piece the fence hook published
      jp.valid = false;
      continue;
    }
    if (length) PushSegment(address, length, pfd ? 1u : 0u);
    Count(kPieceDwords, length);
  }
  if (Deferring()) FlushPending();  // the kick: everything produced since the last one is the ring's segment now
}

// The segment-end fence pair 0x82CB63D0 (r3 device, r4 the write pointer; returns the pointer after what it wrote): a Fence item,
// written by the consumer after every item before it. The library's own bookkeeping is kept as the original keeps it.
// SKIP-ORIGINAL: the segment-end fence becomes a Fence item (the comment above); owner_timing::Fence answers first in owner mode; the original runs below Level 2, in a fallback or while recording
REX_HOOK_RAW(sub_82CB63D0) {
  if (wwe2k14::owner_timing::Fence(ctx, base)) return;
  const uint32_t dev = ctx.r3.u32, ptr = ctx.r4.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev)) {
    __imp__sub_82CB63D0(ctx, base);
    return;
  }
  const uint32_t heap_bits = dl::Ld32(base, dev + kDevHeapBits);
  const uint32_t write_ptr = dl::Ld32(base, dev + kDevWritePtr);
  const uint32_t fence = dl::Ld32(base, dev + kDevFenceNext);
  const uint32_t block = dl::Ld32(base, dev + kDevFenceBlock);
  const uint32_t marker = (heap_bits & 3u) | write_ptr;
  dl::St32(base, dev + 13608, write_ptr);  // (the original's two bookkeeping stores)
  dl::St32(base, dev + 13612, heap_bits);
  const bool flush = (base[dev + kDevByte11072] & 0x80) != 0;
  if (flush) ApplyMiscFlush(base, dev);
  t_just_published = JustPublished{};
  PublishPiece(base, dev, true, &t_just_published);
  const uint32_t f[6] = {fence, marker, GpuForm(block + 4) | 2u, GpuForm(block) | 2u, flush ? 1u : 0u, 0};
  Push(lay::kFence, f, nullptr, 0);
  Count(kPushFence);
  dl::St32(base, dev + kDevFenceNext, fence + 2);  // (the original's last store)
  ctx.r3.u64 = ptr;                                // nothing was written: the pointer is where it was
}

// The interrupt emitter 0x82CB6510 (r3 device, r4 the write pointer, r5 flags, r6 callback, r7 argument; returns the pointer after what
// it wrote). Users: the flip handshake (replaced as a whole below), the scene-timing pair (0x82CB71D0), the tiling hand-off, profiling.
// SKIP-ORIGINAL: the interrupt emitter becomes an item (EmitInterrupt); owner_timing::Interrupt answers first in owner mode; the original runs below Level 2, in a fallback or while recording
REX_HOOK_RAW(sub_82CB6510) {
  if (wwe2k14::owner_timing::Interrupt(ctx, base)) return;
  const uint32_t dev = ctx.r3.u32, ptr = ctx.r4.u32;
  if (t_expect_flip_arg != 0xFFFFFFFFu && ctx.r6.u32 == kFlipScheduler) {  // --wwe2k14_d3d_noring_verify: the original 3300's call
    if (ctx.r7.u32 == t_expect_flip_arg) {
      Count(kVerifyOk);
    } else {
      Count(kVerifyBad);
      REXLOG_ERROR("[d3d][noring] verify: 0x82CB3300 passes {:08X} to the emitter, our transcription computed {:08X}", ctx.r7.u32,
                   t_expect_flip_arg);
    }
    t_expect_flip_arg = 0xFFFFFFFFu;
  }
  if (Level() < 2 || t_original_depth || Recording(base, dev) || !EmitInterrupt(base, dev, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, 0)) {
    const uint32_t before = dl::Ld32(base, dev + kDevWritePtr);
    __imp__sub_82CB6510(ctx, base);
    NoteWriter("fallback: interrupt emitter 0x82CB6510", before, dl::Ld32(base, dev + kDevWritePtr));
    return;
  }
  ctx.r3.u64 = ptr;
}

// The present's flip handshake 0x82CB3300 (r3 device, r4 flag; listing read in Session 87): the pre-arm packets (flip word := 1,
// wait for it), the interrupt emitter with the flip scheduler and the packed interval word, and the wait for the flip word to be
// 0 - the one frame limiter - become ONE FlipHandshake item. The two helper calls (profiling packets only) and the per-frame bit
// stay. This is also where the ring <-> queue hand-over happens (a frame boundary).
// SKIP-ORIGINAL: the flip handshake becomes ONE FlipHandshake item (the comment above); owner_timing::Flip answers first in owner mode; the original runs below Level 2, in a fallback or while recording
REX_HOOK_RAW(sub_82CB3300) {
  if (wwe2k14::owner_timing::Flip(ctx, base)) return;
  const uint32_t dev = ctx.r3.u32, flag = ctx.r4.u32;
  if (!t_original_depth) {
    TickTransition(ctx, base, dev);
    CensusMaybe();
  }
  ctx.r3.u64 = dev;
  ctx.r4.u64 = flag;  // (TickTransition's library calls may have used them)
  // The packed word the original builds (listing 0x82CB33BC-0x82CB3418).
  const uint32_t mode = dl::Ld32(base, dev + kDevFrameRateMode);
  const uint32_t interval = (mode == 0 || mode == 1) ? 1u : mode == 2 ? 2u : mode == 4 ? 3u : 0u;
  const uint32_t packed = (((interval << 8) & 0xFFFFFF00u) | ((dl::Ld32(base, dev + kDevLateThreshold) >> 23) & 0x7Fu)) | flag;
  if (Level() < 2 || t_original_depth || Recording(base, dev)) {
    const int verify = REXCVAR_GET(wwe2k14_d3d_noring_verify);
    if (verify > 0 && !t_original_depth) {
      static std::atomic<int> done{0};
      if (done.fetch_add(1) < verify) t_expect_flip_arg = packed;
    }
    __imp__sub_82CB3300(ctx, base);
    t_expect_flip_arg = 0xFFFFFFFFu;
    return;
  }
  // The pre-arm / post-wait packets are written only when the flag is 0 and device+24584 is 0 (read before and after: unchanged).
  const bool waits = flag == 0 && dl::Ld32(base, dev + kDevNoWaitFlags) == 0;
  ctx.r3.u64 = dev;
  ctx.r4.u64 = 1;
  ctx.lr = 0x82CB331C;
  sub_82CC4338(ctx, base);
  ctx.r3.u64 = dev;
  ctx.r4.u64 = 0;
  ctx.lr = 0x82CB3328;
  sub_82CB7770(ctx, base);
  // (the original kicks here when the write pointer is past the soft end, once before the pre-arm packets and once before the
  // emitter; nothing is written now, one test covers both)
  if (dl::Ld32(base, dev + kDevWritePtr) > dl::Ld32(base, dev + kDevSoftEnd)) {
    ctx.r3.u64 = dev;
    ctx.lr = 0x82CB3354;
    sub_82CB6EA8(ctx, base);
  }
  if (!EmitInterrupt(base, dev, 0, kFlipScheduler, packed, waits ? 3u : 0u)) {
    // Cannot take it (the tiling extents wrapper is on after 0x82CB7770): the original runs whole, its packets are ordinary ones in
    // the segment, and the next typed item publishes them in order (counted by EmitInterrupt; the two helpers just run once more).
    ++t_original_depth;
    const uint32_t before = dl::Ld32(base, dev + kDevWritePtr);
    __imp__sub_82CB3300(ctx, base);
    NoteWriter("fallback: flip handshake 0x82CB3300", before, dl::Ld32(base, dev + kDevWritePtr));
    --t_original_depth;
    return;
  }
  ctx.r3.u64 = dev;
  ctx.r4.u64 = 0;
  ctx.lr = 0x82CB34C8;
  sub_82CC4338(ctx, base);
  base[dev + kDevByte11069] = uint8_t(base[dev + kDevByte11069] | 0x10);
  ctx.r3.u64 = dl::Ld32(base, dev + kDevWritePtr);
}

// The front-buffer address packet of the present, 0x82CB34E0 (r3 device, r4 front buffer, r5 colour-space word; listings 0x82CB34E0 and
// 0x82CB2BD8, read in Session 87). Normally it writes: a type-0 write of D1GRPH_PRIMARY_SURFACE_ADDRESS (0x1844) := the front buffer's GPU
// form; a REG_RMW on D1GRPH_CONTROL (0x1841): AND 0xFFFFF8FF, OR 0x100 when the word is 0x28280136 else 0; and DC_LUTA_CONTROL (0x1930)
// := 3 when the word is 0x28280136 else 0. Nothing in the SDK reads them (they only reach the register file): one Registers item.
// With device+24392 bit 4 or device+24584 > 0 it calls the flip handshake instead (our hook). Front buffer 0 (the gamma path, boot) is
// left to the original.
// SKIP-ORIGINAL: the front-buffer address packet becomes a Registers item, or the flip handshake hook is called instead (the comment above); the original runs for front buffer 0, below Level 2 or while recording
REX_HOOK_RAW(sub_82CB34E0) {
  const uint32_t dev = ctx.r3.u32, front = ctx.r4.u32, word = ctx.r5.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev)) {
    __imp__sub_82CB34E0(ctx, base);
    return;
  }
  if ((dl::Ld32(base, dev + 24392) & 4) || dl::Ld32(base, dev + kDevNoWaitFlags) > 0) {
    ctx.r3.u64 = dev;
    sub_82CB3300(ctx, base);  // (r4 is still the front buffer: the handshake's flag)
    return;
  }
  const uint32_t gpu = GpuForm(front);
  if (!gpu) {
    Count(kFbDisplay);
    ++t_original_depth;
    const uint32_t before = dl::Ld32(base, dev + kDevWritePtr);
    __imp__sub_82CB34E0(ctx, base);
    NoteWriter("fallback: front buffer 0x82CB34E0", before, dl::Ld32(base, dev + kDevWritePtr));
    --t_original_depth;
    return;
  }
  const bool special = word == 0x28280136u;
  const uint32_t q[12] = {lay::kRegsOpWrite, 0x1844, gpu, 0, lay::kRegsOpRmw, 0x1841, 0xFFFFF8FFu, special ? 0x100u : 0u,
                          lay::kRegsOpWrite, 0x1930, special ? 3u : 0u, 0};
  PublishPiece(base, dev);
  const uint32_t f[6] = {3, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, 12);
  Count(kPushRegs);
  ctx.r3.u64 = dl::Ld32(base, dev + kDevWritePtr);
}

// The state-dependent flush 0x82CB21F8 (r3 device; listing read in Session 87): register 0x5C8 := 0x20000, and when device byte 11072 has
// bit 0x40 also 0xE00 := 1 and 0xE40 := 1; then byte 11072 &= 0x3F, byte 11071 &= 0xFC, the misc dirty mask loses its top two bits.
// Called by the present and by the draw writers when they run as fallbacks (F1 carries the same writes inside its own record).
// SKIP-ORIGINAL: the state-dependent flush becomes a Registers item with the same device byte updates (the comment above); the original runs below Level 2, in a fallback or while recording
REX_HOOK_RAW(sub_82CB21F8) {
  const uint32_t dev = ctx.r3.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev)) {
    __imp__sub_82CB21F8(ctx, base);
    return;
  }
  const bool extra = (base[dev + kDevByte11072] & 0x40) != 0;
  const uint32_t q[12] = {lay::kRegsOpWrite, 0x5C8, 0x20000u, 0, lay::kRegsOpWrite, 0xE00, 1, 0, lay::kRegsOpWrite, 0xE40, 1, 0};
  PublishPiece(base, dev);
  const uint32_t f[6] = {extra ? 3u : 1u, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, extra ? 12 : 4);
  Count(kPushRegs);
  base[dev + kDevByte11072] = uint8_t(base[dev + kDevByte11072] & 0x3F);
  base[dev + kDevByte11071] = uint8_t(base[dev + kDevByte11071] & 0xFC);
  dl::St64(base, dev + kDevMiscMask, dl::Ld64(base, dev + kDevMiscMask) & 0x3FFFFFFFFFFFFFFFull);
  ctx.r3.u64 = dl::Ld32(base, dev + kDevWritePtr);
}

// The window scissor setter 0x82CA8CD0 (r3 device, r4 = left, r5 = top, r6 = right, r7 = bottom; db d3d_set_scissor_tiled; listing read in
// Session 87). Called ~160 times a frame in the bench: by the GPR split's tail 0x82CB04D0 (F2 runs it), by the viewport / scissor setter
// 0x82CAB280, the bin-state restore 0x82CAB868 and the clear / resolve cores. It writes its packets straight into the segment. In the
// plain case (device byte 11068 neither the tile-size variant 0x10 nor, with 0x20, a surface change) it is ONE type-0 packet:
// PA_SC_WINDOW_OFFSET (0x2080) := 0, PA_SC_WINDOW_SCISSOR_TL (0x2081) := (top << 16 & 0x3FFF0000) | (left & 0x3FFF), _BR (0x2082) :=
// (bottom << 16 & 0x3FFF0000) | (right & 0x3FFF). That case is a Registers item; the tile variants run the original (noted).
// SKIP-ORIGINAL: the plain window scissor case becomes a Registers item (the comment above); the tile variants and the fallbacks run the original
REX_HOOK_RAW(sub_82CA8CD0) {
  const uint32_t dev = ctx.r3.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev) || !REXCVAR_GET(wwe2k14_d3d_noring_scissor)) {
    __imp__sub_82CA8CD0(ctx, base);
    return;
  }
  const uint32_t left = ctx.r4.u32, top = ctx.r5.u32, right = ctx.r6.u32, bottom = ctx.r7.u32;
  const uint8_t b = base[dev + kDevByte11068];
  // The listing's flag (0x82CA8D08-0x82CA8DA8): 1 = the tile variant. Byte 11068 bit 0x10 -> 1. Else bit 0x20 clear -> 0. Else (0x20 set) -> 1 only
  // if every one of the five bound surfaces (device+12816..12832) equals its saved copy (device+13104..13120) or is unbound (0); one that
  // changed to a non-zero value gives 0. Plain = flag 0. (Review A3: the first version had the 0x20 branch inverted.)
  bool plain;
  if (b & 0x10) {
    plain = false;
  } else if (!(b & 0x20)) {
    plain = true;
  } else {
    bool unchanged_or_unbound = true;
    for (uint32_t k = 0; k < 5; ++k) {
      const uint32_t cur = dl::Ld32(base, dev + 12816 + 4 * k), saved = dl::Ld32(base, dev + 13104 + 4 * k);
      if (cur != saved && cur != 0) unchanged_or_unbound = false;
    }
    plain = !unchanged_or_unbound;
  }
  // (the listing's flag is 1 for the tile variants: plain = flag == 0)
  if (!plain) {
    const uint32_t before = dl::Ld32(base, dev + kDevWritePtr);
    ++t_original_depth;
    __imp__sub_82CA8CD0(ctx, base);
    --t_original_depth;
    NoteWriter("fallback: window scissor tile variant 0x82CA8CD0", before, dl::Ld32(base, dev + kDevWritePtr));
    return;
  }
  const uint32_t tl = ((top << 16) & 0x3FFF0000u) | (left & 0x3FFFu);
  const uint32_t br = ((bottom << 16) & 0x3FFF0000u) | (right & 0x3FFFu);
  const uint32_t q[12] = {lay::kRegsOpWrite, 0x2080, 0, 0, lay::kRegsOpWrite, 0x2081, tl, 0, lay::kRegsOpWrite, 0x2082, br, 0};
  PublishPiece(base, dev);
  const uint32_t f[6] = {3, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, 12);
  Count(kPushRegs);
  ctx.r3.u64 = dl::Ld32(base, dev + kDevWritePtr);
}

}  // namespace wwe2k14::d3d_noring

//@ hook_units: after=da39a3ee5e6b#45 replaces=0 wrap=1 lines=93
namespace wwe2k14::d3d_noring {
// The default bin state + scissor restore 0x82CAB868 (r3 device, r4: 0 = also reset the bin state; db d3d_restore_bin_state_and_scissor;
// listing read in Session 87). The present calls it with 0 once a frame. With 0 it writes four SET_BIN_* packets (mask lo := device+13084,
// select lo := all ones, mask hi := device+13088, select hi := 0), then re-issues the stored scissor through 0x82CA8CD0, calls 0x82CBAEE0 and
// marks every dirty mask. What the SDK does with the bin state: bin_mask_ / bin_select_ (and the drawing side's own pair) are read only by
// PREDICATED packets (ExecutePacket: "(bin_select_ & bin_mask_) != 0", header bit 0; command_processor.cpp) and the tiling log / cpf_bin
// counters. The library sets the predicate bit only inside the tiling extents mode (device+13092 / byte 11068 bit 0; EmitInterrupt and the
// records refuse that mode), so with one tile nothing in the bench reads these values - they are still KEPT exactly (a Registers item,
// ops 3-6, run on both sides like the packets: an answer, not a drop). The rest of the function is the original run with r4 = 1, which
// skips the bin packets and nothing else. Needs the SDK capability gpu_d3d_noring_ops (else the original runs and the packets are strays).
REX_HOOK_RAW(sub_82CAB868) {
  const uint32_t dev = ctx.r3.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev) || ctx.r4.u32 != 0 || !BinOpsOk()) {
    __imp__sub_82CAB868(ctx, base);
    return;
  }
  const uint32_t q[16] = {lay::kRegsOpBinMaskLo, 0, dl::Ld32(base, dev + 13084), 0, lay::kRegsOpBinSelectLo, 0, 0xFFFFFFFFu, 0,
                          lay::kRegsOpBinMaskHi, 0, dl::Ld32(base, dev + 13088), 0, lay::kRegsOpBinSelectHi, 0, 0,           0};
  PublishPiece(base, dev);
  const uint32_t f[6] = {4, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, 16);
  Count(kPushRegs);
  ctx.r4.u64 = 1;
  __imp__sub_82CAB868(ctx, base);
}

// The extents-wrapper decision 0x82CB7770 (r3 device, r4 = 0: decide tiling from the device state and reset the mask; r4 != 0: a predicate
// mask for the wrapper; listing read in Session 87 with the callers 0x82CB3300 (r4 = 0, once a frame), 0x82C22650 (the scene's close:
// three calls, r4 = 0 and the masks) and 0x82CB7C50). BOTH branches end the same way (listing 0x82CB7890-0x82CB78C8): device+13088 := 0,
// +11060 := r4, +11064 := 0, a kick if the write pointer is past the soft end, then ONE packet SET_BIN_MASK_LO := device+13084 (-1 after
// r4 = 0, else r4). That packet is the run-086 stray (value 0xFFFFFFFF: r4 = 0 calls, value 3: the scene close's mask). The state the
// function computes is left to the original; only its last packet is taken back and answered as a Registers item (bin op 3, both sides):
// when the original wrote exactly the two dwords at the old write pointer (no kick, no segment switch) the pointer is put back and the value
// pushed instead; anything else stays as it was (a stray, counted by the census).
REX_HOOK_RAW(sub_82CB7770) {
  const uint32_t dev = ctx.r3.u32;
  if (Level() < 2 || t_original_depth || !BinOpsOk() || dl::Ld32(base, dev + 13600) != 0) {
    __imp__sub_82CB7770(ctx, base);
    return;
  }
  const uint32_t before = dl::Ld32(base, dev + kDevWritePtr);
  __imp__sub_82CB7770(ctx, base);
  const uint32_t after = dl::Ld32(base, dev + kDevWritePtr);
  if (after != before + 8 || dl::Ld32(base, before + 4) != 0xC0006000u) return;  // (a kick moved it, or not the expected packet: left as written)
  const uint32_t value = dl::Ld32(base, before + 8);
  dl::St32(base, dev + kDevWritePtr, before);  // the packet is taken back ...
  PublishPiece(base, dev);                     // ... what precedes it goes first ...
  const uint32_t q[4] = {lay::kRegsOpBinMaskLo, 0, value, 0};
  const uint32_t f[6] = {1, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, 4);                   // ... then the mask, as an item
  Count(kPushRegs);
  ctx.r3.u64 = before;
}

// Session 92 M5b: the kick's coherency handshake 0x82CB61C0 (r3 device, r4 -> out GPU-form block address, r5 -> out dword count; callers
// 0x82CB6EA8 = the kick and 0x82CCA850 = the tiling end, both of which read only the count and skip the submit on 0). On the ordinary path
// (device+12248 qword == 0x00000000FFFFFFFF - the game's "empty range", set at device setup and by 0x82CB5700 - and device+12256 == 0) it
// emits 11 dwords when device byte 11070 bit 0x04 is set (else a count of 0, its own normal path): COHER_SIZE / BASE / STATUS_HOST
// := 0x01000000 + a WAIT_REG_MEM on 0xA31 for bit 0x80000000, which therefore always passes at once (confirmed as the per-frame segment
// piece by M5a's run 14; no guest code reads 0xA31). Dropped: *r5 := 0, nothing allocated or written (the same as the original's
// bit-clear path). Counted in the block (coher_dropped). Every other path runs the original. Review: S92 M5b (the empty-range value).
// SKIP-ORIGINAL: the kick coherency handshake is dropped on the ordinary path (*r5 := 0, nothing emitted: the comment above); every other path runs the original
REX_HOOK_RAW(sub_82CB61C0) {
  const uint32_t dev = ctx.r3.u32, out_count = ctx.r5.u32;
  if (Level() < 3 || t_original_depth || !REXCVAR_GET(wwe2k14_d3d_drop_coher) || Recording(base, dev) ||
      dl::Ld64(base, dev + 12248) != 0x00000000FFFFFFFFull || dl::Ld32(base, dev + 12256) != 0) {
    __imp__sub_82CB61C0(ctx, base);
    return;
  }
  if (base[dev + 11070] & 0x04) g_state.shared.coher_dropped.fetch_add(1, std::memory_order_relaxed);  // (the original would have emitted 11 dwords)
  dl::St32(base, out_count, 0);
}

// 0x82CBAEE0 (r3 device, r4 value; called by 0x82CAB868 and, at boot, 0x82CC0150): device+11044 bits 12-13 := r4 (rlwimi 12,18,19 = the
// mask 0x3000), then register 0x5C8 := 0x20000 and register 0xF01 := the new device+11044. The SDK reads neither register (0x5C8 is the
// coherency-flush marker the other segment-end writes use; 0xF01 is named nowhere in it): plain register images, so the register file is
// exactly what the packets would have left.
// SKIP-ORIGINAL: the two register writes become a Registers item with the same device+11044 update (the comment above); the original runs below Level 2, in a fallback or while recording
REX_HOOK_RAW(sub_82CBAEE0) {
  const uint32_t dev = ctx.r3.u32;
  if (Level() < 2 || t_original_depth || Recording(base, dev)) {
    __imp__sub_82CBAEE0(ctx, base);
    return;
  }
  const uint32_t value = (dl::Ld32(base, dev + 11044) & ~0x3000u) | ((ctx.r4.u32 << 12) & 0x3000u);
  dl::St32(base, dev + 11044, value);
  const uint32_t q[8] = {lay::kRegsOpWrite, 0x5C8, 0x20000u, 0, lay::kRegsOpWrite, 0xF01, value, 0};
  PublishPiece(base, dev);
  const uint32_t f[6] = {2, 0, 0, 0, 0, 0};
  Push(lay::kRegs, f, q, 8);
  Count(kPushRegs);
  ctx.r3.u64 = dl::Ld32(base, dev + kDevWritePtr);
}

}  // namespace wwe2k14::d3d_noring
