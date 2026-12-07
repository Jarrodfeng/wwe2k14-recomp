// wwe2k14 - S115 SLOTDIRECT (save slots, the game side; note docs\research\s115\SLOTDIRECT.md). The launchers start the game on one save
// slot with --user_data_root=<root>\slots\NN and --wwe2k14_shared_root=<root> (src\launcher\save_slots_core.h GameRootArgs). A game started
// WITHOUT them (wwe2k14.exe by hand with --wwe2k14_direct_handoff=false, a release started directly that reads the launcher's settings file,
// a dev build on the SDK's default user folder) used <root> itself as its save folder: once the launcher had moved the save into slot 1 the
// game found no save there and started a new empty one, and the player thought the save was gone.
//
// Now the game picks the slot itself when the folder it was given holds save slots and no --wwe2k14_shared_root was given: the save folder
// becomes the launcher's active slot (the same choice as PLAY: saveslots::Active, the slot slots.json names while it exists, else the lowest
// existing one), the shared root becomes the folder it was given, and the logo slot count becomes the slot's own (slot.json "logo_slots",
// as saveslots::LogoSlotsOf; the game floors it at the logo file on disk itself, src\logo_slots.h Count) unless --wwe2k14_logo_slots was
// given. It never starts on a half-moved save: while slots\migrating.json is there (the launcher's move did not finish) or when no slot is
// there, it says so and stops (the launcher finishes the move or makes a slot: one owner of every move, saveslots::MigrateIfNeeded).
// Explicit flags win: any --wwe2k14_shared_root = the folders exactly as given. A folder without slots (our test runs' frozen mirrors) =
// exactly as before.
//
// The layout's source of truth is src\launcher\save_slots_core.h; the game has no JSON library (src\gfx_settings.h), so it reads the two
// numbers it needs with gfxs::GetInt. tools\tests\save_slot_start_test.cpp builds the folders with the core and checks this header
// against it (the names, the slot, the count, the refusals).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#include <rex/cvar.h>

#include "gfx_settings.h"  // gfxs::ReadFile / GetInt: the game's own reading of the launchers' JSON

REXCVAR_DECLARE(std::string, wwe2k14_shared_root);
REXCVAR_DECLARE(std::string, wwe2k14_input_script);  // (review) Unattended: the runs nobody watches
REXCVAR_DECLARE(std::string, wwe2k14_live);
REXCVAR_DECLARE(std::string, wwe2k14_equiv);
REXCVAR_DECLARE(std::string, wwe2k14_bink_selftest);

