// S102 bundle 3 (DECISIONS 2026-11-15 08:1x, Jarrod): every renderer lever the Surface measured and KEPT is a player default, PC and phone.
// ONE LINE PER LEVER: add a line to WWE2K14_BUNDLE3_LEVERS when tools\surface\base_flags.txt gets the lever (a KEEP row); tools\bundle3\lint.py
// fails until the two agree (base_flags.txt minus the documented exclusions in that script = this list). A correctness fix that is not a
// measured speed lever goes in WWE2K14_BUNDLE3_FIXES (the lint then wants it in its reasons table). docs\renderer\BUNDLE3.md has the history
// and the per-platform audit.
// Applied in wwe2k14_app.h OnPreSetup, each only while the flag's source is still kDefault (the command line, a +dev APK's dev_flags.txt and the
// Surface bench's explicit flags all win), before anything reads them. Every entry is a PerFrame switch of renderer_adapter\rdr_switches.h
// (read through the table every frame) or a start-time read that happens after OnPreSetup (prelight_compute: the compute pipelines are made at
// renderer start). --wwe2k14_s102_bundle3=false gives v0.3.2's defaults.
#pragma once
#include <string>

#include <rex/cvar.h>


// X("cvar name", "value")
// S115 STREAMSRC: the 34 levers of the command stream's binder (and its one fix, run_end_keep) left this list: the game build has no cvar for any of them (the stream reader that
// declared them is deleted) and nothing it compiles reads them, so Apply() set nothing. Those the frame player still takes stay in tools\surface\base_flags.txt for
// rplay_remote.ps1 -Base (tools\bundle3\lint.py EXCLUDED). crowd_ids_once, scene_strings_once and swap_once stay although the game build does not define them either:
// game units read them through the rdr_sw table (crowd_contrib.cpp Contributor::Emit, live_scene.cpp BuildFrame), kept out of the game build on purpose (lint.py UNDEFINED_OK).
#define WWE2K14_BUNDLE3_LEVERS(X) \
  X("wwe2k14_rdr_card_cut", "true") \
  X("wwe2k14_rdr_low_present_noclear", "true") \
  X("wwe2k14_rdr_crowd_ids_once", "true") \
  X("wwe2k14_rdr_scene_strings_once", "true") \
  X("wwe2k14_rdr_combine_lite", "1") \
  X("wwe2k14_rdr_swap_once", "7") \
  X("wwe2k14_nf_replay_loop", "true") \
  X("wwe2k14_nf_render_dispatch", "true") \
  X("wwe2k14_rdr_skip_blank_plane", "true") \
  X("wwe2k14_rdr_render_lean", "7") \
  X("wwe2k14_rdr_stencil_dead", "true") \
  X("wwe2k14_rdr_member_cut", "true") \
  X("wwe2k14_rdr_record_skip", "7")

// S103 SLV2 (Opus review of lane SLV: the two levers were bundle lines for weeks while the stream-free build defined no such cvar, so the bundle set nothing there, silently): the levers the game build
// itself reads (cvars defined in start_settings.cpp / another unit the game exe compiles, stored once at start). tools\bundle3\lint.py fails a name here that is not a bundle lever or not defined in a
// unit of the game build; Apply() below reports a name from this list that the cvar registry does not know, loudly (g_missing).
#define WWE2K14_BUNDLE3_OFF_LEVERS(X) \
  X("wwe2k14_rdr_combine_lite") \
  X("wwe2k14_rdr_skip_blank_plane") \
  X("wwe2k14_rdr_stencil_dead")

// Correctness fixes shipped with the bundle (not measured speed levers; BUNDLE3.md lists them apart). None since S115 STREAMSRC (run_end_keep was the stream binder's).
#define WWE2K14_BUNDLE3_FIXES(X)

namespace wwe2k14::bundle3 {

// Names Apply() could not set because the cvar registry does not know them AND this build must (the stream build: every lever; the stream-free build: the WWE2K14_BUNDLE3_OFF_LEVERS list), comma
// separated, and how many levers the stream-free build does not have (stream-only: expected). The caller (wwe2k14_app.h) logs the first as an ERROR, so a lever whose cvar is missing is never silent.
inline std::string g_missing;
inline int g_stream_only_absent = 0;

inline bool IsOffLever(const char* name) {
#define WWE2K14_B3_OFF_CMP(n) if (std::string(name) == n) return true;
  WWE2K14_BUNDLE3_OFF_LEVERS(WWE2K14_B3_OFF_CMP)
#undef WWE2K14_B3_OFF_CMP
  return false;
}

// Sets every bundle-3 switch still at its default; returns how many were set (levers + fixes apart). A set that the registry refuses (an unknown name) is not counted (it used to be).
inline void Apply(int& levers, int& fixes) {
  levers = fixes = 0;
  g_missing.clear();
  g_stream_only_absent = 0;
#define WWE2K14_B3_SET(name, value, counter)                                                         \
  if (rex::cvar::GetFlagSource(name) == rex::cvar::Source::kDefault) {                              \
    if (rex::cvar::SetFlagByName(name, value)) {                                                     \
      ++counter;                                                                                     \
    } else if (IsOffLever(name)) {                                                    \
      g_missing += g_missing.empty() ? "" : ",";                                                     \
      g_missing += name;                                                                             \
    } else {                                                                                         \
      ++g_stream_only_absent;                                                                        \
    }                                                                                                \
  }
#define WWE2K14_B3_LEVER(name, value) WWE2K14_B3_SET(name, value, levers)
#define WWE2K14_B3_FIX(name, value) WWE2K14_B3_SET(name, value, fixes)
  WWE2K14_BUNDLE3_LEVERS(WWE2K14_B3_LEVER)
  WWE2K14_BUNDLE3_FIXES(WWE2K14_B3_FIX)
#undef WWE2K14_B3_LEVER
#undef WWE2K14_B3_FIX
#undef WWE2K14_B3_SET
}

}  // namespace wwe2k14::bundle3
