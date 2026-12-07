// S102 lane S0-4: the cvar side of rdr_switches.h (the pure table). S115 HUBSPLIT: declarations only; the bodies are in rdr_switches_cvar.cpp, so the
// headers that name NoteWriteCvar (input_script.h, inspector.h) do not carry the switch table into their units. frame_stats.cpp calls
// RefreshFromCvars once per guest frame.
#pragma once
#include <cstdint>
#include <string>

namespace rdr_sw {

// Once per guest frame, on the swap thread. Gated on the registry's change counter: no write since the last frame = no registry read at all.
int RefreshFromCvars(uint64_t frame);
// A route's / the inspector's cvar write: a setting outside the switch table gets its "[switch] frame N" line here.
void NoteWriteCvar(const std::string& name, const std::string& value, uint64_t frame);

}  // namespace rdr_sw
