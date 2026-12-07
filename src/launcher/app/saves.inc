
  // ================================================================ S115 SLOTPC (docs\research\s115\SLOTPC.md; DECISIONS 2026-12-07 05:4x "SAVE
  // SLOTS"): the SAVES page and what every start of the game does with the slots. Included inside class App (launcher_main.cpp), after
  // read_again.inc. The model and its actions are src\launcher\save_slots_pc.h (saveslots::pc::Page, on the core both launchers share,
  // save_slots_core.h); the flags every start passes come from launcher_core.h SaveOf; the paths (paths_.user_data = the active slot's
  // folder, paths_.save_root = where the slots live) from SetSaveSlot.
 public:
  saveslots::pc::Page saves_;

 private:
  bool saves_read_ = false;   // the slots read since the last ReadAgain
  std::string slots_error_;   // MigrateIfNeeded / MigrateRefusal failed (Reload): said on the page and in the note (SlotsErrorPopup)
  bool slots_half_moved_ = false;  // S115 SAVEMOVEFAIL: ...and the save is half-moved (saveslots::MoveUnfinished): only then no start loads it
  // S115 SAVEMOVEFAIL review: ...put back whole and no slot exists yet (Active 0), so PLAY starts the save in the Save folder; false = a
  // slot already exists (a save found in the Save folder beside slots: an older exe played there) and PLAY starts the active slot
  bool slots_root_plays_ = true;
  bool want_slots_error_ = false, want_import_popup_ = false;
  int saves_editing_ = 0;                   // the slot whose name field has the keyboard
  std::map<int, std::string> saves_name_;   // the name fields (slot -> text)
  std::vector<std::string> import_clashes_;  // the last import's songs / trons whose number was already used here (ClashText), shown on the page
  // PLAY on a save that needs DLC this PC does not offer: asked once per start, PLAY ANYWAY goes on (DECISIONS: "warned on PLAY, never refused")
  Command dlc_pending_cmd_;
  std::string dlc_pending_msg_, dlc_ok_for_;
  std::vector<std::string> dlc_pending_missing_;
  bool dlc_pending_ = false, want_dlc_popup_ = false;

  // Reload, after FindPaths (the mods folder) and before the paths name the active slot: the save the game kept in the Save folder moves
  // into a slot (once; save_slots_core.h MigrateIfNeeded: checked file by file, undone on a failure, resumed after a kill), unless
  // save_slots_pc.h MigrateRefusal says the folder must not be moved. S115 SAVEMOVEFAIL (DECISIONS: a failed move never locks the player
  // out): a failed move put back whole leaves the save in the Save folder, and every start plays it there as before slots (SaveForStart
  // with no slot: no slot flags); the slots stay off until a later start or TRY AGAIN moves it. Only a half-moved save (MoveUnfinished:
  // the record is still there) stops the starts. The note opens once per launcher run, and every time for a half-moved save.
  void MigrateSlots() {
    // S115 SLOTPC review, a GUARD (named as one): a test run (--no-save, which --user-data implies) never moves a save or writes slot
    // state. The structural fix is its callers: every tool that starts the launcher passes a scratch --user-data (or a test settings
    // file naming one), checked by tools\lint\launcher_start_lint.py and the run door's contract (tools\run\contract.py rule 4).
    if (!save_settings) return;
    const fs::path root = SaveRoot(s);
    if (saves_.Busy() && saves_.root == root) return;  // (an export / import / duplicate writes this root: one worker per root, save_slots_core.h)
    const bool had_error = !slots_error_.empty();
    std::error_code move_ec;  // a rename Windows refused (save_move_why.h names its cause)
    slots_error_ = saveslots::pc::MigrateRefusal(root, paths_.mods);
    if (slots_error_.empty()) slots_error_ = saveslots::MigrateIfNeeded(root, &move_ec);
    slots_half_moved_ = !slots_error_.empty() && saveslots::MoveUnfinished(root);
    slots_root_plays_ = saveslots::Active(root) == 0;
    if (move_ec) {
      const std::string help = saveslots::pc::MoveFailHelp(move_ec, GameRunning(), saveslots::pc::ControlledFolderAccess());
      if (!help.empty()) slots_error_ += ". " + help;
    }
    if (slots_error_.empty()) {
      // S115 SAVEMOVECOPY: a copied move's originals that Windows would not let the launcher delete yet (saveslots::LeftoverItems; the SAVES
      // page says so): no start uses them, every start tries to delete them again
      std::string left;
      for (const std::string& n : saveslots::LeftoverItems(root)) left += (left.empty() ? "" : ", ") + n;
      if (!left.empty()) Log("save slots: the old copy of the save (" + left + ") stays in " + PathStr(root) + " until it can be deleted; no start uses it");
      return;
    }
    Log("save slots: " + slots_error_ +
        (slots_half_moved_   ? std::string(" [half-moved: no start until the move is finished]")
         : slots_root_plays_ ? " [slots off for this run: every start plays the save in " + PathStr(root) + " as before slots]"
                             : " [the save in " + PathStr(root) + " stays there for this run; every start plays the active slot]"));
    if (!had_error || slots_half_moved_) want_slots_error_ = true;
  }
  // A page action changed the slots: the paths follow the active one and every page reads its save again.
  void SlotsChanged() {
    SetSaveSlot(paths_, SaveRoot(s));
    logo_loaded_ = false;
    ReadAgain();
  }
  void RefreshSaves() {
    if (saves_read_) return;
    saves_read_ = true;
    saves_.root = paths_.save_root, saves_.mods = paths_.mods, saves_.wake = [] { WakeUi(); };
    saves_.Refresh();
  }
  std::string ActiveSlotName() {
    RefreshSaves();
    const saveslots::SlotInfo* sl = saves_.Slot(saves_.active);
    return sl && sl->exists ? sl->name : std::string();
  }
  // The DLC pack ids PLAY offers (DlcFlags' rule): the ready packs not switched off, with USE MY DLC on; with USE MY SUPERSTARS on, the
  // Superstar Importer's pack (its id is one of 6..31, src\superstars_mask.h ValidGateId: all of them count as offered).
  std::vector<int> OfferedPacks() {
    RefreshDlc();
    std::vector<int> v;
    if (s.dlc)
      for (const auto& p : dlc_packs_)
        if (p.status == wwe2k14::dlc::Status::kReady && !DlcIsOff(p.pack_id)) v.push_back(p.pack_id);
    if (s.superstars)
      for (int id = 6; id < 32; ++id) v.push_back(id);
    return v;
  }
  // A start with a save of its own (the determinism check, a diagnostic arm, the benchmark's copy): the slots are not its business.
  bool OwnSaveRun() const { return check_running_ || diag_running_ || bench_step_ >= 0; }
  // A test run (the performance test plays the player's slot, the harness): no DLC question, no "last played".
  bool SlotTestRun() const { return OwnSaveRun() || perf_step_ >= 0 || s.harness; }

  // StartGame, before a start of the game exe: false = this start is refused (a failed migration: never a game on a half-moved save) or
  // waits for the DLC question (DlcPopup starts it again).
  bool SlotsAllowStart(const Command& cmd, const std::string& ok_msg) {
    if (cmd.exe != paths_.game_exe.wstring() || OwnSaveRun()) return true;
    if (saves_.Busy()) {  // (S115 SLOTPC review: one worker per root, save_slots_core.h: no game, Info or MarkPlayed on the slots meanwhile)
      Status("Wait for the save export / import / duplicate (SAVES) to finish, then start the game");
      return false;
    }
    if (!slots_error_.empty() && slots_half_moved_) {  // (S115 SAVEMOVEFAIL: only a half-moved save; a move put back whole plays the Save folder)
      want_slots_error_ = true;
      Status("The game was not started: your save is half-moved into a save slot (" + slots_error_ + ")");
      return false;
    }
    if (SlotTestRun() || cmd.display == dlc_ok_for_) return true;
    const saveslots::pc::StartSave sv = SaveOf(s);
    if (!sv.slot) return true;
    const std::vector<std::string> missing = saveslots::MissingDlc(saveslots::Info(sv.root, sv.slot).needs_dlc, OfferedPacks());
    if (missing.empty()) return true;
    dlc_pending_cmd_ = cmd, dlc_pending_msg_ = ok_msg, dlc_pending_missing_ = missing;
    dlc_pending_ = want_dlc_popup_ = true;
    Status("This save needs DLC this PC does not give the game: see the window");
    return false;
  }
  // StartGame, once the game exe runs: the slot's "last played" (only a start that loads that slot: its --user_data_root is on the line).
  void SlotPlayed(const Command& cmd) {
    if (!save_settings || SlotTestRun()) return;  // (a test run writes no slot state: the guard at MigrateSlots)
    const saveslots::pc::StartSave sv = SaveOf(s);
    if (!sv.slot || sv.flags.empty() || cmd.display.find(sv.flags[0]) == std::string::npos) return;
    if (const std::string e = saveslots::MarkPlayed(sv.root, sv.slot); !e.empty()) Log("save slots: " + e);
    saves_read_ = false;
  }

  // Once per frame: a long action (export / import / duplicate) ended -> the paths follow the slots; an import's songs go through the MUSIC
  // step (the core put them in <mods>\music\new with their slots.txt lines: the convert pass converts them) and its clashes are listed.
  void SavesTick() {
    if (saves_.Poll()) OnSavesJobDone();  // (the event: once per finished job, never per frame; frame_io lint reads On* as a hook)
  }
  void OnSavesJobDone() {
    Status(saves_.message);
    SlotsChanged();
    if (!saves_.import_done) return;
    saves_.import_done = false;
    import_clashes_.clear();
    for (const saveslots::SongClash& c : saves_.last_import.clashes) import_clashes_.push_back(saveslots::pc::ClashText(c));
    if (!saves_.last_import.trons_added.empty())  // (S115 SLOTTRONS: played as they are; CUSTOM TRONS reads them again: SlotsChanged)
      Log("save import: " + std::to_string(saves_.last_import.trons_added.size()) + " tron(s) added to " + PathStr(paths_.mods / "titantron"));
    if (!saves_.last_import.songs_added.empty()) {
      songs_read_ = false;
      Log("save import: " + std::to_string(saves_.last_import.songs_added.size()) + " song(s) added to " + PathStr(NewSongsDir(paths_)) +
          "; converting them");
      ScanMusic(true);
    }
  }

  // IMPORT A SAVE...: a save export (.zip).
  std::optional<fs::path> PickSaveExport() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dlg)))) return std::nullopt;
    COMDLG_FILTERSPEC types[] = {{L"WWE 2K14 save exports (*.zip)", L"*.zip"}, {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, types);
    dlg->SetTitle(L"Pick a WWE 2K14 save export (.zip)");
    std::optional<fs::path> out;
    if (SUCCEEDED(dlg->Show(hwnd_))) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dlg->GetResult(&item))) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) out = fs::path(p), CoTaskMemFree(p);
        item->Release();
      }
    }
    dlg->Release();
    return out;
  }

  void SavesPage() {
    const float d = Dpi();
    RefreshSaves();
    Heading("SAVES", 1.6f);
    Note("Up to 10 saves, each with its own created superstars, arenas, logos and progress. PLAY starts the active one. Settings, "
         "controls and achievements are shared by all of them.");
    ImGui::TextDisabled("Your save slots are in %s", PathStr(saves_.root).c_str());
    if (slots_error_.empty() && !saves_.leftovers.empty()) {  // S115 SAVEMOVECOPY: the originals of a copied move, not deleted yet
      std::string names;
      for (const std::string& n : saves_.leftovers) names += (names.empty() ? "" : ", ") + n;
      ImGui::TextWrapped("%s", ("Your save is in its slot. A copy of its old files is still in " + PathStr(saves_.root) + " (" + names +
                                "): another program had a file in it open, so Windows did not let the launcher delete it yet. PLAY and "
                                "the game never use it, and the launcher deletes it at a later start.")
                                   .c_str());
    }
    if (!slots_error_.empty()) {
      BadWrapped("Your save could not be moved or copied into a save slot: " + slots_error_);
      if (!slots_half_moved_)  // S115 SAVEMOVEFAIL
        ImGui::TextWrapped("%s", slots_root_plays_ ? "Your save stays where it was and PLAY uses it there, as before save slots. You can "
                                                     "EXPORT it below. The slots stay off until the move works: the launcher tries again "
                                                     "at every start."
                                                   : "The save found in the Save folder stays where it was (nothing was deleted); PLAY "
                                                     "starts the active slot below. You can EXPORT that save below. The launcher tries "
                                                     "the move again at every start.");
      if (ImGui::SmallButton("Try again")) Reload();
    }
    const bool busy = saves_.Busy(), running = game_proc_ != nullptr || GameRunning();
    const bool locked = busy || running || !slots_error_.empty();
    ImGui::Spacing();
    ImGui::BeginDisabled(locked);
    if (ImGui::Button("NEW EMPTY SLOT")) {
      saves_.NewEmpty();
      Status(saves_.message), SlotsChanged();
    }
    ImGui::SameLine();
    if (ImGui::Button("IMPORT A SAVE...")) {
      if (const auto f = PickSaveExport()) {
        if (saves_.Inspect(*f, OfferedPacks())) want_import_popup_ = true;
        else Status(saves_.message);
      }
    }
    ImGui::EndDisabled();
    if (running) {
      ImGui::SameLine();
      ImGui::TextDisabled("Close the game to change your saves (it holds the active one while it runs).");
    } else if (busy) {
      ImGui::SameLine();
      ImGui::TextColored(kWarn, "%s", saves_.message.c_str());
    }
    ImGui::Spacing();
    const std::vector<int> offered = OfferedPacks();
    ImGui::BeginChild("slots", ImVec2(0, -ImGui::GetTextLineHeightWithSpacing() * (2.5f + float(import_clashes_.size()))),
                      ImGuiChildFlags_Borders);
    RootSaveRow(busy || running);
    for (const saveslots::SlotInfo& sl : saves_.slots) SaveSlotRow(sl, locked, offered);
    ImGui::EndChild();
    if (!busy && !saves_.message.empty()) {
      if (saves_.message_bad) BadWrapped(saves_.message);
      else ImGui::TextWrapped("%s", saves_.message.c_str());
    }
    for (const std::string& c : import_clashes_) {
      ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
      ImGui::TextWrapped("%s", c.c_str());
      ImGui::PopStyleColor();
    }
    (void)d;
    ImportPopup();
  }

  // S115 SAVEMOVEFAIL (the main session's call; the player's first words were "the save exporter doesn't work"): the save a failed move
  // left in the Save folder, with EXPORT... only. Export reads (saveslots::ExportRoot: the save items, never the shared cache, slots\ or
  // the Mods folder); the writing actions (NEW / DUPLICATE / IMPORT / DELETE / RENAME) stay locked until a move works. Never for a
  // half-moved save (part of it is in a staging folder). `locked`: an export / import / duplicate runs, or the game (it writes the save).
  void RootSaveRow(bool locked) {
    if (slots_error_.empty() || slots_half_moved_ || !saves_.root_save) return;
    const saveslots::SaveFacts& f = saves_.root_facts;
    ImGui::AlignTextToFramePadding();
    if (slots_root_plays_) ImGui::TextColored(kGood, "Your save in the Save folder (not in a slot yet): PLAY starts this save");
    else ImGui::Text("A save in the Save folder (not in a slot yet)");
    std::string facts;
    if (!f.error.empty()) facts = "The save could not be read: " + f.error + ".";
    else if (!f.save) facts = "No save of the game's in it.";
    else facts = std::to_string(f.caws) + " created superstar(s), " + std::to_string(f.arenas) + " created arena(s), " + std::to_string(f.logos) + " logo(s).";
    ImGui::TextDisabled("%s", facts.c_str());
    // (S115 main session: EXPORT reads <mods>\music\new, which the MUSIC step rewrites while it converts / adds: one owner at a time)
    ImGui::BeginDisabled(locked || !f.save || !f.error.empty() || MusicBusy());
    if (ImGui::SmallButton("EXPORT...##root")) {
      const std::wstring name = Widen(saveslots::pc::ExportFileName("My save"));
      if (const auto z = PickSaveZip(hwnd_, L"Export your save (a .zip you can import on a PC or a phone)", name.c_str()))
        saves_.ExportRoot(*z, s.logo_slots);
    }
    ImGui::EndDisabled();
    ImGui::Separator();
  }

  // One slot: its number, the name (edit it in place), ACTIVE or SET ACTIVE, the counts and last played, the DLC it needs that this PC
  // does not offer, then DUPLICATE / EXPORT... / DELETE (a second click deletes).
  void SaveSlotRow(const saveslots::SlotInfo& sl, bool locked, const std::vector<int>& offered) {
    const float d = Dpi();
    ImGui::PushID(sl.index);
    const bool on = sl.exists && sl.index == saves_.active;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(on ? kGood : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), "%2d", sl.index);
    ImGui::SameLine(0, 12 * d);
    if (!sl.exists) {
      ImGui::TextDisabled("empty");
      ImGui::PopID();
      ImGui::Separator();
      return;
    }
    ImGui::BeginDisabled(locked);
    if (saves_editing_ != sl.index) saves_name_[sl.index] = sl.name;
    ImGui::SetNextItemWidth(300 * d);
    ImGui::InputText("##name", &saves_name_[sl.index]);
    if (ImGui::IsItemActivated()) saves_editing_ = sl.index;
    if (ImGui::IsItemDeactivatedAfterEdit() && saves_name_[sl.index] != sl.name) {
      saves_.Rename(sl.index, saves_name_[sl.index]);
      Status(saves_.message);
      saves_read_ = false;
    }
    if (ImGui::IsItemDeactivated()) saves_editing_ = 0;
    ImGui::SameLine(0, 12 * d);
    if (on) {
      ImGui::TextColored(kGood, "ACTIVE: PLAY starts this save");
    } else if (ImGui::Button("SET ACTIVE")) {
      if (saves_.SetActive(sl.index)) SlotsChanged();
      Status(saves_.message);
    }
    ImGui::EndDisabled();
    std::string facts;
    if (!sl.error.empty()) facts = "The save could not be read: " + sl.error + ".";
    else if (!sl.has_save) facts = "No save yet: the game makes it the first time you play this slot.";
    else facts = std::to_string(sl.caws) + " created superstar(s), " + std::to_string(sl.arenas) + " created arena(s), " +
                 std::to_string(sl.logos) + " logo(s).";
    facts += "  Last played: " + (sl.last_played.empty() ? std::string("never") : sl.last_played) + ".";
    ImGui::TextDisabled("%s", facts.c_str());
    if (const std::vector<std::string> missing = saveslots::MissingDlc(sl.needs_dlc, offered); !missing.empty()) {
      std::string t = "Needs DLC this PC does not give the game:";
      for (size_t i = 0; i < missing.size(); ++i) t += (i ? ", " : " ") + saveslots::DlcLabel(missing[i]);
      ImGui::PushStyleColor(ImGuiCol_Text, kWarn);
      ImGui::TextWrapped("%s (the game will say the save needs it).", t.c_str());
      ImGui::PopStyleColor();
    }
    ImGui::BeginDisabled(locked);
    if (ImGui::SmallButton("DUPLICATE")) saves_.Duplicate(sl.index);
    ImGui::SameLine();
    // (S115 main session: EXPORT reads <mods>\music\new, which the MUSIC step rewrites while it converts / adds: one owner at a time)
    ImGui::BeginDisabled(!sl.has_save || MusicBusy());
    if (ImGui::SmallButton("EXPORT...")) {
      const std::wstring name = Widen(saveslots::pc::ExportFileName(sl.name));
      if (const auto f = PickSaveZip(hwnd_, L"Export this save (a .zip you can import on a PC or a phone)", name.c_str()))
        saves_.Export(sl.index, *f);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool armed = saves_.confirm_delete == sl.index;
    if (armed) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.62f, 0.10f, 0.12f, 1));
    if (ImGui::SmallButton(armed ? "CLICK AGAIN TO DELETE" : "DELETE")) {
      if (saves_.Delete(sl.index)) SlotsChanged();
      Status(saves_.message);
    }
    if (armed) ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::PopID();
    ImGui::Separator();
  }

  // IMPORT A SAVE: what the zip holds, the DLC it needs (missing ones marked), the slot it goes into (an occupied one asks again and is
  // backed up first), the busy state while it goes in. Closes itself when the import is done (SavesTick); a failure stays to be read.
  void ImportPopup() {
    if (want_import_popup_) ImGui::OpenPopup("slotimport"), want_import_popup_ = false;
    if (!BeginGameModal("slotimport", "IMPORT A SAVE", 720 * Dpi())) return;
    const float d = Dpi();
    if (saves_.import_zip.empty()) {  // (imported, or cancelled)
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      return;
    }
    const saveslots::ImportInfo& in = saves_.import_info;
    Heading(in.name.empty() ? "(no name)" : in.name.c_str(), 1.1f);
    ImGui::TextDisabled("%s%s", PathStr(saves_.import_zip.filename()).c_str(), in.exported.empty() ? "" : (", exported " + in.exported).c_str());
    ImGui::Text("%d created superstar(s), %d created arena(s), %d logo(s), %d song(s), %d tron(s)", in.caws, in.arenas, in.logos, in.songs, in.trons);
    if (in.needs_dlc.empty()) ImGui::TextDisabled("Needs no DLC.");
    for (const std::string& id : in.needs_dlc) {
      const bool missing = std::find(saves_.import_missing.begin(), saves_.import_missing.end(), id) != saves_.import_missing.end();
      if (missing) ImGui::TextColored(kWarn, "Needs %s: not given to the game on this PC (it will say the save needs it)", saveslots::DlcLabel(id).c_str());
      else ImGui::Text("Needs %s: you have it", saveslots::DlcLabel(id).c_str());
    }
    ImGui::Spacing();
    RefreshSaves();
    std::vector<std::string> names;
    for (int i = 1; i <= saveslots::kMaxSlots; ++i) {
      const saveslots::SlotInfo* sl = saves_.Slot(i);
      names.push_back("Slot " + std::to_string(i) + ": " + (sl && sl->exists ? sl->name : std::string("empty")));
    }
    std::vector<const char*> ptrs;
    for (const std::string& n : names) ptrs.push_back(n.c_str());
    const bool busy = saves_.Busy();
    int pick = std::clamp(saves_.import_to, 1, saveslots::kMaxSlots) - 1;
    ImGui::BeginDisabled(busy);
    ImGui::SetNextItemWidth(420 * d);
    if (ImGui::Combo("Into", &pick, ptrs.data(), int(ptrs.size()))) saves_.import_to = pick + 1, saves_.confirm_import = 0;
    ImGui::EndDisabled();
    if (saves_.import_to == 0) saves_.import_to = pick + 1;  // (no slot free: the player picks the one to replace)
    const saveslots::SlotInfo* target = saves_.Slot(saves_.import_to);
    if (target && target->exists)
      ImGui::TextColored(kWarn, "Slot %d holds %s: it is replaced (a backup of it is kept first).", saves_.import_to, target->name.c_str());
    if (busy) ImGui::TextColored(kWarn, "%s", saves_.message.c_str());
    else if (!saves_.message.empty() && (saves_.message_bad || saves_.confirm_import)) {
      if (saves_.message_bad) BadWrapped(saves_.message);
      else ImGui::TextWrapped("%s", saves_.message.c_str());
    }
    ImGui::Dummy(ImVec2(0, 12 * d));
    const bool asked = saves_.confirm_import != 0 && saves_.confirm_import == saves_.import_to;
    // (S115 main session: IMPORT appends to <mods>\music\new\slots.txt, which the MUSIC step rewrites while it converts / adds: it waits)
    const bool songs_busy = MusicBusy();
    if (songs_busy && !busy) ImGui::TextColored(kWarn, "Waiting for MUSIC to finish converting songs...");
    if (ModalMainButton(asked ? "REPLACE IT" : "IMPORT", !busy && !songs_busy)) saves_.StartImport();
    if (!busy && ModalButton("Cancel")) {
      saves_.CancelImport();
      ImGui::CloseCurrentPopup();
    }
    ImGui::NewLine();
    ImGui::EndPopup();
  }

  // PLAY on a save whose DLC this PC does not offer: say which packs, then PLAY ANYWAY or CANCEL.
  void DlcPopup() {
    if (want_dlc_popup_) ImGui::OpenPopup("slotdlc"), want_dlc_popup_ = false;
    if (!BeginGameModal("slotdlc", "THIS SAVE NEEDS DLC", 660 * Dpi())) return;
    const std::string name = ActiveSlotName();
    ImGui::TextWrapped("%s was saved with downloadable content the game will not get on this start:", name.empty() ? "This save" : name.c_str());
    for (const std::string& id : dlc_pending_missing_) ImGui::BulletText("%s", saveslots::DlcLabel(id).c_str());
    ImGui::TextWrapped("The game will say the save needs it. Add the pack (Settings -> GAME -> downloadable content; USE MY SUPERSTARS "
                       "for imported superstars), or play on without it.");
    ImGui::Dummy(ImVec2(0, 12 * Dpi()));
    if (ModalMainButton("PLAY ANYWAY")) {
      ImGui::CloseCurrentPopup();
      dlc_pending_ = false;
      dlc_ok_for_ = dlc_pending_cmd_.display;
      StartGame(dlc_pending_cmd_, dlc_pending_msg_);
      if (direct_after_precompile_ && game_proc_) {  // a direct / quick start: hidden with the game, as after the precompile
        direct_after_precompile_ = false;
        exit_with_game_ = true;
        ShowWindow(hwnd_, SW_HIDE);
        Log("direct start: the game started after the DLC question");
      }
    } else if (ModalButton("CANCEL")) {
      ImGui::CloseCurrentPopup();
      dlc_pending_ = false, direct_after_precompile_ = false;
    }
    ImGui::NewLine();
    ImGui::EndPopup();
  }

  // The migration failed (Reload): what happened, and that no game starts on the save until it is fixed.
  void SlotsErrorPopup() {
    if (want_slots_error_) ImGui::OpenPopup("sloterr"), want_slots_error_ = false;
    if (!BeginGameModal("sloterr", "YOUR SAVE WAS NOT MOVED", 700 * Dpi())) return;
    if (slots_error_.empty()) {  // (fixed: TRY AGAIN worked)
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      return;
    }
    ImGui::TextWrapped("This version keeps each save in a save slot (the SAVES page). Your save could not be moved or copied into its slot:");
    BadWrapped(slots_error_);
    if (slots_half_moved_)
      ImGui::TextWrapped("Nothing was deleted. The game does not start until this is fixed, so it never opens a half-moved save. Close the "
                         "game if it is running, then TRY AGAIN.");
    else if (slots_root_plays_)  // S115 SAVEMOVEFAIL: the move was put back whole
      ImGui::TextWrapped("Your save is where it was and nothing was deleted. PLAY and every other start use it there, as before save "
                         "slots, and SAVES can export it; the slots stay off until the move works. The launcher tries again at every "
                         "start, or fix the cause above and press TRY AGAIN.");
    else  // (a slot already exists: PLAY starts it)
      ImGui::TextWrapped("The save found in your Save folder is where it was and nothing was deleted. PLAY starts your active save slot "
                         "as before, and SAVES can export the save found. The launcher tries the move again at every start, or fix the "
                         "cause above and press TRY AGAIN.");
    ImGui::Dummy(ImVec2(0, 12 * Dpi()));
    if (ModalMainButton("TRY AGAIN")) Reload();
    if (ModalButton("Open the save folder") && open_folders_)
      ShellExecuteW(hwnd_, L"explore", paths_.save_root.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (ModalButton("Report a problem")) {
      ImGui::CloseCurrentPopup();
      MakeReport();
    }
    if (ModalButton("Close")) ImGui::CloseCurrentPopup();
    ImGui::NewLine();
    ImGui::EndPopup();
  }
