// crowd_skip.hooks.cpp: the strong definitions of crowd_skip.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of crowd_skip.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "crowd_skip.h"

//@ hook_units: mark replaces=1 wrap=0 lines=4
// The getter sub_82512E80 (r3 = the manager, r4 = the group; only caller sub_8276EAA0): notes that someone reads the group's skinned buffer.
REX_HOOK_RAW(sub_82512E80) {
  __imp__sub_82512E80(ctx, base);
}
