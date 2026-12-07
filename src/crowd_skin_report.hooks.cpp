// crowd_skin_report.hooks.cpp: the strong definitions of crowd_skin_report.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of crowd_skin_report.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "crowd_skin_report.h"

//@ hook_units: mark replaces=1 wrap=0 lines=2
REX_HOOK_RAW(sub_825085F8) { wwe2k14::crowd_skin_report::Run<__imp__sub_825085F8>(ctx, base); }
REX_HOOK_RAW(sub_82508C08) { wwe2k14::crowd_skin_report::Run<__imp__sub_82508C08>(ctx, base); }
