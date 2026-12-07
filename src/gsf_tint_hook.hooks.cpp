// gsf_tint_hook.hooks.cpp: the strong definitions of gsf_tint_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of gsf_tint_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "gsf_tint_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=17
REX_HOOK_RAW(sub_825B7A38) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_825B7A38(ctx, base);
  const auto word = [base](uint32_t a) {
    uint32_t v = 0;
    std::memcpy(&v, rex::memory::GuestPtr(base, a), 4);
    return uint32_t(_byteswap_ulong(v));
  };
  const uint32_t s = word(0x8392DD88);   // the post settings object S (the method itself writes through it)
  if (!s) return;
  uint32_t node[4];
  for (int i = 0; i < 4; ++i) node[i] = word(s + 208 + 4 * i);
  const uint32_t tb = word(self + 20);
  float t;
  std::memcpy(&t, &tb, 4);
  scene_inputs::gsf::Note(int32_t(word(self + 16)), t, node);   // the component's index and blend: the method itself dereferences this object
}
