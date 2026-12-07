// half2_hooks.hooks.cpp: the strong definitions of half2_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of half2_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "half2_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=32
REX_EXTERN(__imp__sub_82CBE210);
// The patched vertex-shader copy (see g_vs_inline_ucode): where it went, recorded only while Half 2 is on.
REX_HOOK_RAW(sub_82CBE210) {
  using namespace wwe2k14::half2;
  rex::graphics::CommandProcessor* cp = Cp();
  if (!cp || !cp->half2_full()) {  // (Session 50: the compare mode only)
    __imp__sub_82CBE210(ctx, base);
    return;
  }
  const uint32_t device = ctx.r3.u32, vs = ctx.r5.u32, variant = ctx.r10.u32;
  const uint32_t bytes = Load32(base, vs + Load32(base, vs + 8 * (variant + 112)) + 876) & ~3u;
  const uint32_t before = Load32(base, device + kWritePointerOffset);
  __imp__sub_82CBE210(ctx, base);
  const uint32_t after = Load32(base, device + kWritePointerOffset);
  if (after != before && bytes) g_vs_inline_ucode = after - bytes + 4;
}
// The float constants' sources (FloatSources): recorded only while Half 2 is on; the writers always run.
REX_HOOK_RAW(sub_82CBD7C0) {
  // Session 100 (speed): the constant blocks this flush uploads, for the adapter reader's bank compare (reader.h OnFloatFlush).
  if (auto* cp = wwe2k14::half2::Cp(); cp && cp->half2_full()) {  // (Session 50: the compare mode only)
    wwe2k14::half2::SyncGeneration(cp);
    wwe2k14::half2::RecordShadowFlush(ctx.r4.u64, ctx.r5.u32);
  }
  __imp__sub_82CBD7C0(ctx, base);
}
REX_HOOK_RAW(sub_82CBE368) {
  if (auto* cp = wwe2k14::half2::Cp(); cp && cp->half2_full()) {  // (Session 50: the compare mode only)
    wwe2k14::half2::SyncGeneration(cp);
    wwe2k14::half2::RecordLiterals(base, ctx.r4.u32, ctx.r5.u32);
  }
  __imp__sub_82CBE368(ctx, base);
}

//@ hook_units: after=c2b7df6201fd#9 replaces=0 wrap=0 lines=11
// SKIP-ORIGINAL: the indexed draw: the stream reader takes a D3 marker, owner mode keeps device bookkeeping only, the layered writer replaces the library packets (its fallback runs the original, noted); otherwise AroundWriter runs the original
REX_HOOK_RAW(sub_82CB19E0) {
  // Session 87: the D3D layer's writer (its own state flush into a token, then the original writer for the draw packets;
  // the original untouched when the switch is off or on a counted fallback), inside the half2 wrapper as before.
  if (wwe2k14::d3d_layer::OwnerNullDraw(ctx, base)) return;  // S100 speed: owner mode, the device bookkeeping only (d3d_layer.h)
  if (REXCVAR_GET(wwe2k14_d3d_layer)) {
    wwe2k14::half2::AroundWriter<LayeredWriterNoted>(1, ctx, base);
    return;
  }
  wwe2k14::half2::AroundWriter<__imp__sub_82CB19E0>(1, ctx, base);
}

//@ hook_units: after=fb462ef7f602#1 replaces=0 wrap=0 lines=28
// SKIP-ORIGINAL: BeginVertices: owner mode keeps device bookkeeping only, the layer's Begin takes the draw end to end (no library packets); otherwise AroundWriter runs the original
REX_HOOK_RAW(sub_82CB1520) {
  // Session 87 (F3): the layer's BeginVertices (the draw is then ours end to end: no library packets, no half2 entry).
  if (wwe2k14::d3d_inline::OwnerNullBegin(ctx, base)) return;  // S100 speed: owner mode, the device bookkeeping only
  if (wwe2k14::d3d_inline::Begin(ctx, base)) return;
  wwe2k14::half2::AroundWriter<__imp__sub_82CB1520>(2, ctx, base);
}
// SKIP-ORIGINAL: EndVertices: owner mode keeps device bookkeeping only, the layer's End takes the draw end to end (no library packets); otherwise the original runs
REX_HOOK_RAW(sub_82CB1510) {
  if (wwe2k14::d3d_inline::OwnerNullEnd(ctx, base)) return;  // S100 speed: (before End: both use the open-draw record)
  if (wwe2k14::d3d_inline::End(ctx, base)) return;
  __imp__sub_82CB1510(ctx, base);
}
// The library's clear (0x82CB4B00, db d3d_clear_impl) and resolve core (0x82CAEA30): attributed as kinds 3 / 4 (r3 =
// the device in both, listings).
REX_HOOK_RAW(sub_82CB4B00) {
  wwe2k14::half2::AroundWriter<__imp__sub_82CB4B00>(3, ctx, base);
}
// Session 100: the library's display lookup emitter (the game's gamma table to the GPU's display LUT): the adapter reader keeps a copy for
// the new renderer's present (reader.h OnGammaRamp). Only reads guest memory; then the original as before.
REX_EXTERN(__imp__sub_82CBABB0);
REX_HOOK_RAW(sub_82CBABB0) {
  wwe2k14::frame_tick::OnGammaRamp(ctx.r4.u32, base);  // S103 P6: the table is kept in every build (renderer_game\frame_tick.h)
  __imp__sub_82CBABB0(ctx, base);
}
REX_HOOK_RAW(sub_82CAEA30) {
  wwe2k14::half2::AroundWriter<__imp__sub_82CAEA30>(4, ctx, base);
}

