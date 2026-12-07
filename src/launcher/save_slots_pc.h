// wwe2k14 launcher - S115 SLOTPC: the PC launcher's save slots (DECISIONS 2026-12-07 05:4x "SAVE SLOTS"; note docs\research\s115\SLOTPC.md),
// built on the core both launchers share (save_slots_core.h). std only: no Windows API, no ImGui. The SAVES page (app\saves.inc) draws the
// Page model below and calls its actions; launcher_core.h takes every start's save flags from SaveForStart; the unit
// tools\launcher\s115_tests\save_slots_pc_test.cpp drives the same actions on a scratch root (run_save_slots_pc.py, with planted faults).
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "save_slots_core.h"

namespace saveslots::pc {

// Where the slots live: the PC's Save folder setting (Settings -> ADVANCED), else the game's own default folder (Documents\wwe2k14).
inline fs::path RootOf(const fs::path& setting, const fs::path& default_root) { return setting.empty() ? default_root : setting; }

// S115 SLOTPC review: what a move into a slot must never take. "" = MigrateIfNeeded may run on `root`; else why not (App::MigrateSlots
// shows it; the save stays in `root` and every start plays it there, as before slots: S115 SAVEMOVEFAIL):
//   - the mods folder IS the Save folder, or lies inside one of its save items: the mods folder and a save share the names music\ and
//     titles\, and the move would carry the player's mods into slot 1;
//   - a folder with no slot yet that holds save-item names (music\, titles\, superstars\ ...) but no save of the game's (no profile folder,
//     no 545408B2\): not a WWE 2K14 save folder (a Save folder typed by mistake, say D:\ with a music\ folder of the player's own).
// A new or empty folder passes: MigrateIfNeeded gives it its empty slot 1.
inline std::string MigrateRefusal(const fs::path& root, const fs::path& mods) {
  auto parts = [](const fs::path& p) {  // the lower-case components of the path as the disk resolves it (Windows: names in any case)
    std::error_code ec;
    fs::path c = fs::weakly_canonical(p, ec);
    if (ec) c = p.lexically_normal();
    std::vector<std::string> v;
    for (const fs::path& x : c)
      if (!x.empty()) v.push_back(detail::Lower(detail::U8(x)));
    return v;
  };
  if (!mods.empty()) {
    const std::vector<std::string> r = parts(root), m = parts(mods);
    const bool inside = !r.empty() && m.size() >= r.size() && std::equal(r.begin(), r.end(), m.begin());
    const std::string rel = inside && m.size() > r.size() ? m[r.size()] : std::string();
    if (inside && (rel.empty() || IsSaveItem(rel) || rel == detail::Lower(kTitleId)))
      return "your Mods folder (" + detail::U8Native(mods) + ") is " + (rel.empty() ? "the Save folder itself" : "inside the save in the Save folder (" + rel + ")") +
             ": moving the save into a save slot would move your mods with it, so nothing was moved. Pick another Mods folder or Save folder "
             "in Settings -> ADVANCED, then TRY AGAIN";
  }
  std::error_code ec;
  if (fs::exists(SlotsRoot(root), ec)) return "";  // (slots, or a move to resume: MigrateIfNeeded's own rules)
  bool game = false;
  std::string names;
  for (const std::string& n : detail::RootSaveItems(root)) {
    const bool of_game = detail::IsProfileName(n) || n == kTitleId;
    game = game || of_game;
    if (!of_game) names += (names.empty() ? "" : ", ") + n + "\\";
  }
  if (!game && !names.empty())
    return detail::U8Native(root) + " holds " + names + " but no WWE 2K14 save, so it does not look like a save folder and nothing was moved. "
           "Check the Save folder in Settings -> ADVANCED (empty = Documents\\wwe2k14), then TRY AGAIN";
  return "";
}

// What a start of the game that loads the save passes (PLAY, QUICK MATCH, 30 YEARS, the precompile run, Build previews, the performance
// test): GameFlags / HelperPathFlags / DlcFlags take it from here, so every start names the same save.
struct StartSave {
  fs::path root;                   // where the slots live
  int slot = 0;                    // the active slot; 0 = the root holds no slot
  fs::path user_data;              // the save folder the game gets (the slot's folder)
  std::vector<std::string> flags;  // --user_data_root=<slot> --wwe2k14_shared_root=<root>, each value through `quote`
  int logo_slots = 0;              // the run's --wwe2k14_logo_slots (LogoSlotsOf: the slot's own count)
};
// root_setting: the Save folder setting as stored (UTF-8; "" = the default folder). A root with slots starts its active slot
// (GameRootArgs) with the slot's logo slot count. A root with no slot keeps the form from before slots (the setting itself as
// --user_data_root, none for the default; legacy_logo_slots): a test run's own copy of a save (the benchmark's), or the player's root when
// the move into a slot failed and was put back whole (S115 SAVEMOVEFAIL: every start plays the save there, as before slots).
template <class Quote>
inline StartSave SaveForStart(const fs::path& root, const std::string& root_setting, int legacy_logo_slots, Quote quote) {
  StartSave r;
  r.root = root;
  r.slot = Active(root);
  if (r.slot > 0) {
    r.user_data = SlotDir(root, r.slot);
    for (const std::string& a : GameRootArgs(root, r.slot)) {
      const size_t eq = a.find('=');
      r.flags.push_back(a.substr(0, eq + 1) + quote(a.substr(eq + 1)));
    }
    r.logo_slots = LogoSlotsOf(root, r.slot);
  } else {
    r.user_data = root;
    if (!root_setting.empty()) r.flags.push_back(std::string(kUserDataRootFlag) + quote(root_setting));
    r.logo_slots = legacy_logo_slots;
  }
  return r;
}

// The EXPORT dialog's file name: "<slot name> - wwe2k14 save.zip" (characters Windows refuses in a file name become '_').
inline std::string ExportFileName(const std::string& slot_name) {
  std::string n;
  for (unsigned char c : slot_name) n += (c < 32 || std::strchr("<>:\"/\\|?*", c) != nullptr) ? '_' : char(c);
  while (!n.empty() && (n.back() == ' ' || n.back() == '.')) n.pop_back();
  if (n.empty()) n = "save";
  return n + " - wwe2k14 save.zip";
}

// The lowest slot index a new / duplicated / imported slot can take; 0 = all kMaxSlots are in use.
inline int FirstFree(const fs::path& root) {
  for (int i = 1; i <= kMaxSlots; ++i)
    if (detail::CheckFree(root, i).empty()) return i;
  return 0;
}

// One line per song / tron of an import whose number was already used here (ImportResult::clashes; the core's text, both launchers).
inline std::string ClashText(const SongClash& c) { return ClashWarning(c); }

// The SAVES page: the slots, the actions, the busy state of the long ones (export / import / duplicate run on a thread of their own), and
// the import's inspect -> pick a slot -> confirm steps. Every action answers in `message` (`message_bad` for a failure).
class Page {
 public:
  fs::path root;               // where the slots live (App::Reload sets it)
  fs::path mods;               // the mods folder (an export's songs come from <mods>\music\new, an import's go there)
  std::function<void()> wake;  // a long action ended (the PC: WakeUi, the window may be idle)