namespace wwe2k14::save_slot_start {

namespace fs = std::filesystem;

// The layout (save_slots_core.h kMaxSlots, kSlotsDir, kStateFile, kJournal, kSlotFile, SlotDir, SlotExists; launcher\logo_slots_setting.h).
inline constexpr int kMaxSlots = 10;
inline constexpr const char* kSlotsDir = "slots";
inline constexpr const char* kStateFile = "slots.json";   // {"active": N}
inline constexpr const char* kJournal = "migrating.json"; // only while the old save is being moved into a slot
inline constexpr const char* kSlotFile = "slot.json";     // a slot exists when its slot.json does; "logo_slots" its logo slot count
inline constexpr int kLogoSlots = 20, kLogoSlotsMax = 100;

inline int g_plant = 0;  // planted twins for tools\tests\save_slot_start_test.cpp ONLY (0 = off): 1 the journal ignored, 2 slots.json ignored

inline fs::path SlotDir(const fs::path& root, int index) {
  char b[8];
  std::snprintf(b, sizeof b, "%02d", index);
  return root / kSlotsDir / b;
}
inline bool SlotExists(const fs::path& root, int index) {
  std::error_code ec;
  return index >= 1 && index <= kMaxSlots && fs::is_regular_file(SlotDir(root, index) / kSlotFile, ec);
}

enum class Kind { kAsGiven, kSlot, kRefuse };
struct Start {
  Kind kind = Kind::kAsGiven;
  int slot = 0;          // kSlot: 1..kMaxSlots
  fs::path user, shared;  // kSlot: the save folder and the shared root
  int logo_slots = 0;    // kSlot: 20 or 100
  std::string why;       // kRefuse: what the player reads (UTF-8)
};

// What a start on save folder `root` does. Pure apart from reading the folder.
inline Start Decide(const fs::path& root, bool shared_given) {
  Start s;
  if (shared_given || root.empty()) return s;
  const fs::path sr = root / kSlotsDir;
  std::error_code ec;
  const bool journal = g_plant != 1 && fs::exists(sr / kJournal, ec);
  const bool state = fs::is_regular_file(sr / kStateFile, ec);
  int lowest = 0;
  for (int i = 1; i <= kMaxSlots && !lowest; ++i)
    if (SlotExists(root, i)) lowest = i;
  if (!journal && !state && !lowest) return s;  // no save slots here: the folder as given
  const std::u8string where = root.u8string();
  const std::string folder(where.begin(), where.end());
  if (journal) {
    s.kind = Kind::kRefuse;
    s.why = "WWE 2K14 did not start: your save is being moved into a save slot and the move has not finished.\n\n"
            "Open wwe2k14_launcher.exe: it finishes the move (nothing is lost). Then press PLAY GAME there.\n\nSave folder: " + folder;
    return s;
  }
  int active = 0;
  if (int a = 0; g_plant != 2 && state && gfxs::GetInt(gfxs::ReadFile(sr / kStateFile), "active", a) && SlotExists(root, a)) active = a;
  if (!active) active = lowest;
  if (!active) {
    s.kind = Kind::kRefuse;
    s.why = "WWE 2K14 did not start: the save folder holds save slots, but none of them is there.\n\n"
            "Open wwe2k14_launcher.exe and pick or make a save slot, then press PLAY GAME there.\n\nSave folder: " + folder;
    return s;
  }
  s.kind = Kind::kSlot;
  s.slot = active;
  s.user = SlotDir(root, active);
  s.shared = root;
  int v = kLogoSlotsMax;
  gfxs::GetInt(gfxs::ReadFile(s.user / kSlotFile), "logo_slots", v);
  s.logo_slots = v == kLogoSlotsMax ? kLogoSlotsMax : kLogoSlots;
  return s;
}

// The slot this run chose (0 = none: the folders as given). OnPostSetup logs it.
inline int g_chosen = 0;

// A run nobody watches: an input script or the live channel (the harness test of app_dialogs.cpp and session_log; run_list and the Surface
// bench always pass a script, the phone's run.ps1 with a route), or the headless --wwe2k14_equiv / --wwe2k14_bink_selftest. A box there would hang the run.
inline bool Unattended() {
  return !REXCVAR_GET(wwe2k14_input_script).empty() || !REXCVAR_GET(wwe2k14_live).empty() || !REXCVAR_GET(wwe2k14_equiv).empty() ||
         !REXCVAR_GET(wwe2k14_bink_selftest).empty();
}

// Says why and stops (exit code 1: the launchers' "the game reported an error itself", as direct_start.h). Logging is not up yet: the reason
// goes to stderr always, and into a box only for a player (`box`; an unattended run never waits on a click).
[[noreturn]] inline void Refuse(const std::string& why, bool box) {
  std::fprintf(stderr, "[wwe2k14] %s\n", why.c_str());
  std::fflush(stderr);
#if defined(_WIN32)
  if (box) {
    const std::wstring text = fs::path(std::u8string(why.begin(), why.end())).wstring();
    MessageBoxW(nullptr, text.c_str(), L"WWE 2K14", MB_ICONERROR | MB_OK);
  }
  ExitProcess(1);
#else
  (void)box;
  std::_Exit(1);
#endif
}

// Wwe2k14App::OnConfigurePaths, once the save folder is final (after the game-files search and direct_start::Configure) and before
// shared_root::MoveCache and every reader of the shared root or the save folder.
inline Start Apply(fs::path& user_data_root) {
  const Start s = Decide(user_data_root, !REXCVAR_GET(wwe2k14_shared_root).empty());
  if (s.kind == Kind::kRefuse) Refuse(s.why, !Unattended());
  if (s.kind != Kind::kSlot) return s;
  user_data_root = s.user;
  const std::u8string shared = s.shared.u8string();
  rex::cvar::SetFlagByName("wwe2k14_shared_root", std::string(shared.begin(), shared.end()));
  if (rex::cvar::GetFlagSource("wwe2k14_logo_slots") == rex::cvar::Source::kDefault)
    rex::cvar::SetFlagByName("wwe2k14_logo_slots", std::to_string(s.logo_slots));
  g_chosen = s.slot;
  return s;
}

}  // namespace wwe2k14::save_slot_start
