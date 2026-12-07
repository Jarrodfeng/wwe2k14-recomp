// thumb_defer_off.hooks.cpp: the strong definitions of thumb_defer_off.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of thumb_defer_off.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "thumb_defer_off.h"
#include "../d3d_noring.h"  // hook_units: defines wwe2k14::d3d_noring::TakeRecord (declared only in d3d_layer.h)
#include "../d3d_textures.h"  // hook_units: defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)

//@ hook_units: mark replaces=1 wrap=0 lines=35
// SKIP-ORIGINAL: OnJobEnter defers the thumbnail job until its picture is here (the present runs it later); every other call runs the original
REX_HOOK_RAW(sub_8274FA70) {
  if (wwe2k14::thumb_off::OnJobEnter(ctx, base)) return;
  __imp__sub_8274FA70(ctx, base);
}

// The file writer: an object whose job is still deferred is delivered first, so the thumbnail is saved, not skipped.
REX_HOOK_RAW(sub_8274FC60) {
  using namespace wwe2k14::thumb_off;
  rdr_adapter::ThumbEntry e;
  Mail mail;
  bool have = false, found;
  {
    std::lock_guard lock(g_mu);
    found = TakeEntry(ctx.r3.u32, e, mail, have);
  }
  if (found) {
    wwe2k14::readback_ours::g_counters.thumb_before_write.fetch_add(1, std::memory_order_relaxed);
    Deliver(ctx, base, e, have ? &mail : nullptr, have ? (mail.ok ? "picture" : "no_scene") : "before_write");
  }
  __imp__sub_8274FC60(ctx, base);
}

// The destructor frees obj+84 and the texture without touching +44 / +52: its deferral goes first.
REX_HOOK_RAW(sub_82750580) {
  using namespace wwe2k14::thumb_off;
  {
    std::lock_guard lock(g_mu);
    rdr_adapter::ThumbEntry e;
    Mail mail;
    bool have = false;
    if (TakeEntry(ctx.r3.u32, e, mail, have)) wwe2k14::readback_ours::g_counters.thumb_dropped.fetch_add(1, std::memory_order_relaxed);
  }
  __imp__sub_82750580(ctx, base);
}
