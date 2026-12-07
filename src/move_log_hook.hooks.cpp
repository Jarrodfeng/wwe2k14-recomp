// move_log_hook.hooks.cpp: the strong definitions of move_log_hook.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of move_log_hook.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "move_log_hook.h"

//@ hook_units: mark replaces=1 wrap=0 lines=7
// THE emitter of the bus's `move` line (the motion start's latch), the move log's writer mark, and the offer loop's mark.
// ORIGINAL-IN: OnMotion
REX_HOOK_RAW(sub_823CA4B0) { wwe2k14::move_log::OnMotion(ctx, base); }
// ORIGINAL-IN: OnLog
REX_HOOK_RAW(sub_825A14A8) { wwe2k14::move_log::OnLog(ctx, base); }
// ORIGINAL-IN: OnOffer
REX_HOOK_RAW(sub_826BB6F0) { wwe2k14::move_log::OnOffer(ctx, base); }
