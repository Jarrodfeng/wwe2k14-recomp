// msgbox_post_hook.hooks.cpp: the strong definitions of msgbox_post_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of msgbox_post_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "msgbox_post_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=3
// THE reader of a message box's identity for the bus's `msgbox` line (the post's event and caller); the original runs after the note.
// ORIGINAL-IN: OnPost
REX_HOOK_RAW(sub_8291FCA0) { wwe2k14::msgbox_post::OnPost(ctx, base); }