  std::vector<SlotInfo> slots;  // all kMaxSlots (exists = false for an empty one)
  int active = 0;
  // S115 SAVEMOVEFAIL: a save still in the Save folder itself (its move into a slot failed and was put back whole), and what it holds:
  // the SAVES page offers EXPORT of it (ExportRoot), read only
  bool root_save = false;
  SaveFacts root_facts;
  // S115 SAVEMOVECOPY: the originals a copied move left in the Save folder (saveslots::LeftoverItems: no start uses them, a later start
  // deletes them); the SAVES page says so. Never counted as root_save.
  std::vector<std::string> leftovers;
  std::string message;
  bool message_bad = false;
  int confirm_delete = 0;  // the slot whose DELETE was clicked once: the second click deletes it
  // IMPORT: the zip, what it holds (Inspect), the packs it needs that this PC does not offer, the slot it goes into, and the slot whose
  // replacement was asked once (the second IMPORT on an occupied slot replaces it, after a backup).
  fs::path import_zip;
  ImportInfo import_info;
  std::vector<std::string> import_missing;
  int import_to = 0, confirm_import = 0;
  // The last import that went in: the App converts its songs (songs_added: the launcher's MUSIC step) and lists the clashes. Taken once.
  bool import_done = false;
  ImportResult last_import;

