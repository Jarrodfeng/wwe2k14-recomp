// wwe2k14 phone launcher - S115 SLOTPHONE (save slots on the phone; DECISIONS 2026-12-07 05:4x "SAVE SLOTS"; note docs\research\s115\
// SLOTPHONE.md). The phone's side of the slots, on the shared core src\launcher\save_slots_core.h (namespace saveslots): what the SAVES
// page, PLAY and every other start on the player's save call. std only (no SDL / ImGui / JNI): tools\tests\save_slots_phone_test.cpp drives
// these same functions on a scratch folder (migration, the game's flags, export -> import, the page's slot actions).
//
//   root = the phone's save folder (UserFolder.java saves: <app>/.local/share/wwe2k14; the launcher's uf_.saves). The slots live in
//   <root>/slots/NN; the game gets --user_data_root=<root>/slots/NN and --wwe2k14_shared_root=<root> (cache, cache_partition,
//   achievements and keybinds.toml stay in <root>, shared by every slot: S115 GAMEROOT).
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "../launcher/logo_slots_setting.h"
#include "../launcher/save_slots_core.h"

namespace mlauncher::slotphone {

namespace fs = std::filesystem;

// ------------------------------------------------------------------------------------------------------------------ the launcher's start
// The migration of the save that is in <root> into slot 1 (saveslots::MigrateIfNeeded: a move checked file by file, resumed after a
// kill, an empty slot 1 when there is no save), unless the player's files are not in place yet: folder state "migrate" = a 0.5.x shared
// folder still to be copied into <root> (FolderMigration.java); the launcher calls this again when that copy ends (kUserFolder). "" =
// ready (or nothing to do yet); else why the slots are not ready, and PLAY refuses (never a game on a half-moved save).
inline std::string Startup(const fs::path& root, const std::string& folder_state) {
  if (root.empty() || folder_state == "migrate") return "";
  std::error_code ec;
  fs::create_directories(root, ec);
  return saveslots::MigrateIfNeeded(root);
}

// ------------------------------------------------------------------------------------------------------------------ a game start
// The flags of a game start on slot `active` (PLAY, the shader precompile, BUILD TRON PREVIEWS: the runs that load the player's save):
// the slot's --user_data_root and the shared --wwe2k14_shared_root (saveslots::GameRootArgs; GameActivity's UserFolder.addGameArgs then
// adds only the caches' and photos' folders), and the slot's own logo slot count in place of the launcher's (saveslots::LogoSlotsOf).
// A flag already in `args` with the same name is replaced (a flag given twice is a CLI11 error that drops every flag after it).
// false = `active` is no slot: nothing added (the caller refuses the start).
inline bool AddSlotArgs(std::vector<std::string>& args, const fs::path& root, int active) {
  const std::vector<std::string> flags = saveslots::GameRootArgs(root, active);
  if (flags.empty()) return false;
  for (const std::string& f : flags) {
    const std::string key = f.substr(0, f.find('=') + 1);
    args.erase(std::remove_if(args.begin(), args.end(), [&](const std::string& a) { return a.rfind(key, 0) == 0; }), args.end());
    args.push_back(f);
  }
  launcher::SetLogoSlotsInArgs(args, saveslots::LogoSlotsOf(root, active));
  return true;
}

// The pack ids a PLAY offers the game (saveslots::MissingDlc's `offered`), as GameArgs passes them: with USE MY DLC on, every READY pack
// of the DLC folder that is not switched off (--wwe2k14_dlc_dir / --wwe2k14_dlc_off); with USE MY SUPERSTARS on and the importer's pack in
// the mods folder, the importer's pack id `stars_pack` (S115 SLOTPHONE review: the `pack N` line of its frame's superstars.txt, the id
// src\superstars.h Load makes the game offer). An id outside 6..31 (no frame built yet: StarsBeforePlay builds it before the game) counts
// every importer id 6..31 as offered (a warning is never raised for a pack the build is about to make).
inline std::vector<int> OfferedPacks(const std::vector<int>& ready, const std::vector<int>& off, bool dlc_on, bool stars_on, int stars_pack = 0) {
  std::vector<int> v;
  if (dlc_on)
    for (int id : ready)
      if (std::find(off.begin(), off.end(), id) == off.end()) v.push_back(id);
  if (stars_on && stars_pack >= 6 && stars_pack < 32) v.push_back(stars_pack);
  else if (stars_on)
    for (int id = 6; id < 32; ++id) v.push_back(id);
  return v;
}

// "DLC pack 2, DLC pack 3" (saveslots::DlcLabel each).
inline std::string PackList(const std::vector<std::string>& ids) {
  std::string s;
  for (const std::string& id : ids) s += (s.empty() ? "" : ", ") + saveslots::DlcLabel(id);
  return s;
}

// PLAY's warning when the active slot's save was written with packs this PLAY does not offer ("" = none missing). The player may go on
// (DECISIONS: warned, never refused): a save whose packs are off can stop at the title screen (docs\systems\dlc.md "Saves", run 2443).
inline std::string MissingDlcText(const std::vector<std::string>& missing) {
  if (missing.empty()) return "";
  return "This save was made with " + PackList(missing) + (missing.size() == 1 ? ", which is" : ", which are") +
         " not on for this game. Turn it on in DLC (or add its files) first: without it the game can stop at the title screen.";
}

// ------------------------------------------------------------------------------------------------------------------ the page's words
// "2 superstars, 1 arena, 3 logos"
inline std::string CountsText(int caws, int arenas, int logos) {
  auto n = [](int v, const char* one, const char* many) { return std::to_string(v) + " " + (v == 1 ? one : many); };
  return n(caws, "superstar", "superstars") + ", " + n(arenas, "arena", "arenas") + ", " + n(logos, "logo", "logos");
}

// One slot's second line on the SAVES page: its counts and when it was last played (DECISIONS: no DLC line; a missing pack is its own
// line, MissingOnSlot).
inline std::string SlotLine(const saveslots::SlotInfo& s) {
  if (!s.exists) return "Empty";
  std::string t = !s.error.empty() ? "The save could not be read" : s.has_save ? CountsText(s.caws, s.arenas, s.logos) : "No save yet (a new game)";
  t += s.last_played.empty() ? ". Never played" : ". Last played " + s.last_played;
  return t;
}

// A slot's missing packs as its red line ("" = none).
inline std::string MissingOnSlot(const std::vector<std::string>& needs, const std::vector<int>& offered) {
  const std::vector<std::string> m = saveslots::MissingDlc(needs, offered);
  return m.empty() ? "" : "Needs " + PackList(m) + ": not on for PLAY";
}

// An import's summary before the player picks the slot (Inspect's answer): one line each.
inline std::vector<std::string> ImportLines(const saveslots::ImportInfo& i, const std::vector<int>& offered) {
  std::vector<std::string> v;
  v.push_back("Name: " + (i.name.empty() ? std::string("(none)") : i.name) + (i.exported.empty() ? "" : "   (exported " + i.exported + ")"));
  v.push_back(CountsText(i.caws, i.arenas, i.logos) + (i.songs ? ", " + std::to_string(i.songs) + (i.songs == 1 ? " song" : " songs") : "") +
              (i.trons ? ", " + std::to_string(i.trons) + (i.trons == 1 ? " tron" : " trons") : ""));
  if (!i.needs_dlc.empty()) {
    std::string d = "DLC it was made with: ";
    bool first = true;
    for (const std::string& id : i.needs_dlc) {
      const bool missing = std::find(offered.begin(), offered.end(), std::atoi(id.c_str())) == offered.end();
      d += (first ? "" : ", ") + saveslots::DlcLabel(id) + (missing ? " (NOT ON THIS PHONE)" : "");
      first = false;
    }
    v.push_back(d);
  }
  return v;
}

// What an import did with the save's songs (shown on the page after it): the clashes, each in a line ("" = nothing to say).
inline std::string SongsNote(const saveslots::ImportResult& r) {
  std::string t;
  if (!r.songs_added.empty()) t = std::to_string(r.songs_added.size()) + (r.songs_added.size() == 1 ? " song" : " songs") + " added to NEW SONGS.";
  if (!r.trons_added.empty())
    t += (t.empty() ? "" : " ") + std::to_string(r.trons_added.size()) + (r.trons_added.size() == 1 ? " tron" : " trons") + " added to your trons.";
  for (const saveslots::SongClash& c : r.clashes) t += (t.empty() ? "" : "\n") + saveslots::ClashWarning(c);  // (S115 SLOTTRONS: the core's text)
  if (!r.music_error.empty()) t += (t.empty() ? "" : "\n") + std::string("Not every song went in: ") + r.music_error;
  if (!r.tron_error.empty()) t += (t.empty() ? "" : "\n") + std::string("Not every tron went in: ") + r.tron_error;
  return t;
}

// ------------------------------------------------------------------------------------------------------------------ export / import
// The export's file name: "wwe2k14_save_<name>_<yyyymmdd_HHMM>.zip" (letters, digits, '-' and '_' kept, the rest '_', 40 at most).
inline std::string ExportFileName(const std::string& slot_name, const std::string& stamp) {
  std::string n;
  for (unsigned char c : slot_name) {
    const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (keep) n += char(c);
    else if (!n.empty() && n.back() != '_') n += '_';
    if (n.size() >= 40) break;
  }
  while (!n.empty() && n.back() == '_') n.pop_back();
  return "wwe2k14_save_" + (n.empty() ? std::string("slot") : n) + "_" + stamp + ".zip";
}
inline std::string StampNow() {
  char b[32] = "";
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  std::strftime(b, sizeof b, "%Y%m%d_%H%M", &tm);
  return b;
}

// EXPORT: slot `index`'s .zip (saveslots::Export) written into `out_dir` (the launcher's own folder; an earlier export left there is
// cleared first), then handed to Android's "save as" (platform::ExportSaves). `zip` = the file written. "" = done.
inline std::string Export(const fs::path& root, int index, const fs::path& mods, const fs::path& out_dir, const std::string& stamp, fs::path& zip) {
  std::error_code ec;
  fs::remove_all(out_dir, ec);
  fs::create_directories(out_dir, ec);
  if (ec) return "could not make " + saveslots::detail::U8(out_dir);
  zip = out_dir / fs::u8path(ExportFileName(saveslots::Info(root, index).name, stamp));
  const std::string e = saveslots::Export(root, index, mods, zip);
  if (!e.empty()) fs::remove(zip, ec), zip.clear();
  return e;
}

// IMPORT into slot `to`: a free slot, or (replace) a used one, which is kept as a backup first (saveslots::Import). The songs go into the
// mods folder's NEW SONGS (`r.songs_added`: the launcher converts them, MUSIC's step; `r.clashes`: SongsNote).
inline std::string Import(const fs::path& root, const fs::path& zip, int to, const fs::path& mods, saveslots::ImportResult& r) {
  return saveslots::Import(root, zip, to, saveslots::SlotExists(root, to), mods, &r);
}

// The first slot with nothing in it (0 = all 10 used): NEW EMPTY SLOT / DUPLICATE / an import's default target.
inline int FirstFree(const fs::path& root) {
  for (int i = 1; i <= saveslots::kMaxSlots; ++i)
    if (!saveslots::SlotExists(root, i)) return i;
  return 0;
}

// ------------------------------------------------------------------------------------------------------------------ off the UI thread
// One slow slot action (inspect / import / export / duplicate) on its own thread. The UI thread starts it with Run, reads nothing of it
// until `done` is true, then reads the fields the work wrote (the release / acquire pair on `done` orders them).
struct Job {
  enum Kind { kInspect, kImport, kExport, kDuplicate } kind = kInspect;
  int slot = 0;                    // the slot it works on (import: the target; export / duplicate: the source)
  int to = 0;                      // duplicate: the new slot
  fs::path zip;                    // inspect / import: the picked zip; export: the zip written
  std::string error;               // "" = done
  saveslots::ImportInfo info;      // inspect
  saveslots::ImportResult result;  // import
  std::atomic<bool> done{false};
};
inline std::shared_ptr<Job> Run(std::shared_ptr<Job> j, std::function<void(Job&)> work) {
  std::thread([j, work] {
    try {
      work(*j);
    } catch (const std::exception& e) {
      j->error = std::string("failed: ") + e.what();
    } catch (...) {
      j->error = "failed";
    }
    j->done.store(true, std::memory_order_release);
  }).detach();
  return j;
}

}  // namespace mlauncher::slotphone
