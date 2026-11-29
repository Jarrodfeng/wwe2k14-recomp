// wwe2k14 - S111 EVENTID: the hook that names a message box on the event bus (src/event_bus_msgbox.h has the why and the keys).
// sub_8291FCA0 = the message manager's post routine (vtable slot 27, +108): r3 = the manager, r4 = the 56-byte event. At its entry (before the
// original runs, so the event is as the caller built it) it notes the event and the guest return address; the original then runs unchanged.
// Bus off: one On() read per post. Included once, from src\kernel_overrides.h.
#pragma once

#include <cstdint>

#include <rex/ppc/context.h>
#include <rex/hook.h>

#include "event_bus.h"  // wwe2k14::events::On, Readable, R32, GuestMem, g_frame_now
#include "event_bus_msgbox.h"

REX_EXTERN(__imp__sub_8291FCA0);  // the message manager's post routine: r3 = the manager, r4 = the event

namespace wwe2k14::msgbox_post {

inline void OnPost(PPCContext& ctx, uint8_t* base) {
  namespace ev = ::wwe2k14::events;
  if (ev::On()) {
    const uint32_t mgr = ctx.r3.u32, event = ctx.r4.u32, lr = uint32_t(ctx.lr);
    if (ev::Readable(mgr) && ev::Readable(event)) {
      ev::GuestMem mem;
      ev::msgbox::NotePost(mem, mgr, event, lr, ev::g_frame_now.load(std::memory_order_relaxed));
    }
  }
  __imp__sub_8291FCA0(ctx, base);
}

}  // namespace wwe2k14::msgbox_post

// THE reader of a message box's identity for the bus's `msgbox` line (the post's event and caller); the original runs after the note.
// ORIGINAL-IN: OnPost
REX_HOOK_RAW(sub_8291FCA0) { wwe2k14::msgbox_post::OnPost(ctx, base); }