//@ hook_units: after=9d8ede2d0bc5#1 replaces=0 wrap=0 lines=2
REX_EXTERN(__imp__sub_82CB5D80);
REX_HOOK_RAW(sub_82CB5D80) { wwe2k14::half2::AroundBoundary<__imp__sub_82CB5D80>(ctx, base); }

//@ hook_units: after=b2a5459849c6#3 replaces=0 wrap=0 lines=42
REX_HOOK_RAW(sub_82CB37C0) {
  using namespace wwe2k14::half2;
  const uint64_t hook_t0 = wwe2k14::frame_split::NowNs();  // S112 ENDFREEZE: our work at the present, wall, into frame_split.h t_waits.hooks (not the original below: its fence waits are timed on their own)
  // S103 P9 (A1): the frame boundary on every present is frame_tick's alone (the record's EndFrame, one Tick for the render thread). The replay thumbnails: S103 RBC fix, thumb_defer_off.h (a landed scene picture is written and the job run here).
  wwe2k14::frame_tick::StreamFreePresent(base, ctx.r3.u32, ctx.r4.u32);
  if (wwe2k14::readbacks_start::On()) wwe2k14::thumb_off::OnPresent(ctx, base);   // S111 RBSWITCH: the start value
  rex::graphics::CommandProcessor* cp = Cp();
  {
    const uint64_t present_ns = wwe2k14::frame_split::NowNs() - hook_t0;
    wwe2k14::frame_split::t_waits.hooks += present_ns;  // S112 ENDFREEZE: the present's own work (frame_tick and the thumbnails above), timed
    wwe2k14::frame_split::t_waits.hooks_present += present_ns;  // S115 C65STALL: its share, named in the slow-frame line
  }
  if (!cp || !cp->half2_logging()) {
    const uint32_t device = ctx.r3.u32;
    __imp__sub_82CB37C0(ctx, base);
    if (g_no_gpu_set) {  // (step 3) logging switched off while detached: the library back to the ring
      uint8_t* flag = NoGpuByte(base, device);
      *flag = uint8_t(*flag & ~0x02);
      g_no_gpu_set = false;
      if (cp) cp->Half2DetachedSwitch(false, Load32(base, device + kWritePointerOffset) + 4);
    }
    return;
  }
  const uint32_t device = ctx.r3.u32;
  cp->Half2LogCall(5, Load32(base, device + kWritePointerOffset) + 4);
  __imp__sub_82CB37C0(ctx, base);
  cp->Half2LogCallEnd(Load32(base, device + kWritePointerOffset) + 4);
  // Session 51 step 3 (gpu_native_detached 2): at the end of a present, the library's no-GPU mode on or off - device
  // byte 11069 bit 0x02 (HALF2_MAP section 5: run 039; listing 0x82CB5EF0: with it set nothing goes to the ring). The
  // library sets the bit itself on its own path (0x82CB6EA8): only a bit this hook set is cleared again. Bit 0x10 of
  // the same byte is per-frame (set by 0x82CB3300, cleared by the present): left alone.
  uint8_t* flag = NoGpuByte(base, device);
  const bool want = cp->half2_detached_wanted(), on = (*flag & 0x02) != 0;
  if (want && !on) {
    *flag = uint8_t(*flag | 0x02);
    g_no_gpu_set = true;
    cp->Half2DetachedSwitch(true, Load32(base, device + kWritePointerOffset) + 4);
  } else if (!want && on && g_no_gpu_set) {
    *flag = uint8_t(*flag & ~0x02);
    g_no_gpu_set = false;
    cp->Half2DetachedSwitch(false, Load32(base, device + kWritePointerOffset) + 4);
  }
  // The present's own wait for the previous frame, which the no-GPU mode drops (the SDK waits for the command thread).
  cp->Half2DetachedPace();
}
REX_HOOK_RAW(sub_82CB6EA8) { wwe2k14::half2::AroundBoundary<__imp__sub_82CB6EA8>(ctx, base); }
