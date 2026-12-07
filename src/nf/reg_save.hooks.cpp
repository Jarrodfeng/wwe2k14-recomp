// reg_save.hooks.cpp: the strong definitions of reg_save.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of reg_save.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
#include "reg_save.h"
#endif

//@ hook_units: mark replaces=1 wrap=1 lines=18
#if ((defined(__x86_64__) || defined(_M_X64)) || defined(WWE2K14_NF_ANDROID))
WWE2K14_REG_HOOKS(14)
WWE2K14_REG_HOOKS(15)
WWE2K14_REG_HOOKS(16)
WWE2K14_REG_HOOKS(17)
WWE2K14_REG_HOOKS(18)
WWE2K14_REG_HOOKS(19)
WWE2K14_REG_HOOKS(20)
WWE2K14_REG_HOOKS(21)
WWE2K14_REG_HOOKS(22)
WWE2K14_REG_HOOKS(23)
WWE2K14_REG_HOOKS(24)
WWE2K14_REG_HOOKS(25)
WWE2K14_REG_HOOKS(26)
WWE2K14_REG_HOOKS(27)
WWE2K14_REG_HOOKS(28)
WWE2K14_REG_HOOKS(29)
WWE2K14_REG_HOOKS(30)
WWE2K14_REG_HOOKS(31)
#endif
