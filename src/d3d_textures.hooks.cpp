// d3d_textures.hooks.cpp: the strong definitions of d3d_textures.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of d3d_textures.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "d3d_textures.h"

//@ hook_units: mark replaces=1 wrap=1 lines=76
namespace wwe2k14::d3d_tex {
// ------------------------------------------------------------------------------------------------------------------------------
// The hooks
// ------------------------------------------------------------------------------------------------------------------------------
// 0x82CA87C0 create texture (r3 width, r4 height, r5 depth / array, r6 levels, r7 allocation flag, r8 format word, r9 0, r10 type code;
// returns the object in r3 or 0; map H 1.1): the original runs, the object is registered at its return.
REX_HOOK_RAW(sub_82CA87C0) {
  if (!Mode()) {
    __imp__sub_82CA87C0(ctx, base);
    return;
  }
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t args[8] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
  __imp__sub_82CA87C0(ctx, base);
  OnCreate(base, ctx.r3.u32, lr, args);
}

// 0x82CAD760 destroy resource (r3 = the resource; every kind goes through it, only registered textures are acted on): the id is retired
// before the library waits for the GPU and frees the blocks.
REX_HOOK_RAW(sub_82CAD760) {
  if (Mode()) OnDestroy(base, ctx.r3.u32);
  __imp__sub_82CAD760(ctx, base);
}

// 0x82CA7EB8 the library's texture lock (Session 100; reached by branch from LockRect 0x82CA8628 and the surface lock 0x82CA8AB0): r3 the
// texture, r5 face / slice, r6 level. Owner mode: a picture our renderer made is read back into memory before the CPU reads it.
REX_HOOK_RAW(sub_82CA7EB8) {
  wwe2k14::readback_ours::OnLock(ctx, base);  // S103 RBC: the site table; R1 / R2 get our presented picture, the rest are counted
  __imp__sub_82CA7EB8(ctx, base);
}

// 0x82CA6BE0 the unlock flush (r3 = the object; tail-called by the engine wrapper's unmap 0x82BD47F0): the engine says the object's
// memory was written. Trace: which objects, when relative to the first bind. Cut: a Changed item for a defined object.
REX_HOOK_RAW(sub_82CA6BE0) {
  rdr_scene::live::guest_tex_dirty::NoteFlush(ctx.r3.u32);   // S105 A5c: both builds, before any mode return; a table probe for an unwatched object (the CAW composer copies 0x822F838C / the match composer 0x822F85DC flush here)
  const int mode = Mode();
  if (!mode) {
    __imp__sub_82CA6BE0(ctx, base);
    return;
  }
  const uint32_t addr = ctx.r3.u32;
  const uint32_t lr = uint32_t(ctx.lr);
  Counters& c = g_reg.c;
  c.flushes.fetch_add(1, std::memory_order_relaxed);
  if (t_via_unmap) c.flush_via_unmap.fetch_add(1, std::memory_order_relaxed);
  if (t_loader_depth) c.flush_in_loader.fetch_add(1, std::memory_order_relaxed);
  Obj o;
  const bool reg = FindLive(addr, o);
  if (reg) {
    c.flush_registered.fetch_add(1, std::memory_order_relaxed);
    c.flush_by_kind[o.kind].fetch_add(1, std::memory_order_relaxed);
    (o.bound_ever ? c.flush_after_bind : c.flush_before_bind).fetch_add(1, std::memory_order_relaxed);
    if (mode == 1 && LogRoom()) {
      REXLOG_INFO("[d3d][tex] flush obj={:08X} id={} creator={} kind={} lr={:08X} via_unmap={} in_loader={} bound_ever={}", addr, o.id, o.creator,
                  kKindNames[o.kind], lr, t_via_unmap, t_loader_depth != 0, o.bound_ever);
    }
  }
  __imp__sub_82CA6BE0(ctx, base);
  if (reg && o.defined_sent && Sending()) {
    const std::vector<uint32_t> q = {kOpChanged, o.id, 0, 0};
    PushOps(base, 0, false, q);
    c.changed_pushed.fetch_add(1, std::memory_order_relaxed);
  }
}

// 0x82BD47F0 the engine wrapper's unmap (vtable +72): marks the flush above as coming through it.
REX_HOOK_RAW(sub_82BD47F0) {
  if (!Mode()) {
    __imp__sub_82BD47F0(ctx, base);
    return;
  }
  const bool prev = t_via_unmap;
  t_via_unmap = true;
  __imp__sub_82BD47F0(ctx, base);
  t_via_unmap = prev;
}

}  // namespace wwe2k14::d3d_tex

//@ hook_units: after=da39a3ee5e6b#31 replaces=0 wrap=1 lines=33
namespace wwe2k14::d3d_tex {
// 0x827FB540 the video display set's plane flush (once a frame on the display set; texset_flush_planes): counted; with the cut, the planes of
// the flush are marked changed (above).
REX_HOOK_RAW(sub_827FB540) {
  wwe2k14::q2d_tap::OnFlush(ctx.r3.u32);   // S103 I1: the 2D record's flush stamp (default off: one relaxed load)
  if (Mode()) g_reg.c.plane_flushes.fetch_add(1, std::memory_order_relaxed);
  const uint32_t set = ctx.r3.u32;
  wwe2k14::movie_planes_tap::OnFlush(set);  // S103 P4: the movie planes copied from guest memory for MovieOurs (armed always, movie_planes_tap Active())
  wwe2k14::scene_screens::OnDisplayFlush(base, set);  // S103 M: copy the display frame for the stage screens (mode != 0 and a bound channel only)
  __imp__sub_827FB540(ctx, base);
  if (Sending()) PlaneFlushChanged(base, set);
}

// 0x82CCCF30 the D3DX-style create from file image (called by the wrapper slot 0 through 0x82CCD708 / 82CCD778 / 82CCD7F0): the
// textures created inside it are the file-loaded statics; the trace logs the caller and what the call made / flushed.
REX_HOOK_RAW(sub_82CCCF30) {
  if (!Mode()) {
    __imp__sub_82CCCF30(ctx, base);
    return;
  }
  const uint32_t lr = uint32_t(ctx.lr);
  ++t_loader_depth;
  t_loader_lr = lr;
  const uint64_t created_before = t_loader_created;
  g_reg.c.loader_calls.fetch_add(1, std::memory_order_relaxed);
  __imp__sub_82CCCF30(ctx, base);
  --t_loader_depth;
  const uint64_t made = t_loader_created - created_before;
  g_reg.c.loader_objects.fetch_add(made, std::memory_order_relaxed);
  if (Mode() == 1 && LogRoom()) {
    REXLOG_INFO("[d3d][tex] loader 0x82CCCF30 called from {:08X}: made {} texture object(s), result {:08X}", lr, made, ctx.r3.u32);
  }
}

}  // namespace wwe2k14::d3d_tex
