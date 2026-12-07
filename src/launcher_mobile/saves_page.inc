  // ================================================================ S115 SLOTPHONE: the save slots on the phone (DECISIONS 2026-12-07 05:4x
  // "SAVE SLOTS"; docs\research\s115\SLOTPHONE.md). Included inside class App (mobile_main.cpp), after launcher_revisit.inc. The rules are
  // save_slots_phone.h (std only, host-tested) on the shared core src\launcher\save_slots_core.h; this is the SAVES page, the slot every
  // start on the player's save uses (SaveDir, PLAY's flags, the DLC card), and the slow slot jobs (off the UI thread).
  // The slots live in the save folder UserFolder.java names (uf_.saves): <saves>/slots/NN is a slot's save folder (the game's
  // --user_data_root, SaveDir), <saves> itself the shared folder (cache, achievements, keybinds: --wwe2k14_shared_root).
 private:
  fs::path SlotRoot() const { return uf_.saves; }
  fs::path SaveImportZip() const { return files_ / "save_import" / "picked.zip"; }  // IMPORT's picked zip, copied here by the picker
  fs::path SaveExportDir() const { return files_ / "save_export"; }                // EXPORT's zip, until Android's "save as" copied it

  int slot_active_ = 0;           // the slot PLAY starts (saveslots::Active); 0 = none ready (state "migrate", or the migration failed)
  std::string slot_active_name_;  // HOME's line under PLAY
  std::string slots_error_;       // the migration did not finish: PLAY refuses with this (never a game on a half-moved save)
  std::vector<saveslots::SlotInfo> slots_;  // the SAVES page's ten rows (ScanSaves)
  std::vector<int> slot_offered_;           // the packs a PLAY offers now (SlotOffered): the rows' missing-DLC lines
  int slot_sel_ = -1;                       // the row whose actions show
  int slot_del_confirm_ = -1;               // DELETE tapped once (the second tap deletes)
  // The slow action running (one at a time). S115 SLOTPHONE review: while it runs it OWNS the save folder (the core's rule: calls on one
  // root never overlap): the UI thread's own calls on it wait for PollSlotJob (StartSlots, ScanSaves, a picked zip's read) or are refused
  // (SlotBlock: PLAY / the precompile / BUILD TRON PREVIEWS; RENAME; COPY MY OLD FILES), and FolderChanging() holds the buttons that write
  // the player's folder (logos, songs, DLC files): an import writes the mods folder's songs too.
  std::shared_ptr<slotphone::Job> slot_job_;
  bool slots_start_wait_ = false, slots_scan_wait_ = false;  // StartSlots / ScanSaves asked while a job ran: PollSlotJob runs them
  bool pick_wait_ = false;                                   // a picked zip arrived while a job ran: read when it ends
  platform::Event pick_wait_event_;
  // IMPORT: the picked zip, read (Inspect), waiting for the player's slot
  bool imp_ready_ = false;
  fs::path imp_zip_;
  std::string imp_name_;
  saveslots::ImportInfo imp_info_;
  int imp_to_ = 0, imp_replace_confirm_ = -1;
  std::string imp_note_;  // what the last import did with its songs (clashes), shown on the page
  // PLAY's DLC card
  bool dlc_card_ = false;
  std::string dlc_card_text_, dlc_card_key_, dlc_ok_key_;  // ok key: PLAY ANYWAY said for this slot + these packs (this launcher session)
  int dlc_card_wm30_ = -1;

  // At the launcher's start and after the files folder changed (ReloadUserFolder): the save in the save folder moved into slot 1 once
  // (slotphone::Startup), the active slot read. (The S95 snapshots' old folder, <files>/save_snapshots, is left as it is: the player's own
  // save backups (the main session's call). It is beside the save folder, not in it, so the migration never moves it and EXPORT never
  // takes it; an unknown name in the save folder is never a save item either: saveslots::IsSaveItem.)
  void StartSlots() {
    if (slot_job_) {  // (review) the job owns the save folder: the slots are started when it ends, none is active meanwhile
      slots_start_wait_ = true, slot_active_ = 0, slot_active_name_.clear();
      return;
    }
    slots_start_wait_ = false;
    slots_error_ = slotphone::Startup(SlotRoot(), uf_.state);
    if (!slots_error_.empty()) Log("save slots: NOT READY: %s", slots_error_.c_str());
    RefreshActive();
    Log("save slots: %s, active slot %d (%s)", U8(SlotRoot()).c_str(), slot_active_, slot_active_name_.c_str());
  }
  void RefreshActive() {
    slot_active_ = uf_.state == "migrate" || !slots_error_.empty() ? 0 : saveslots::Active(SlotRoot());
    slot_active_name_ = slot_active_ ? saveslots::Info(SlotRoot(), slot_active_).name : std::string();
  }
  // The SAVES page's rows, read when it opens, after every slot action and when the app comes back (the game may have saved).
  void ScanSaves() {
    if (slot_job_) {  // (review) read when the job ends (Info caches its counts in slot.json: a write)
      slots_scan_wait_ = true;
      return;
    }
    slots_scan_wait_ = false;
    RefreshActive();
    slots_ = saveslots::List(SlotRoot());
    slot_offered_ = SlotOffered();
  }
  // The packs a PLAY offers the game now (MakeContext / GameArgs: USE MY DLC + the ready packs not switched off; USE MY SUPERSTARS).
  std::vector<int> SlotOffered() {
    if (!dlc_scanned_) ScanDlc();
    std::vector<int> ready;
    for (const auto& p : packs_)
      if (p.status == wwe2k14::dlc::Status::kReady && p.pack_id >= 0) ready.push_back(p.pack_id);
    std::error_code ec;
    const fs::path stars = uf_.root / "mods" / "superstars";
    const bool stars_on = s_.superstars && fs::is_directory(stars, ec);
    // (review) the importer's pack id: its frame's superstars.txt (importer\frame_pack.h Dir; read by the game's one parser, pack_fit.h)
    const int stars_pack = stars_on ? wwe2k14::superstars_fit::ReadBuilt(stars / "frame" / "superstars.txt").pack_id : 0;
    return slotphone::OfferedPacks(ready, ParseIds(s_.dlc_off), s_.dlc && fs::is_directory(DlcDir(), ec), stars_on, stars_pack);
  }

  // PLAY, the precompile and BUILD TRON PREVIEWS: true = refused (no slot is ready: the migration failed, or the files are still to be
  // copied in), said in a note. A folder whose old files just arrived gets its slot here.
  bool SlotBlock(const char* what) {
    if (slot_job_) {  // (review) never a game on a slot that is being copied, replaced or exported (the launcher closes at PLAY)
      Log("%s refused: save slots: a slot job is running", what);
      ShowToast(std::string(what) + " waits: a save is being copied (see SAVES)", 6000);
      return true;
    }
    if (slot_active_ == 0 && slots_error_.empty() && uf_.state != "migrate") StartSlots();
    if (slot_active_ > 0) return false;
    const std::string why = !slots_error_.empty() ? slots_error_ : "your save is not in a slot yet";
    Log("%s refused: save slots: %s", what, why.c_str());
    ShowToast(std::string(what) + " waits: " + why + " (see SAVES)", 10000);
    return true;
  }
  // PLAY: the active slot's save was written with packs this PLAY does not offer: the card (PLAY ANYWAY / CANCEL). true = PLAY waits on it.
  bool DlcCardBeforePlay(int wm30) {
    const saveslots::SlotInfo s = saveslots::Info(SlotRoot(), slot_active_);
    const std::vector<std::string> miss = saveslots::MissingDlc(s.needs_dlc, SlotOffered());
    if (miss.empty()) return false;
    std::string key = std::to_string(slot_active_);
    for (const std::string& m : miss) key += "," + m;
    if (key == dlc_ok_key_) return false;
    dlc_card_ = true, dlc_card_key_ = key, dlc_card_wm30_ = wm30;
    dlc_card_text_ = slotphone::MissingDlcText(miss);
    Log("PLAY: slot %d's save needs %s: the DLC card", slot_active_, slotphone::PackList(miss).c_str());
    return true;
  }
  void DlcCardUi() {
    GroupTitle("YOUR SAVE'S DLC");
    Note(dlc_card_text_.c_str());
    if (Button("PLAY ANYWAY")) {
      dlc_card_ = false, dlc_ok_key_ = dlc_card_key_;
      Log("PLAY: the player goes on without the save's DLC");
      Play(dlc_card_wm30_);
    }
    if (Button("CANCEL")) dlc_card_ = false;
  }
  // Play: the slot's name beside "last played".
  void SlotPlayed() {
    if (const std::string e = saveslots::MarkPlayed(SlotRoot(), slot_active_); !e.empty()) Log("save slots: last played not written: %s", e.c_str());
  }

  // ---------------------------------------------------------------- the slow actions (slotphone::Job, one at a time)
  // `songs`: the job reads or writes the mods folder's NEW SONGS (EXPORT takes the save's songs, IMPORT adds them), which the song library's
  // worker rewrites too (slots.txt): it waits for that worker (review).
  bool SlotBusy(const char* what, bool songs = false) {
    if (slot_job_) return ShowToast("A save is being copied: wait for it to finish."), true;
    if (FolderChanging()) return ShowToast(std::string(what) + " waits until your files are copied in."), true;
    if (platform::GameAlive()) return ShowToast("The game is still running: close it first.", 6000), true;
    if (songs && mlib_ && mlib_->Busy()) return ShowToast(std::string(what) + " waits until your songs are converted (MUSIC's bar).", 6000), true;
    return false;
  }
  void StartSlotJob(slotphone::Job::Kind kind, int slot, std::function<void(slotphone::Job&)> work, const fs::path& zip = {}) {
    auto j = std::make_shared<slotphone::Job>();
    j->kind = kind, j->slot = slot, j->zip = zip;
    slot_job_ = slotphone::Run(j, std::move(work));
  }
  void StartExport(int index) {
    if (SlotBusy("EXPORT", true)) return;
    const fs::path root = SlotRoot(), mods = MusicMods(), out = SaveExportDir();
    Log("save slots: export slot %d", index);
    StartSlotJob(slotphone::Job::kExport, index, [root, mods, out](slotphone::Job& j) {
      j.error = slotphone::Export(root, j.slot, mods, out, slotphone::StampNow(), j.zip);
    });
  }
  void StartDuplicate(int from) {
    if (SlotBusy("DUPLICATE")) return;
    const int to = slotphone::FirstFree(SlotRoot());
    if (!to) return ShowToast("All 10 slots are in use: delete one first.");
    const fs::path root = SlotRoot();
    Log("save slots: duplicate slot %d into %d", from, to);
    StartSlotJob(slotphone::Job::kDuplicate, from, [root, to](slotphone::Job& j) {
      j.to = to;
      j.error = saveslots::Duplicate(root, j.slot, to);
    });
  }
  // IMPORT: the picker copied the zip (kSavesImported: a = where, b = its name); it is read off the UI thread, then the slot is asked.
  void OnSavePicked(const platform::Event& e) {
    if (!e.ok) return ShowToast(e.a.empty() ? std::string("No save was imported") : e.a, 6000);
    if (slot_job_) {  // (review) one job at a time: the copy ended while another ran (the picker's copy is Java's own thread)
      pick_wait_ = true, pick_wait_event_ = e;
      return;
    }
    ImportClear(false);
    imp_name_ = e.b.empty() ? U8(fs::u8path(e.a).filename()) : e.b;
    Log("save slots: import picked: %s", imp_name_.c_str());
    StartSlotJob(slotphone::Job::kInspect, 0, [](slotphone::Job& j) {
      j.info = saveslots::Inspect(j.zip);
      j.error = j.info.error;
    }, fs::u8path(e.a));
  }
  void StartImport() {
    if (SlotBusy("IMPORT", true)) return;
    const fs::path root = SlotRoot(), mods = MusicMods();
    Log("save slots: import %s into slot %d%s", imp_name_.c_str(), imp_to_, saveslots::SlotExists(root, imp_to_) ? " (replacing it, backed up)" : "");
    StartSlotJob(slotphone::Job::kImport, imp_to_, [root, mods](slotphone::Job& j) {
      j.error = slotphone::Import(root, j.zip, j.slot, mods, j.result);
    }, imp_zip_);
  }
  void ImportClear(bool remove_zip = true) {
    std::error_code ec;
    if (remove_zip && !imp_zip_.empty()) fs::remove(imp_zip_, ec);
    imp_ready_ = false, imp_zip_.clear(), imp_info_ = {}, imp_to_ = 0, imp_replace_confirm_ = -1;
  }
  // Every frame: a finished job's answer.
  void PollSlotJob() {
    if (!slot_job_ || !slot_job_->done.load(std::memory_order_acquire)) return;
    const std::shared_ptr<slotphone::Job> j = std::move(slot_job_);
    slot_job_.reset();
    switch (j->kind) {
      case slotphone::Job::kInspect:
        if (!j->error.empty()) {
          Log("save slots: import refused: %s", j->error.c_str());
          ShowToast("This zip cannot be imported: " + j->error, 8000);
          std::error_code ec;
          fs::remove(j->zip, ec);
          break;
        }
        imp_ready_ = true, imp_zip_ = j->zip, imp_info_ = j->info, imp_to_ = slotphone::FirstFree(SlotRoot()), imp_replace_confirm_ = -1;
        Log("save slots: import read: '%s', %s", imp_info_.name.c_str(), slotphone::CountsText(imp_info_.caws, imp_info_.arenas, imp_info_.logos).c_str());
        if (page_ != kSaves) GoPage(kSaves);
        break;
      case slotphone::Job::kImport: {
        Log("save slots: import into slot %d: %s", j->slot, j->error.empty() ? "done" : j->error.c_str());
        if (!j->error.empty()) {
          ShowToast("Import failed: " + j->error, 10000);
          break;
        }
        imp_note_ = slotphone::SongsNote(j->result);
        if (!imp_note_.empty()) Log("save slots: %s", imp_note_.c_str());
        if (!j->result.songs_added.empty()) {  // converted now, with the MUSIC progress card (the game never converts)
          std::vector<fs::path> todo;
          for (const fs::path& f : j->result.songs_added)
            if (check_queued_.insert(U8(f.filename())).second) todo.push_back(f);
          if (!todo.empty()) Lib().Check(std::move(todo));
          songs_checked_ = {}, lib_checked_ = {};
        }
        ImportClear();
        ShowToast("Imported into slot " + std::to_string(j->slot) + (j->slot == slot_active_ ? "" : ": tap it and SET ACTIVE to play it") + "." +
                      (j->result.clashes.empty() ? "" : " Some songs or trons got new numbers: see SAVES."),
                  8000);
        ScanSaves();
        ModsReadAgain();  // the logos of the active slot are read again at the next MODS draw
        break;
      }
      case slotphone::Job::kExport:
        Log("save slots: export of slot %d: %s", j->slot, j->error.empty() ? U8(j->zip).c_str() : j->error.c_str());
        if (!j->error.empty()) ShowToast("Export failed: " + j->error, 8000);
        else platform::ExportSaves(j->zip);  // Android's "save as" (answers kSavesExported)
        break;
      case slotphone::Job::kDuplicate:
        Log("save slots: duplicate of slot %d into %d: %s", j->slot, j->to, j->error.empty() ? "done" : j->error.c_str());
        ShowToast(j->error.empty() ? "Slot " + std::to_string(j->slot) + " copied into slot " + std::to_string(j->to) : "Not copied: " + j->error, 6000);
        ScanSaves();
        break;
    }
    // (review) what waited for the job, in order: the slots of a folder that changed, the page's read, a zip picked meanwhile
    if (slots_start_wait_) StartSlots();
    if (slots_scan_wait_) ScanSaves();
    if (pick_wait_) {
      pick_wait_ = false;
      OnSavePicked(pick_wait_event_);
    }
  }
  // RENAME's answer (platform::PromptText tag "slotname:N").
  void OnSlotText(const platform::Event& e) {
    if (!e.ok) return;
    if (slot_job_) return ShowToast("A save is being copied: rename the slot when it is done.", 6000);  // (review: RENAME waits too)
    const int index = std::atoi(e.b.c_str() + 9);
    const std::string err = saveslots::Rename(SlotRoot(), index, e.a);
    Log("save slots: rename %d -> '%s': %s", index, e.a.c_str(), err.empty() ? "ok" : err.c_str());
    if (!err.empty()) ShowToast("Not renamed: " + err, 5000);
    ScanSaves();
  }

  // ---------------------------------------------------------------- the SAVES page
  void SavesPage() {
    UserFolderGroup();  // S113 ANDSTORE: where the player's files are, and the copy of a 0.5.x folder
    if (uf_.state == "migrate") return;  // (the slots wait for those files: UserFolderGroup says so)
    if (!slots_error_.empty()) {
      GroupTitle("YOUR SAVE");
      ImGui::TextColored(kBad, "Your save could not be put into a slot: %s", slots_error_.c_str());
      Note("Nothing was deleted. PLAY waits until this is fixed.");
      if (Button("TRY AGAIN")) slots_error_.clear(), StartSlots(), ScanSaves();
      return;
    }
    if (slot_job_) {
      const char* what = slot_job_->kind == slotphone::Job::kInspect ? "Reading the zip..." : slot_job_->kind == slotphone::Job::kImport ? "Importing the save..."
                         : slot_job_->kind == slotphone::Job::kExport ? "Writing the export..." : "Copying the slot...";
      ImGui::TextColored(kGood, "%s", what);
    }
    if (imp_ready_) ImportUi();
    if (!imp_note_.empty()) {
      GroupTitle("THE LAST IMPORT'S SONGS AND TRONS");
      Note(imp_note_.c_str());
      if (Button("OK###impnote")) imp_note_.clear();
    }
    GroupTitle("SAVE SLOTS");
    Note("PLAY starts the ACTIVE slot. Graphics, controls, achievements and the launcher's settings are shared by every slot. Tap a slot "
         "for its actions.");
    for (const saveslots::SlotInfo& s : slots_) {
      ImGui::PushID(s.index);
      const std::string label = "SLOT " + std::to_string(s.index) + (s.exists ? ": " + s.name : std::string(": empty")) +
                                (s.index == slot_active_ ? "   (ACTIVE)" : "");
      const std::string line = slotphone::SlotLine(s);
      if (Choice(label.c_str(), slot_sel_ == s.index, line.c_str())) slot_sel_ = slot_sel_ == s.index ? -1 : s.index, slot_del_confirm_ = -1;
      if (s.exists) {
        const std::string miss = slotphone::MissingOnSlot(s.needs_dlc, slot_offered_);
        if (!miss.empty()) ImGui::TextColored(kBad, "%s", miss.c_str());
      }
      if (slot_sel_ == s.index) SlotActions(s);
      ImGui::PopID();
    }
    GroupTitle("IMPORT");
    if (Button("IMPORT A SAVE (.ZIP)", !FolderChanging() && !slot_job_)) {
      std::error_code ec;
      fs::create_directories(SaveImportZip().parent_path(), ec);
      platform::ImportSaves(SaveImportZip());
    }
    Note("A save exported from this launcher or the PC's: its created superstars, arenas, logos, entrance songs and custom trons. You pick "
         "the slot it goes into; a slot it replaces is kept as a backup first.");
  }
  void SlotActions(const saveslots::SlotInfo& s) {
    const bool idle = !slot_job_;
    if (!s.exists) {
      if (Button("NEW EMPTY SLOT HERE", idle)) {
        const std::string e = saveslots::NewEmpty(SlotRoot(), s.index, "Save " + std::to_string(s.index));
        Log("save slots: new empty slot %d: %s", s.index, e.empty() ? "ok" : e.c_str());
        if (!e.empty()) ShowToast("Not made: " + e, 6000);
        ScanSaves();
      }
      Note("A new empty slot starts a new game save the first time the game saves.");
      return;
    }
    if (s.index != slot_active_ && Button("SET ACTIVE (PLAY STARTS THIS ONE)", idle)) {
      const std::string e = saveslots::SetActive(SlotRoot(), s.index);
      Log("save slots: active slot %d: %s", s.index, e.empty() ? "ok" : e.c_str());
      if (!e.empty()) ShowToast("Not set: " + e, 6000);
      ScanSaves();
      ModsReadAgain();  // MODS > LOGOS shows the new slot's logos
    }
    if (Button("RENAME", idle)) platform::PromptText("Slot name", s.name, "slotname:" + std::to_string(s.index));
    // (S115 tip lint frame_io: a free slot is read from the page's last scan, slots_, never from the disk on every drawn frame)
    const bool any_free = std::any_of(slots_.begin(), slots_.end(), [](const saveslots::SlotInfo& x) { return !x.exists; });
    if (Button("DUPLICATE", idle && any_free)) StartDuplicate(s.index);
    if (Button("EXPORT (.ZIP)", idle && s.has_save && s.error.empty())) StartExport(s.index);
    if (!s.has_save) Note("EXPORT: this slot has no save yet (play and save once).");
    if (slot_del_confirm_ == s.index) {
      if (Button(("TAP AGAIN TO DELETE SLOT " + std::to_string(s.index)).c_str(), idle)) {
        if (!SlotBusy("DELETE")) {
          const std::string e = saveslots::Delete(SlotRoot(), s.index);
          Log("save slots: delete slot %d: %s", s.index, e.empty() ? "ok" : e.c_str());
          ShowToast(e.empty() ? "Slot " + std::to_string(s.index) + " deleted" : "Not deleted: " + e, 6000);
          slot_sel_ = -1;
          if (e.empty() && saveslots::Active(SlotRoot()) == 0) StartSlots();  // the last slot gone: an empty slot 1, so PLAY has one
          ScanSaves();
          ModsReadAgain();
        }
        slot_del_confirm_ = -1;
      }
      if (Button("CANCEL###slotdelcancel")) slot_del_confirm_ = -1;
      Note("DELETE deletes this slot's save for good (export it first to keep a copy).");
    } else if (Button("DELETE", idle)) {
      slot_del_confirm_ = s.index;
    }
  }
  void ImportUi() {
    GroupTitle("IMPORT A SAVE");
    Note(("From " + imp_name_).c_str());
    for (const std::string& l : slotphone::ImportLines(imp_info_, slot_offered_)) ImGui::TextWrapped("%s", l.c_str());
    Note("Pick the slot it goes into:");
    for (const saveslots::SlotInfo& s : slots_) {
      ImGui::PushID(100 + s.index);
      const std::string label = "SLOT " + std::to_string(s.index) + (s.exists ? ": " + s.name + " (replace it)" : std::string(": empty"));
      if (Choice(label.c_str(), imp_to_ == s.index)) imp_to_ = s.index, imp_replace_confirm_ = -1;
      ImGui::PopID();
    }
    // (review: the page's last read, not the folder: no call on the save folder while the import job runs)
    const bool used = imp_to_ > 0 && imp_to_ <= int(slots_.size()) && slots_[size_t(imp_to_ - 1)].exists;
    const std::string n = std::to_string(imp_to_);
    if (imp_to_ > 0 && used && imp_replace_confirm_ == imp_to_) {
      if (Button(("TAP AGAIN TO REPLACE SLOT " + n).c_str(), !slot_job_)) StartImport();
      Note(("The save in slot " + n + " is kept as a backup first (in the save folder's slots/backups).").c_str());
    } else if (imp_to_ > 0 && Button(((used ? "REPLACE SLOT " : "IMPORT INTO SLOT ") + n).c_str(), !slot_job_)) {
      if (used) imp_replace_confirm_ = imp_to_;
      else StartImport();
    }
    if (Button("CANCEL###impcancel")) ImportClear();
  }
