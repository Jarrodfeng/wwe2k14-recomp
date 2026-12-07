
  // ---------------- Logos (Session 25 item 1)
  int logo_del_ = -1;  // S113 LOGODEL: the logo whose DELETE LOGO window is open (a click on a used tile opens it)
  // S113 LOGOSLOTS-F (docs\research\s113\LOGOSLOTS_F.md): just before every start of the game exe that carries the logo slot flag (StartGame,
  // the precompile run, Build previews): the run's count (logo_slots_run.h PrepareLogoSlotsRun: at least the logo file's own; the one-time
  // backup first; the file's own 20 when that backup fails) put on the command line as its one --wwe2k14_logo_slots. A command without the
  // flag (the determinism check, a save of its own) and a harness command (the frozen save mirror) stay as they are. "" or a line for Status.
  std::string LogoSlotsForRun(Command& c) {
    if (c.exe != paths_.game_exe.wstring()) return "";
    const std::string args = Narrow(c.args);
    const int asked = LogoSlotsHighestInArgs(args);
    if (!asked) return "";
    const LogoSlotsRun r = PrepareLogoSlotsRun(BackupRoot(), paths_.user_data, asked);
    if (r.backed_up) Log("logo slots: the save backed up before its first run at " + std::to_string(r.slots) + " logo slots"), logo_loaded_ = false;
    if (LogoSlotsInArgs(args) < asked) Log("logo slots: a lower --wwe2k14_logo_slots in the Extra flags is dropped");
    if (!r.note.empty()) Log("logo slots: " + r.note);
    c.args = Widen(SetLogoSlotsInArgs(args, r.slots)), c.display = SetLogoSlotsInArgs(c.display, r.slots);
    return r.note;
  }
  // (S112 FRAMEIOCLEAR) read once; again after ReadAgain (a page opens, the window comes back, the game closed), the wizard's save step,
  // our own writes and Look again (`force`); it was every 2 s while a page drew
  void RefreshLogos(bool force) {
    if (!force && logo_read_) return;
    logo_read_ = true;
    std::error_code ec;
    const fs::path title = FindTitleDir(paths_.user_data);
    const fs::path file = title.empty() ? fs::path() : title / "00000001" / "00PaintTool.pt" / "SaveData.Dat";
    const auto stamp = file.empty() ? fs::file_time_type{} : fs::last_write_time(file, ec);
    if (!force && logo_loaded_ && title == logo_.title_dir && stamp == logo_stamp_) return;
    logo_ = WithLogoSlots(ReadLogoSave(paths_.user_data), SaveOf(s).logo_slots);  // (S113 LOGOSLOTS-F: the save as a game at the setting sees it; S115 SLOTPC: the slot's count)
    logo_stamp_ = stamp, logo_loaded_ = true;
    for (auto*& t : logo_tex_) ReleaseLater(t), t = nullptr;
    logo_tex_.assign(logo_.slots.size(), nullptr);
    for (size_t i = 0; i < logo_.slots.size(); ++i) {
      const auto& sl = logo_.slots[i];
      if (sl.used && !sl.rgba.empty()) logo_tex_[i] = MakeTexture(sl.rgba, sl.w, sl.h);
    }
    backups_ = ListBackups(logo_.title_dir);
  }

  ID3D11ShaderResourceView* PngTexture(const fs::path& p, int* w = nullptr, int* h = nullptr) {
    auto it = png_tex_.find(p);
    if (it == png_tex_.end()) {
      PngTex t;
      FILE* fp = _wfopen(p.c_str(), L"rb");
      int n = 0;
      if (fp) {
        if (unsigned char* px = stbi_load_from_file(fp, &t.w, &t.h, &n, 4)) {
          t.srv = MakeTexture(std::vector<uint8_t>(px, px + size_t(t.w) * t.h * 4), t.w, t.h);
          stbi_image_free(px);
        }
        fclose(fp);
      }
      it = png_tex_.emplace(p, t).first;
    }
    if (w) *w = it->second.w;
    if (h) *h = it->second.h;
    return it->second.srv;
  }

  // A picture fitted into [a, b] over a checkerboard (transparency shows).
  void DrawPicture(ImDrawList* dl, ID3D11ShaderResourceView* srv, int w, int h, ImVec2 a, ImVec2 b) {
    Checker(dl, a, b, 8 * Dpi());
    if (!srv || w <= 0 || h <= 0) return;
    const float bw = b.x - a.x, bh = b.y - a.y, aspect = float(w) / float(h);
    const float iw = aspect >= bw / bh ? bw : bh * aspect, ih = aspect >= bw / bh ? bw / aspect : bh;
    const ImVec2 i0(a.x + (bw - iw) / 2, a.y + (bh - ih) / 2);
    dl->AddImage(ImTextureRef(reinterpret_cast<ImTextureID>(srv)), i0, ImVec2(i0.x + iw, i0.y + ih));
  }

  void LogosTab() {
    RefreshLogos(false);
    const float dpi = Dpi(), right_w = 430 * dpi;
    if (!logo_.save_exists) {
      ImGui::Dummy(ImVec2(0, 20 * dpi));
      Heading("No save found", 1.2f);
      ImGui::TextWrapped("Start the game once to create your save, then come back. (Play, go past the title screen; "
                         "the game makes its save the first time.)");
      ImGui::TextDisabled("Looked in: %s", PathStr(paths_.user_data).c_str());
      if (ImGui::Button("Look again")) RefreshLogos(true);
      return;
    }
    Note("Your own pictures as real Create-a-Logo logos, written into your save the way the game saves logos you paint "
         "yourself, so you can use them on attires, signs and the rest. Your save holds up to 100 logos (the game's own 20, five times over).");
    // Left: the slots as the game shows them (pages of 2 x 5: 2 pages at the game's 20, 10 at 100; S113 LOGOSLOTS-F).
    ImGui::BeginChild("slots", ImVec2(-right_w - 8, -ImGui::GetFrameHeightWithSpacing() * 1.2f), ImGuiChildFlags_Borders);
    if (!logo_.error.empty()) ImGui::TextColored(kBad, "%s", logo_.error.c_str());
    const float avail = ImGui::GetContentRegionAvail().x, gap = 8 * dpi;
    const float tile = std::min(120 * dpi, (avail - gap * 4) / 5);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int slot_count = int(logo_.slots.size()), pages = (slot_count + 9) / 10;
    for (int page = 0; page < pages; ++page) {
      ImGui::TextDisabled("Page %d", page + 1);
      for (int k = 0; k < 10 && page * 10 + k < slot_count; ++k) {
        const int i = page * 10 + k;
        if (k % 5) ImGui::SameLine(0, gap);
        const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + tile, a.y + tile);
        ImGui::PushID(i);
        const bool clicked = ImGui::InvisibleButton("##slot", ImVec2(tile, tile + ImGui::GetTextLineHeight()));
        ImGui::PopID();
        if (clicked && logo_.slots[size_t(i)].used) logo_del_ = i, ImGui::OpenPopup("logodel");
        const auto& sl = logo_.slots[size_t(i)];
        if (sl.used) {
          DrawPicture(dl, logo_tex_[size_t(i)], sl.w, sl.h, a, b);
          if (ImGui::IsItemHovered()) ImGui::SetTooltip("Slot %d: %dx%d, saved %s UTC. Click to see it larger or delete it.", i + 1, sl.w, sl.h, sl.date.c_str());
        } else {
          dl->AddRectFilled(a, b, IM_COL32(24, 26, 32, 255), 4 * dpi);
          const char* t = "free";
          const ImVec2 ts = ImGui::CalcTextSize(t);
          dl->AddText(ImVec2(a.x + (tile - ts.x) / 2, a.y + (tile - ts.y) / 2), IM_COL32(90, 95, 110, 255), t);
        }
        dl->AddRect(a, b, sl.used ? IM_COL32(140, 145, 160, 255) : IM_COL32(60, 64, 76, 255), 4 * dpi);
        char lab[32];
        std::snprintf(lab, sizeof(lab), sl.used ? "%d  %dx%d" : "%d", i + 1, sl.w, sl.h);
        dl->AddText(ImVec2(a.x + 2, b.y + 1), ImGui::GetColorU32(ImGuiCol_TextDisabled), lab);
      }
      ImGui::Spacing();
    }
    // S113 LOGODEL: the clicked logo larger, with DELETE LOGO (the window is the confirm: a click on the tile, then DELETE LOGO).
    if (ImGui::BeginPopupModal("logodel", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      if (logo_del_ >= 0 && logo_del_ < int(logo_.slots.size()) && logo_.slots[size_t(logo_del_)].used) {
        const auto& sl = logo_.slots[size_t(logo_del_)];
        const float side = 256 * dpi;
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(side, side));
        DrawPicture(ImGui::GetWindowDrawList(), logo_tex_[size_t(logo_del_)], sl.w, sl.h, a, ImVec2(a.x + side, a.y + side));
        ImGui::Text("Logo %d  %dx%d  saved %s UTC", logo_del_ + 1, sl.w, sl.h, sl.date.c_str());
        ImGui::TextDisabled("DELETE LOGO frees this slot only: the other logos keep their places.\n"
                            "It is deleted for good; your save is backed up first (Backups, right).");
        if (game_proc_ != nullptr) ImGui::TextColored(kWarn, "Close the game first: the logo is deleted from its save.");
        ImGui::BeginDisabled(game_proc_ != nullptr);
        if (ImGui::Button("DELETE LOGO")) StartLogoDelete(logo_del_), ImGui::CloseCurrentPopup();
        ImGui::EndDisabled();
        ImGui::SameLine();
      }
      if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::SameLine();

    // Right: import and backups.
    ImGui::BeginChild("logoside", ImVec2(right_w, -ImGui::GetFrameHeightWithSpacing() * 1.2f), ImGuiChildFlags_Borders);
    ImGui::SeparatorText("Import pictures");
    {
      if (ImGui::Button("Add PNG pictures...", ImVec2(-1, 0)))
        for (auto& f : PickPngs(hwnd_)) AddLogoPick(f);
      // Session 53 (a playtester's request): the logo's size, the game's own SELECT CANVAS SIZE choice.
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Logo size:");
      ImGui::SameLine();
      ImGui::RadioButton("256x256", &s.logo_size, 256);
      ImGui::SameLine();
      ImGui::RadioButton("128x128", &s.logo_size, 128);
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("A smaller logo: the game's 128x128 canvas (the size its own editor offers first).");
      if (logo_picks_.empty()) {
        Note("Any PNG works; it goes inside the square logo at its own shape, see-through around it.");
      } else {
        // The selected picture, as it goes into the save (fitted inside the square at its own shape: logo_fit.h ContainBox).
        if (logo_pick_sel_ >= int(logo_picks_.size())) logo_pick_sel_ = 0;
        const fs::path& cur = logo_picks_[size_t(logo_pick_sel_)];
        int w = 0, h = 0;
        ID3D11ShaderResourceView* srv = PngTexture(cur, &w, &h);
        const float side = std::min(256 * dpi, ImGui::GetContentRegionAvail().x);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(side, side));
        // The logo is square: the picture goes inside it at its own shape (logo_write.h LoadLogoPicture, logo_fit.h ContainBox).
        Checker(ImGui::GetWindowDrawList(), a, ImVec2(a.x + side, a.y + side), 8 * dpi);
        if (srv) {
          const int n = s.logo_size == 128 ? 128 : 256;
          const wwe2k14::logo_fit::Box b = wwe2k14::logo_fit::ContainBox(w, h, n, n);
          const float k = side / float(n);
          ImGui::GetWindowDrawList()->AddImage(ImTextureRef(reinterpret_cast<ImTextureID>(srv)), ImVec2(a.x + b.x * k, a.y + b.y * k),
                                               ImVec2(a.x + (b.x + b.w) * k, a.y + (b.y + b.h) * k));
        } else {
          ImGui::TextColored(kBad, "Can't read this PNG");
        }
        for (size_t i = 0; i < logo_picks_.size(); ++i) {
          ImGui::PushID(int(i));
          if (ImGui::SmallButton("x")) {
            logo_picks_.erase(logo_picks_.begin() + std::ptrdiff_t(i));
            ImGui::PopID();
            break;
          }
          ImGui::SameLine();
          if (ImGui::Selectable(PathStr(logo_picks_[i].filename()).c_str(), int(i) == logo_pick_sel_)) logo_pick_sel_ = int(i);
          ImGui::PopID();
        }
      }
      const int free = logo_.Free();
      ImGui::Text("%d free slot(s).", free);
      ImGui::BeginDisabled(logo_picks_.empty() || int(logo_picks_.size()) > free || !logo_.logos_file || game_proc_ != nullptr);
      char lab[64];
      std::snprintf(lab, sizeof(lab), "Import %zu logo(s)", logo_picks_.size());
      if (BigButton(lab, ImVec2(-1, 40 * dpi))) StartLogoImport();
      ImGui::EndDisabled();
      if (!logo_.logos_file) ImGui::TextColored(kWarn, "%s", kNoLogoFileText);
      else if (game_proc_ != nullptr) ImGui::TextColored(kWarn, "Close the game first: the logos go into its save.");
      Note("Your save is backed up first, then each logo is written straight into a free slot of your save, as the game "
           "saves its own (no game run; the game must be closed). Transparency is kept. The game allows at most 2 "
           "different 256x256 logos on one custom superstar.");
    }
    if (!logo_result_.empty()) {
      ImGui::Spacing();
      ImGui::TextWrapped("%s", logo_result_.c_str());
    }

    ImGui::SeparatorText("Backups");
    Note("Before every import or DELETE LOGO, and before the first game at 100 logo slots, the launcher copies your whole save (logos "
         "and custom superstars). The last 10 are kept.");
    Note("An older version of the recomp or a 360 cannot open a 100-slot logo file (it can crash at start): to go back, restore the "
         "\"before 100 logo slots\" backup.");
    if (backups_.empty()) ImGui::TextDisabled("No backups yet.");
    ImGui::BeginChild("bk", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 5.5f), ImGuiChildFlags_Borders);
    for (size_t i = 0; i < backups_.size(); ++i)
      if (ImGui::Selectable(backups_[i].label.c_str(), int(i) == backup_sel_)) backup_sel_ = int(i);
    ImGui::EndChild();
    ImGui::BeginDisabled(backup_sel_ < 0 || backup_sel_ >= int(backups_.size()) || game_proc_ != nullptr);
    if (ImGui::Button("Restore...")) ImGui::OpenPopup("restore");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(game_proc_ != nullptr);
    if (ImGui::Button("Back up now")) DoBackup("by hand");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Open folder")) {
      std::error_code ec;
      fs::create_directories(BackupRoot(), ec);
      ShellExecuteW(hwnd_, L"explore", BackupRoot().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    if (ImGui::BeginPopupModal("restore", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      if (backup_sel_ >= 0 && backup_sel_ < int(backups_.size())) {
        ImGui::Text("Put this save back?\n  %s", backups_[size_t(backup_sel_)].label.c_str());
        ImGui::TextDisabled("Logos AND custom superstars go back to that moment. Your current save is backed up first.");
        if (ImGui::Button("Restore")) DoRestore(backup_sel_), ImGui::CloseCurrentPopup();
        ImGui::SameLine();
      }
      if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::TextDisabled("Save: %s", logo_.title_dir.empty() ? "-" : PathStr(logo_.title_dir).c_str());
  }

  void AddLogoPick(const fs::path& f) {
    if (std::find(logo_picks_.begin(), logo_picks_.end(), f) == logo_picks_.end()) logo_picks_.push_back(f);
  }

  void DoBackup(const std::string& why) {
    RefreshLogos(true);
    const std::string err = MakeBackup(logo_.title_dir, why);
    backups_ = ListBackups(logo_.title_dir);
    Status(err.empty() ? "Save backed up" : "Backup: " + err);
  }

  void DoRestore(int index) {
    if (GameRunning()) {
      Status("Close the game first, then restore");
      return;
    }
    RefreshLogos(true);
    if (index < 0 || index >= int(backups_.size())) return;
    const std::string err = RestoreBackup(backups_[size_t(index)], logo_.title_dir);
    Status(err.empty() ? "Restored the save from " + backups_[size_t(index)].label + " (checked: identical)"
                       : "Restore: " + err);
    Log("restore: " + (err.empty() ? std::string("ok, byte-for-byte identical") : err));
    RefreshLogos(true);
  }

  // S113 LOGOWRITE: the picked pictures written straight into free slots of the save (logo_write.h WriteLogosSafely: the save checked as
  // the game checks it, backed up, written, read back and checked again, the backup put back on a failure). No game run; the game must be
  // closed (it holds the logo file while it runs and its next save would rewrite it).
  void StartLogoImport() {
    if (GameRunning() || game_proc_ != nullptr) {
      logo_result_ = "Close the game first: the logos are written into its save, which it holds while it runs.";
      return;
    }
    if (saves_.Busy()) {  // S115 SLOTPC review: an export / import / duplicate reads or replaces the slots (one worker per root)
      logo_result_ = "Wait for the save export / import / duplicate (SAVES) to finish: it reads or replaces the save these logos go into.";
      return;
    }
    RefreshLogos(true);
    if (!logo_.save_exists) return;
    if (!logo_.logos_file) {
      logo_result_ = kNoLogoFileText;
      return;
    }
    if (!logo_.error.empty()) {
      logo_result_ = "Can't read your logo save (" + logo_.error + "); nothing was changed.";
      return;
    }
    std::string err;
    std::vector<LogoJob> jobs = PlanLogoJobs(logo_, logo_picks_, err, s.logo_size);
    if (!logo_forced_.empty() && !jobs.empty()) {  // automation: the slots given with --logo-add PNG@SLOT
      for (auto& j : jobs)
        if (auto it = logo_forced_.find(j.png); it != logo_forced_.end()) j.slot = it->second;
      bool taken = false;
      for (const auto& j : jobs) taken = taken || j.slot < 0 || j.slot >= int(logo_.slots.size()) || logo_.slots[size_t(j.slot)].used;
      if (taken) jobs.clear(), err = "a forced slot is not free";
    }
    if (jobs.empty()) {
      logo_result_ = err.empty() ? "Nothing to import." : err;
      return;
    }
    std::vector<LogoPicture> pics;
    std::string bad;
    for (const LogoJob& j : jobs) {
      LogoPicture p;
      p.slot = j.slot, p.size = j.size, p.from = j.png;
      std::string e;
      if (LoadLogoPicture(j.png, j.size, p.rgba, e)) pics.push_back(std::move(p));
      else bad += PathStr(j.png.filename()) + ": " + e + "\n";
    }
    if (!bad.empty()) {
      logo_result_ = "Not imported (nothing was changed):\n" + bad;
      return;
    }
    const LogoWriteResult r = WriteLogosSafely(BackupRoot(), logo_, pics, std::time(nullptr), 0, SaveOf(s).logo_slots);  // (a full file grows to the slot's count)
    logo_result_ = r.ok ? std::to_string(r.written) + " logo(s) imported into your save.\n" + r.detail : r.detail;
    Log("logo import: " + logo_result_);
    if (r.ok) logo_picks_.clear(), logo_pick_sel_ = 0;
    RefreshLogos(true);
    backups_ = ListBackups(logo_.title_dir);
    Status(r.ok ? "Logos imported into your save" : "Logo import: see the Logos page");
  }

  // S113 LOGODEL (docs\research\s113\LOGODEL.md): DELETE LOGO. The slot is freed in place as the game's own delete frees it (logo_write.h
  // DeleteLogosSafely: the save checked, backed up, written, read back and checked, the backup put back on a failure); every other logo keeps
  // its slot. The game must be closed.
  void StartLogoDelete(int slot) {
    if (GameRunning() || game_proc_ != nullptr) {
      logo_result_ = "Close the game first: the logo is deleted from its save, which it holds while it runs.";
      return;
    }
    RefreshLogos(true);
    if (slot < 0 || slot >= int(logo_.slots.size()) || !logo_.slots[size_t(slot)].used) return;
    const LogoWriteResult r = DeleteLogosSafely(BackupRoot(), logo_, {slot}, std::time(nullptr));
    logo_result_ = r.detail;
    Log("logo delete: " + logo_result_);
    RefreshLogos(true);
    backups_ = ListBackups(logo_.title_dir);
    Status(r.ok ? "Logo " + std::to_string(slot + 1) + " deleted; the other logos keep their places" : std::string("Logo delete: see the Logos page"));
  }