  void Refresh() {
    if (Busy()) return;  // (a long action writes the slots: read them when it is done)
    slots = List(root);
    active = Active(root);
    root_save = !MoveUnfinished(root) && !detail::LiveRootItems(root).empty();
    root_facts = root_save ? ReadSaveFacts(root) : SaveFacts();
    leftovers = LeftoverItems(root);
  }
  bool Busy() const { return job_ && !job_->done.load(); }
  int BusyKind() const { return Busy() ? job_->kind : 0; }
  const SlotInfo* Slot(int i) const {
    for (const SlotInfo& s : slots)
      if (s.index == i) return &s;
    return nullptr;
  }
  std::string NameOf(int i) const {
    if (i == 0) return "your save in the Save folder";  // (S115 SAVEMOVEFAIL: ExportRoot's job)
    const SlotInfo* s = Slot(i);
    return s && s->exists ? s->name : "slot " + std::to_string(i);
  }

  bool SetActive(int i) {
    Disarm();
    if (!Done(saveslots::SetActive(root, i), "PLAY now starts " + NameOf(i) + ".")) return false;
    return Refresh(), true;
  }
  bool Rename(int i, const std::string& name) {
    Disarm();
    const bool ok = Done(saveslots::Rename(root, i, name), "Renamed slot " + std::to_string(i) + ".");
    Refresh();
    return ok;
  }
  // A new empty slot in the lowest free index (the game makes its save there the first time it is played).
  bool NewEmpty() {
    Disarm();
    if (Busy()) return Done("wait for the current action to finish", "");
    const int to = FirstFree(root);
    if (!to) return Done("all " + std::to_string(kMaxSlots) + " slots are in use: delete one first", "");
    const bool ok = Done(saveslots::NewEmpty(root, to, ""), "Made an empty slot " + std::to_string(to) + ": set it active and PLAY to start a new save in it.");
    Refresh();
    return ok;
  }
  // DELETE: the first call arms it (message asks for the second), the second call on the same slot deletes. No slot left -> an empty
  // slot 1 (MigrateIfNeeded's rule: PLAY always has a slot); the active one deleted -> the lowest remaining becomes active.
  bool Delete(int i) {
    if (Busy()) return Done("wait for the current action to finish", "");
    if (confirm_delete != i) {
      Disarm();
      confirm_delete = i;
      message = "Click DELETE again to delete " + NameOf(i) + " for good (its save, logos and the rest).";
      message_bad = false;
      return false;
    }
    confirm_delete = 0;
    const std::string name = NameOf(i);
    if (!Done(saveslots::Delete(root, i), "Deleted " + name + ".")) return Refresh(), false;
    if (Active(root) == 0) {
      if (const std::string e = MigrateIfNeeded(root); !e.empty()) Done(e, "");
    } else {
      saveslots::SetActive(root, Active(root));  // (the deleted one was chosen: the lowest remaining one is, from now on)
    }
    Refresh();
    return true;
  }
  void Disarm() { confirm_delete = 0, confirm_import = 0; }

  // DUPLICATE (to the lowest free slot) and EXPORT run on their own thread; Poll takes their result.
  bool Duplicate(int from) {
    Disarm();
    if (Busy()) return Done("wait for the current action to finish", "");
    const int to = FirstFree(root);
    if (!to) return Done("all " + std::to_string(kMaxSlots) + " slots are in use: delete one first", "");
    auto j = Start(kDuplicate, to, {});
    std::thread([j, r = root, from, to, w = wake] {
      j->error = saveslots::Duplicate(r, from, to);
      Finish(j, w);
    }).detach();
    return true;
  }
  bool Export(int i, const fs::path& zip) {
    Disarm();
    if (Busy()) return Done("wait for the current action to finish", "");
    auto j = Start(kExport, i, zip);
    std::thread([j, r = root, m = mods, i, zip, w = wake] {
      j->error = saveslots::Export(r, i, m, zip);
      Finish(j, w);
    }).detach();
    return true;
  }
  // S115 SAVEMOVEFAIL (the main session's call): EXPORT of the save a failed move left in the Save folder (root_save), read only, on its
  // own thread like a slot's. Refused when the Mods folder is the Save folder or inside a save item (MigrateRefusal's first rule): its
  // music\ and titles\ would go into the zip as the save's. `logo_slots`: the count PLAY runs that save with (the PC's setting).
  bool ExportRoot(const fs::path& zip, int logo_slots) {
    Disarm();
    if (Busy()) return Done("wait for the current action to finish", "");
    if (const std::string e = MigrateRefusal(root, mods); !e.empty()) return Done(e, "");
    auto j = Start(kExport, 0, zip);
    std::thread([j, r = root, m = mods, logo_slots, zip, w = wake] {
      j->error = saveslots::ExportRoot(r, m, logo_slots, zip);
      Finish(j, w);
    }).detach();
    return true;
  }

