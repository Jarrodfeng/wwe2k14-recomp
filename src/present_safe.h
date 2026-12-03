// S114 MALIDIAG (docs\research\s114\MALIDIAG.md): the boot picture check's band-aid, next-launch half. When a run's check found the present black on this
// phone (src\renderer_host\boot_probe.h), it wrote rdr::present_probe::kFlagFile in the phone's files folder (the game's working folder on Android). Every later
// start applies the conservative present here, in OnPreSetup before anything reads a renderer switch (and before bundle 3, which only sets switches still at
// their default): wwe2k14_rdr_dynamic_state=0 (every draw state baked: the device is made once, so this half cannot switch live) and
// wwe2k14_rdr_low_present_noclear=false (the cleared present). A switch set elsewhere (the command line, a +dev APK's dev_flags.txt) keeps its value.
// The flag's lifetime: a picture never clears it (with the safe present on, a picture is most likely the safe present's doing); a flag whose "gen N" line is
// not present_probe.h kFlagGen is removed here and this start runs as an unflagged one (its check may switch again).
// BAND-AID: it stays only until the check's line names the driver-specific cause. Deleting the file undoes it (the launcher's CHECK THIS PHONE says so).
// Android only: elsewhere there is no flag (FlagPath() is empty) and nothing here runs.
#pragma once
#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>

#include "renderer/present_probe.h"

namespace wwe2k14::present_safe {

inline bool g_active = false;   // this run started with the flag (the host's check then never switches again)

inline const char* FlagPath() {
#if defined(__ANDROID__)
  return rdr::present_probe::kFlagFile;   // relative: the working folder is the app's files folder (android_dev_flags.h reads dev_flags.txt the same way)
#else
  return "";
#endif
}

inline void ApplyAtStart() {
  const char* path = FlagPath();
  if (!*path) return;
  std::FILE* fp = std::fopen(path, "rb");
  if (!fp) return;
  std::string text;
  char buf[1024];
  for (size_t n; text.size() < 16384 && (n = std::fread(buf, 1, sizeof buf, fp)) > 0;) text.append(buf, n);
  std::fclose(fp);
  const std::string first = text.substr(0, text.find('\n'));
  if (const int gen = rdr::present_probe::FlagGen(text); gen != rdr::present_probe::kFlagGen) {
    const bool removed = std::remove(path) == 0;
    REXLOG_INFO("[wwe2k14][present-safe] a flag of generation {} (this build: {}) {}: this start checks the present again ({})", gen, rdr::present_probe::kFlagGen,
                removed ? "removed" : "could NOT be removed", first);
    return;
  }
  g_active = true;
  int set = 0, kept = 0;
  for (const auto& [name, value] : {std::pair<const char*, const char*>{"wwe2k14_rdr_dynamic_state", "0"}, {"wwe2k14_rdr_low_present_noclear", "false"}}) {
    if (rex::cvar::GetFlagSource(name) != rex::cvar::Source::kDefault) {
      ++kept;
      REXLOG_INFO("[wwe2k14][present-safe] {} kept ('{}', set elsewhere)", name, rex::cvar::GetFlagByName(name));
      continue;
    }
    if (rex::cvar::SetFlagByName(name, value)) ++set;
  }
  REXLOG_INFO("[wwe2k14][present-safe] BAND-AID on: a boot picture check found this phone's present black ({}); {} switch(es) set (wwe2k14_rdr_dynamic_state=0, wwe2k14_rdr_low_present_noclear=false), {} kept",
              first, set, kept);
}

}  // namespace wwe2k14::present_safe
