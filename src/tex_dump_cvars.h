// S111 TEXDUMP (dev / test only, default off): the cvars of src\renderer_scene\tex_dump.h and the reader it calls once, lazily, when the first texture is bound.
//   --wwe2k14_tex_dump=caa_m_toronB,rin_pos01      once per name, side and picture: <captures>\NNN_pPID\texdump\NAME_ours.png (the image we are handed), NAME_game.png (the paint store's
//                                                   copy of the game's picture), texdump.txt (tex_dump.h says what each holds)
//   --wwe2k14_tex_dump_frame=N                      a name is taken only at a model / set build at or after guest frame N
//   --wwe2k14_tex_dump=*                            S111 TEXFIND: every texture of every model built in the window [frame, --wwe2k14_tex_dump_end=M) (M 0 = no end), at most
//                                                   --wwe2k14_tex_dump_max=N pictures (default 300) and 1.5 GiB of PNG (tex_dump.h says the rest); then `q texfind NEEDLE.png DUMPDIR`
#pragma once
#include <string>

#include <rex/cvar.h>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "renderer_scene/tex_dump.h"

REXCVAR_DECLARE(std::string, wwe2k14_tex_dump);
REXCVAR_DECLARE(uint64_t, wwe2k14_tex_dump_frame);
REXCVAR_DECLARE(uint64_t, wwe2k14_tex_dump_end);
REXCVAR_DECLARE(uint64_t, wwe2k14_tex_dump_max);

namespace wwe2k14::tex_dump {
inline bool ReadCvars(rdr_scene::texdump::Config& c) {
  c.names = rdr_scene::texdump::ParseNames(REXCVAR_GET(wwe2k14_tex_dump));
  if (c.names.empty()) return false;   // off: nothing else is touched (RunCaptureDir is fixed on its first use)
  c.frame = REXCVAR_GET(wwe2k14_tex_dump_frame);
  c.frame_end = REXCVAR_GET(wwe2k14_tex_dump_end);   // S111 TEXFIND: the `*` window's end and picture cap
  c.max_pics = REXCVAR_GET(wwe2k14_tex_dump_max);
  c.dir = RunCaptureDir() / "texdump";
  return !c.names.empty();
}
inline const bool kRegistered = [] {
  rdr_scene::texdump::g_source.store(&ReadCvars);
  rdr_scene::texdump::g_frame.store(&g_guest_frame);
  return true;
}();
}  // namespace wwe2k14::tex_dump
