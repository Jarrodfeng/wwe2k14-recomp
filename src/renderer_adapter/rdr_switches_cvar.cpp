// rdr_switches_cvar.cpp: the bodies of rdr_switches_cvar.h (S115 HUBSPLIT, moved unchanged): the switch table read through the SDK's cvar registry.
#include "rdr_switches_cvar.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include "rdr_switches.h"

namespace rdr_sw {
namespace {

bool CvarRead(const char* name, std::string& text, bool probe) {
  if (probe && !rex::cvar::GetFlagInfo(name)) return false;  // the lookup only in the first refresh: the table knows which settings exist
  text = rex::cvar::GetFlagByName(name);
  return true;
}
void CvarLog(const char* line) { REXLOG_INFO("{}", line); }

}  // namespace

int RefreshFromCvars(uint64_t frame) { return Refresh(frame, &CvarRead, &CvarLog, rex::cvar::ChangeCount()); }
void NoteWriteCvar(const std::string& name, const std::string& value, uint64_t frame) { NoteWrite(name.c_str(), value.c_str(), frame, &CvarLog); }

}  // namespace rdr_sw
