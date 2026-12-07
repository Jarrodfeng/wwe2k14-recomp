// music_slots.hooks.cpp: the strong definitions of music_slots.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of music_slots.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "music_slots.h"

//@ hook_units: mark replaces=1 wrap=0 lines=10
// The /ENEX/LSD list object's load callback (see the top of this file).
REX_HOOK_RAW(sub_82928B08) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82928B08(ctx, base);
  // S110 SEAT-B: the residents' rows go into the lists BEFORE the songs are appended (today's pack held them in the file, so they came first); the note put
  // this after OnListsLoaded, which would list a resident's music row after the songs. src\seats.h LsdAppend.
  wwe2k14::seats::LsdAppend(base, self);
  wwe2k14::music_slots::OnListsLoaded(base, self);
  wwe2k14::tron_slots::OnListsLoaded(base, self);  // S110 TRONSLOT: the filled custom trons in list 0 (MOVIE), src\tron_slots.h
}
