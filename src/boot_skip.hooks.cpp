// boot_skip.hooks.cpp: the strong definitions of boot_skip.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of boot_skip.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "boot_skip.h"

//@ hook_units: mark replaces=1 wrap=0 lines=11
// Draw methods of the legal and warning screens (see the header): skipped while the boot screens are skipped black.
// SKIP-ORIGINAL: the legal / warning screen draw is skipped while the boot screens are skipped black (the comment above)
REX_HOOK_RAW(sub_82803250) {
  if (REXCVAR_GET(wwe2k14_skip_boot_screens) && REXCVAR_GET(wwe2k14_skip_boot_screens_black)) return;
  __imp__sub_82803250(ctx, base);
}
// SKIP-ORIGINAL: the legal / warning screen draw is skipped while the boot screens are skipped black (the comment above)
REX_HOOK_RAW(sub_82802DC8) {
  if (REXCVAR_GET(wwe2k14_skip_boot_screens) && REXCVAR_GET(wwe2k14_skip_boot_screens_black)) return;
  __imp__sub_82802DC8(ctx, base);
}
