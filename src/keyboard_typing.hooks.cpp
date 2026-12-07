// keyboard_typing.hooks.cpp: the strong definitions of keyboard_typing.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of keyboard_typing.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "keyboard_typing.h"

//@ hook_units: mark replaces=1 wrap=0 lines=21
REX_EXTERN(__imp__sub_8292F3B8);
REX_EXTERN(sub_82933758);  // the keyboard's "cursor moved": model cursor = widget row / column (K+3456 / K+3457)
// The keyboard grid widget's per-frame update (see the header): our step runs first, so a cursor we set is the one
// its input sees.
REX_HOOK_RAW(sub_8292F3B8) {
  if (REXCVAR_GET(wwe2k14_keyboard_typing)) {
    const uint32_t self = ctx.r3.u32;
    uint8_t* const w = self ? REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(self) : nullptr;
    if (w && rex::memory::load_and_swap<uint32_t>(w) == wwe2k14::typing::kKeyboardVtable &&
        rex::memory::load_and_swap<uint32_t>(w + wwe2k14::typing::kShownOffset) != 0) {  // on screen (Session 57)
      wwe2k14::typing::OnWidgetFrame(self, [&] {
        const PPCContext saved = ctx;
        ctx.lr = 0;
        ctx.r3.u64 = self;
        sub_82933758(ctx, base);
        ctx = saved;
      });
    }
  }
  __imp__sub_8292F3B8(ctx, base);
}