  // IMPORT, step 1: what the zip holds; `offered` = the DLC pack ids PLAY offers on this PC (the missing ones are listed and marked, never
  // refused). The slot it goes into starts at the lowest free one (0: none free, the player picks one to replace).
  bool Inspect(const fs::path& zip, const std::vector<int>& offered) {
    Disarm();
    import_zip = zip;
    import_info = saveslots::Inspect(zip);
    import_missing = MissingDlc(import_info.needs_dlc, offered);
    import_to = FirstFree(root);
    if (!import_info.error.empty()) return Done("this zip cannot be imported: " + import_info.error, "");
    message.clear(), message_bad = false;
    return true;
  }
  void CancelImport() { import_zip.clear(), import_info = {}, import_missing.clear(), import_to = 0, confirm_import = 0; }
  // Step 2: into import_to. An occupied slot asks first (the first call arms, the second replaces: the old slot goes to slots\backups).
  bool StartImport() {
    if (Busy()) return Done("wait for the current action to finish", "");
    if (import_zip.empty() || !import_info.error.empty()) return Done("pick a save export (.zip) first", "");
    if (import_to < 1 || import_to > kMaxSlots) return Done("pick the slot it goes into", "");
    const bool replace = SlotExists(root, import_to);
    if (replace && confirm_import != import_to) {
      confirm_import = import_to;
      message = "Slot " + std::to_string(import_to) + " holds " + NameOf(import_to) +
                ": press IMPORT again to replace it (it is backed up first, in the slots' backups folder).";
      message_bad = false;
      return false;
    }
    confirm_import = 0;
    auto j = Start(kImport, import_to, import_zip);
    std::thread([j, r = root, m = mods, zip = import_zip, to = import_to, replace, w = wake] {
      j->error = saveslots::Import(r, zip, to, replace, m, &j->result);
      Finish(j, w);
    }).detach();
    return true;
  }

  // Once per frame: a finished long action -> message, the slots read again. true when one just ended.
  bool Poll() {
    if (!job_ || !job_->done.load()) return false;
    const std::shared_ptr<Job> j = std::move(job_);
    job_.reset();
    const std::string to = std::to_string(j->slot);
    if (j->kind == kDuplicate) Done(j->error, "Duplicated into slot " + to + ".");
    if (j->kind == kExport) Done(j->error, "Exported " + NameOf(j->slot) + " to " + detail::U8Native(j->zip) + ".");
    if (j->kind == kImport) {
      std::string ok = "Imported " + (import_info.name.empty() ? std::string("the save") : import_info.name) + " into slot " + to + ".";
      if (!j->result.backup.empty()) ok += " The slot it replaced is kept in " + detail::U8Native(j->result.backup) + ".";
      if (!j->result.music_error.empty()) ok += " Not every song went in: " + j->result.music_error + ".";
      if (!j->result.tron_error.empty()) ok += " Not every tron went in: " + j->result.tron_error + ".";
      if (Done(j->error, ok)) {
        last_import = j->result, import_done = true;
        CancelImport();
      }
    }
    Refresh();
    return true;
  }
  // Tests: until the long action has ended (then Poll).
  void Wait() {
    while (Busy()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    Poll();
  }

  enum Kind { kNone = 0, kExport = 1, kImport = 2, kDuplicate = 3 };

 private:
  struct Job {
    std::atomic<bool> done{false};
    int kind = 0, slot = 0;
    fs::path zip;
    std::string error;
    ImportResult result;
  };
  std::shared_ptr<Job> job_;

  std::shared_ptr<Job> Start(int kind, int slot, const fs::path& zip) {
    job_ = std::make_shared<Job>();
    job_->kind = kind, job_->slot = slot, job_->zip = zip;
    message = kind == kExport ? "Exporting " + NameOf(slot) + "..." : kind == kImport ? "Importing into slot " + std::to_string(slot) + "..." : "Duplicating...";
    message_bad = false;
    return job_;
  }
  static void Finish(const std::shared_ptr<Job>& j, const std::function<void()>& w) {
    j->done = true;
    if (w) w();
  }
  // "" -> ok message; else the error. Returns whether it was ok.
  bool Done(const std::string& error, const std::string& ok) {
    message = error.empty() ? ok : error;
    message_bad = !error.empty();
    return error.empty();
  }
};

}  // namespace saveslots::pc
