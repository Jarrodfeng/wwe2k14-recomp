// S112 PLATEEVID (dev / test only, default off): the switch of src\renderer_scene\prop_draw_census.h and the reader it calls once, lazily, at the first event-prop call.
//   --wwe2k14_prop_census=true     the [scene][prop_draw] line of each event-prop draw (first draw of each prop / entry / mesh / pass and on change); off = one atomic load, no work
// Its own switch, not --wwe2k14_tex_dump: the census lines are wanted without writing pictures, and the dump's list names textures, not a census.
#pragma once
#include <rex/cvar.h>

#include "renderer_scene/prop_draw_census.h"

REXCVAR_DECLARE(bool, wwe2k14_prop_census);

namespace wwe2k14::prop_census {
inline bool ReadCvar() { return REXCVAR_GET(wwe2k14_prop_census); }
inline const bool kRegistered = [] {
  rdr_scene::prop_census::g_source.store(&ReadCvar);
  return true;
}();
}  // namespace wwe2k14::prop_census
