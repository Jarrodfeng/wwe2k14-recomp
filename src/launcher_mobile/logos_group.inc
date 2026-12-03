  // ================================================================ S113 ANDLOGO (docs\research\s113\ANDLOGO.md): LOGOS on the MODS page.
  // Included inside class App (mobile_main.cpp). The PC launcher's Mods -> Logos (src\launcher\app\logos.inc) on the phone, through the SAME
  // import code: S113 LOGOWRITE (docs\research\s113\LOGOWRITE.md) writes each picture straight into a free slot of the Create-a-Logo save
  // (src\launcher\logo_write.h: the save backed up first, read back and checked as the game checks it, the backup put back on a failure);
  // no game run. Jarrod 2026-12-02: "a three column representation of these with expanding rows in the launcher. Tapping a box gives you a
  // little expanded lightbox preview, which you can simply get out of by tapping outside of. Backups of these in their original file format
  // would exist in the new user folder."
  // Files: the picks wait in <files>/logo_import (LauncherActivity copyLogos: pick<ms>_<kk>.png = the picture the launcher writes, made by
  // Android's decoder; pick<ms>_<kk>.orig.<ext> = the picked file's own bytes); the save backups in <files>/logo_backups (the newest 10 of
  // the save, the PC's rule); once a logo is written its picked file is kept as <user folder>/logos/2K14_LOGO<slot>.<ext> (logo_originals.h).
  fs::path LogoStageDir() const { return files_ / "logo_import"; }
  fs::path LogoKeepPath() const { return files_ / "logo_originals_todo.txt"; }     // originals still to copy into the player's folder
  fs::path LogoPrintsPath() const { return files_ / "logo_originals_prints.txt"; }  // each slot's imported picture (logo_originals::Print)
  fs::path LogoBackupRoot() const { return files_ / "logo_backups"; }
  fs::path LogoOriginalsDir() const { return uf_.root / "logos"; }  // (UserFolder.java item "logos": moves with the player's folder)

  launcher::LogoSave lg_save_;
  std::vector<Texture> lg_tex_;  // one per slot of lg_save_ (S113 LOGOSLOTS-F: 20 or 100)
  std::string lg_stamp_;  // the save folder + 00PaintTool.pt's time that lg_save_ was read at
  bool lg_loaded_ = false;
  std::chrono::steady_clock::time_point lg_checked_{};
  std::vector<fs::path> lg_picks_;               // the staged pictures, oldest first
  std::map<std::string, Texture> lg_pick_tex_;   // their thumbnails (256x256, fitted inside as they go into the save); a null texture = unreadable
  int lg_size_ = 256;              // the game's SELECT CANVAS SIZE choice (the PC's Logo size)
  int lg_box_ = -1;                // the lightbox: a slot (0 .. slots - 1), or kLgPick + a pick's index; -1 = closed
  static constexpr int kLgPick = 1000;  // (S113 LOGOSLOTS-F: above every slot, a file holds at most launcher::kLogoSlotsMax)
  int lg_box_frame_ = -1;          // the frame it opened on (that tap's release must not close it)
  fs::path lg_box_orig_;           // the slot's kept original, if any
  std::string lg_result_;          // the last import's result (the PC's logo_result_)
  std::vector<launcher::Backup> lg_backups_;
  int lg_restore_confirm_ = -1;
  int lg_del_confirm_ = -1;  // S113 LOGODEL: the slot whose DELETE LOGO was tapped once (a second tap deletes)
  int lg_delete_ = -1;       // the slot to delete at the next LOGOS draw (before any of that frame's textures are used)

  // The save's logos (read again only when 00PaintTool.pt or the save folder changed), the staged picks and the originals' queue. force =
  // read the save now.
  void LogoRefresh(bool force) {
    if (!force && lg_loaded_ && lg_checked_.time_since_epoch().count() != 0) return;  // S112 LAUNCHOPT: no clock (ModsReadAgain resets it)
    lg_checked_ = std::chrono::steady_clock::now();
    LogoReadSave(force);
  }
  void LogoReadSave(bool force) {
    std::error_code ec;
    LogoScanPicks();
    const fs::path title = launcher::FindTitleDir(SaveDir());
    const fs::path file = title.empty() ? fs::path() : title / "00000001" / "00PaintTool.pt" / "SaveData.Dat";
    const auto t = file.empty() ? fs::file_time_type{} : fs::last_write_time(file, ec);
    const std::string stamp = U8(title) + "|" + std::to_string((long long)t.time_since_epoch().count());
    if (!force && lg_loaded_ && stamp == lg_stamp_) return;
    lg_save_ = launcher::WithLogoSlots(launcher::ReadLogoSave(SaveDir()), s_.logo_slots);  // (S113 LOGOSLOTS-F: as a game at the setting sees it)
    lg_stamp_ = stamp, lg_loaded_ = true;
    for (size_t i = lg_save_.slots.size(); i < lg_tex_.size(); ++i) lg_tex_[i].Reset();  // (a Texture frees nothing by itself)
    lg_tex_.resize(lg_save_.slots.size());
    for (size_t i = 0; i < lg_save_.slots.size(); ++i) {
      const launcher::LogoSlot& sl = lg_save_.slots[i];
      if (sl.used && !sl.rgba.empty()) SetPixels(renderer_, lg_tex_[i], sl.rgba, sl.w, sl.h, SDL_BLENDMODE_BLEND);
      else lg_tex_[i].Reset();
    }
    lg_backups_ = launcher::ListBackupsIn(LogoBackupRoot(), lg_save_.title_dir);
    LogoKeepOriginals();
  }
  void LogoScanPicks() {
    std::vector<fs::path> picks;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(LogoStageDir(), ec)) {
      const std::string n = U8(e.path().filename());
      if (e.is_regular_file(ec) && n.rfind("pick", 0) == 0 && n.size() > 8 && n.compare(n.size() - 4, 4, ".png") == 0 &&
          n.find(".orig.") == std::string::npos)
        picks.push_back(e.path());
    }
    std::sort(picks.begin(), picks.end());
    if (picks == lg_picks_) return;
    lg_picks_ = picks;
    for (auto it = lg_pick_tex_.begin(); it != lg_pick_tex_.end();) {  // (a pick that is gone takes its thumbnail with it)
      if (std::find(picks.begin(), picks.end(), fs::u8path(it->first)) == picks.end()) it->second.Reset(), it = lg_pick_tex_.erase(it);
      else ++it;
    }
  }
  // pick<ms>_<kk>.png -> its picked file pick<ms>_<kk>.orig.<ext> (empty: none)
  fs::path LogoOrigOf(const fs::path& png) const {
    const std::string base = U8(png.stem()) + ".orig.";
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(png.parent_path(), ec))
      if (U8(e.path().filename()).rfind(base, 0) == 0) return e.path();
    return {};
  }
  const Texture* LogoPickTexture(const fs::path& png) {
    const std::string key = U8(png);
    auto it = lg_pick_tex_.find(key);
    if (it == lg_pick_tex_.end()) {
      Texture t;
      std::ifstream in(png, std::ios::binary);
      const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      int w = 0, h = 0, n = 0;
      if (!bytes.empty())
        if (unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4)) {
          // The picture fitted inside the square at its own shape, as it goes into the save (logo_fit.h FitContain; logo_write.h).
          t = MakeTexture(renderer_, wwe2k14::logo_fit::FitContain(px, w, h, 256, 256), 256, 256);
          stbi_image_free(px);
        }
      it = lg_pick_tex_.emplace(key, t).first;
    }
    return it->second.tex ? &it->second : nullptr;
  }
  // DeviceReset: the textures are gone with the GL context; the save's are made again at the next LOGOS draw, the picks' when drawn.
  void LogoTexturesReset() {
    for (Texture& t : lg_tex_) t.Reset();
    for (auto& kv : lg_pick_tex_) kv.second.Reset();
    lg_pick_tex_.clear();
    lg_loaded_ = false;
  }

  // ---- the grid
  void LogoChecker(ImDrawList* dl, ImVec2 a, ImVec2 b, float cell) {  // (transparency shows, as on the PC page)
    dl->AddRectFilled(a, b, IM_COL32(58, 60, 68, 255));
    int row = 0;
    for (float y = a.y; y < b.y; y += cell, ++row)
      for (float x = a.x + float(row % 2) * cell; x < b.x; x += 2 * cell)
        dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cell, b.x), std::min(y + cell, b.y)), IM_COL32(84, 87, 96, 255));
  }
  // One box of the grid: the picture over a checkerboard, a label under it. True when tapped (not when a drag scrolled over it).
  bool LogoTile(const char* id, const Texture* tex, float side, const char* label, bool waiting) {
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + side, a.y + side);
    const bool tap = ImGui::InvisibleButton(id, ImVec2(side, side + ImGui::GetTextLineHeight() + D(6))) && !drag_cancelled_;
    if (!ImGui::IsItemVisible()) return tap;  // S112 LAUNCHOPT: off screen: no checkerboard (~100 rects a tile), picture or label
    const bool held = ImGui::IsItemActive() && !drag_cancelled_;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    LogoChecker(dl, a, b, D(8));
    if (tex) dl->AddImage(tex->Ref(), a, b);
    dl->AddRect(a, b, held ? kMenuRed : waiting ? IM_COL32(235, 70, 70, 200) : IM_COL32(140, 145, 160, 255), D(3), 0, held ? D(3) : D(1.5f));
    dl->AddText(ImVec2(a.x + D(2), b.y + D(2)), ImGui::GetColorU32(kDim), label);
    return tap;
  }
  // Three columns; a row is added for every three (Jarrod: "a three column representation of these with expanding rows").
  template <class TileFn>
  void LogoGrid(int count, TileFn tile) {
    const float gap = D(8), side = std::floor((ImGui::GetContentRegionAvail().x - 2 * gap) / 3);
    for (int k = 0; k < count; ++k) {
      if (k % 3) ImGui::SameLine(0, gap);
      tile(k, side);
    }
    if (count > 0) ImGui::Dummy(ImVec2(0, D(4)));
  }
  void LogoOpenBox(int box) {
    lg_box_ = box, lg_box_frame_ = ImGui::GetFrameCount();
    lg_box_orig_.clear();
    lg_del_confirm_ = -1;
    if (box >= 0 && box < int(lg_save_.slots.size())) {  // (named only while the slot holds the picture its original was kept for)
      const launcher::LogoSlot& sl = lg_save_.slots[size_t(box)];
      lg_box_orig_ = logo_originals::FindFor(LogoOriginalsDir(), LogoPrintsPath(), box + 1, logo_originals::Print(sl.rgba, sl.w, sl.h));
    }
  }

  void LogosGroup() {
    if (lg_delete_ >= 0) {
      const int d = lg_delete_;
      lg_delete_ = -1;
      LogoDelete(d);
    }
    LogoRefresh(false);
    GroupTitle("LOGOS");
    Note("Your own pictures as real Create-a-Logo logos, written into your save the way the game saves logos you paint yourself, so they "
         "go on attires, signs and the rest. Your save holds up to 100 logos (the game's own 20, five times over). Tap a logo to see it larger.");
    if (!lg_save_.save_exists) {
      Note("No save yet. Play once, past the title screen, so the game makes its save, then come back.");
      return;
    }
    if (!lg_save_.error.empty()) ImGui::TextColored(kBad, "%s", lg_save_.error.c_str());
    {
      char head[64];
      const int all = int(lg_save_.slots.size());
      std::snprintf(head, sizeof head, "%d of %d logo slots used", all - lg_save_.Free(), all);
      Note(head);
    }
    std::vector<int> used;
    for (int i = 0; i < int(lg_save_.slots.size()); ++i)
      if (lg_save_.slots[size_t(i)].used) used.push_back(i);
    LogoGrid(int(used.size()), [&](int k, float side) {
      const int i = used[size_t(k)];
      const launcher::LogoSlot& sl = lg_save_.slots[size_t(i)];
      char id[16], lab[32];
      std::snprintf(id, sizeof id, "##lgs%d", i);
      std::snprintf(lab, sizeof lab, "%d  %dx%d", i + 1, sl.w, sl.h);
      if (LogoTile(id, lg_tex_[size_t(i)].tex ? &lg_tex_[size_t(i)] : nullptr, side, lab, false)) LogoOpenBox(i);
    });
    if (Button("ADD PICTURES", !FolderChanging())) {
      std::error_code ec;
      fs::create_directories(LogoStageDir(), ec);
      platform::PickLogos(LogoStageDir());
    }
    Note("Any picture the phone can open (JPEG, PNG, WebP, HEIC ...). It goes inside the square logo at its own shape, see-through around "
         "it. Once "
         "a logo is in the game, your file is kept as it was in the logos folder of your files folder, named 2K14_LOGO and the logo's number.");
    if (!lg_picks_.empty()) {
      Note("Waiting to import (tap one to see it or take it off the list):");
      LogoGrid(int(lg_picks_.size()), [&](int k, float side) {
        char id[16], lab[24];
        std::snprintf(id, sizeof id, "##lgp%d", k);
        std::snprintf(lab, sizeof lab, "NEW %d", k + 1);
        if (LogoTile(id, LogoPickTexture(lg_picks_[size_t(k)]), side, lab, true)) LogoOpenBox(kLgPick + k);
      });
      if (Choice("256 X 256", lg_size_ == 256, "The game's high-resolution logo. A superstar can wear 2 different ones at most.")) lg_size_ = 256;
      if (Choice("128 X 128", lg_size_ == 128, "The smaller canvas (the size the game's own editor offers first).")) lg_size_ = 128;
      const int free = lg_save_.Free();
      char lab[48];
      std::snprintf(lab, sizeof lab, "IMPORT %d LOGO%s", int(lg_picks_.size()), lg_picks_.size() == 1 ? "" : "S");
      if (Button(lab, lg_save_.logos_file && int(lg_picks_.size()) <= free && !platform::GameAlive() && !TronZipRunning() && !FolderChanging()))
        LogoStartImport();
      if (!lg_save_.logos_file) Note(launcher::kNoLogoFileText);
      else if (platform::GameAlive()) Note("The game is running: close it first, the logos go into its save.");
      if (int(lg_picks_.size()) > free) Note(("Only " + std::to_string(free) + " free logo slot(s): take some off the list first.").c_str());
      Note("Your save is backed up first, then each logo is written straight into a free slot of your save, as the game saves its own: "
           "no game run, it takes a moment. The game must be closed. Transparency is kept.");
    }
    if (!lg_result_.empty()) Note(lg_result_.c_str());
    GroupTitle("LOGO SAVE BACKUPS");
    Note("Before every import or DELETE LOGO, and before the first game at 100 logo slots, the launcher copies your whole save (logos and "
         "custom superstars). The last 10 are kept.");
    Note("An older version of the recomp or a 360 cannot open a 100-slot logo file (it can crash at start): to go back, restore the "
         "\"before 100 logo slots\" backup.");
    if (lg_backups_.empty()) Note("No backups yet.");
    for (size_t i = 0; i < lg_backups_.size(); ++i) {
      ImGui::PushID(int(i));
      const std::string& l = lg_backups_[i].label;
      if (lg_restore_confirm_ == int(i)) {
        if (Button("TAP AGAIN TO RESTORE")) LogoRestore(int(i));
        if (Button("CANCEL")) lg_restore_confirm_ = -1;
      } else if (Button(("RESTORE " + l.substr(0, 19)).c_str(), !platform::GameAlive())) {
        lg_restore_confirm_ = int(i);
      }
      ImGui::PopID();
    }
    if (Button("BACK UP THE SAVE NOW", !platform::GameAlive())) {
      LogoRefresh(true);
      const std::string e = launcher::MakeBackupIn(LogoBackupRoot(), lg_save_.title_dir, "by hand");
      lg_backups_ = launcher::ListBackupsIn(LogoBackupRoot(), lg_save_.title_dir);
      ShowToast(e.empty() ? std::string("Save backed up") : "Backup: " + e);
    }
    if (!lg_backups_.empty()) Note("A restore puts back logos AND custom superstars as they were then. Your current save is backed up first.");
  }

  // ---- the lightbox (Frame, after the page): the tapped logo larger, centred, over the dimmed launcher; a tap outside it (or Back) closes it.
  void LogoLightbox(ImVec2 size) {
    if (lg_box_ < 0) return;
    const bool pick = lg_box_ >= kLgPick;
    const int pi = lg_box_ - kLgPick;
    if (pick ? pi >= int(lg_picks_.size()) : (lg_box_ >= int(lg_save_.slots.size()) || !lg_save_.slots[size_t(lg_box_)].used)) {
      lg_box_ = -1;
      return;
    }
    const Texture* tex = pick ? LogoPickTexture(lg_picks_[size_t(pi)]) : (lg_tex_[size_t(lg_box_)].tex ? &lg_tex_[size_t(lg_box_)] : nullptr);
    std::string l1, l2;
    if (pick) {
      const std::string ext = U8(LogoOrigOf(lg_picks_[size_t(pi)]).extension());
      l1 = "Waiting to import, as " + std::to_string(lg_size_) + "x" + std::to_string(lg_size_);
      l2 = ext.size() > 1 ? "Your file (" + ext.substr(1) + ") is kept once it is in the game" : std::string();
    } else {
      const launcher::LogoSlot& sl = lg_save_.slots[size_t(lg_box_)];
      l1 = "Logo " + std::to_string(lg_box_ + 1) + "  " + std::to_string(sl.w) + "x" + std::to_string(sl.h) + "  saved " + sl.date + " UTC";
      l2 = lg_box_orig_.empty() ? std::string("Made in the game (no picked file kept)") : "Your file: logos/" + U8(lg_box_orig_.filename());
      if (platform::GameAlive()) l2 = "The game is running: close it to delete this logo";
      else if (lg_del_confirm_ == lg_box_) l2 = "Deleted for good (the save is backed up first). The other logos keep their places.";
    }
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0.78f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##logobox", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    const float lh = ImGui::GetTextLineHeightWithSpacing(), button_h = D(56);
    const float room_w = safe_max_.x - safe_min_.x - D(48), room_h = safe_max_.y - safe_min_.y - D(48) - D(24) - lh * 2 - button_h;
    const float side = std::max(D(64), std::min(std::min(room_w, room_h), D(512)));
    const float pw = side + D(24), ph = side + D(24) + lh * 2 + button_h;
    const ImVec2 c((safe_min_.x + safe_max_.x) / 2, (safe_min_.y + safe_max_.y) / 2);
    const ImVec2 p0(c.x - pw / 2, c.y - ph / 2), p1(c.x + pw / 2, c.y + ph / 2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(16, 16, 20, 250), D(6));
    dl->AddRect(p0, p1, kMenuRed, D(6), 0, D(1.5f));
    const ImVec2 a(p0.x + D(12), p0.y + D(12)), b(a.x + side, a.y + side);
    LogoChecker(dl, a, b, D(12));
    if (tex) dl->AddImage(tex->Ref(), a, b);
    dl->PushClipRect(p0, p1, true);
    dl->AddText(ImVec2(a.x, b.y + D(6)), IM_COL32_WHITE, l1.c_str());
    dl->AddText(ImVec2(a.x, b.y + D(6) + lh), ImGui::GetColorU32(kDim), l2.c_str());
    dl->PopClipRect();
    if (pick) {
      ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + D(10) + lh * 2));
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.11f, 0.13f, 1));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.55f, 0.11f, 0.13f, 1));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75f, 0.15f, 0.18f, 1));
      if (ImGui::Button("TAKE IT OFF THE LIST", ImVec2(side, D(48)))) {
        std::error_code ec;
        const fs::path png = lg_picks_[size_t(pi)], orig = LogoOrigOf(png);
        fs::remove(png, ec);
        if (!orig.empty()) fs::remove(orig, ec);
        Log("logos: %s taken off the list", U8(png.filename()).c_str());
        lg_box_ = -1;
        LogoScanPicks();
      }
      ImGui::PopStyleColor(3);
    } else {  // S113 LOGODEL: DELETE LOGO frees this slot in place (LogoDelete); the second tap deletes
      ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + D(10) + lh * 2));
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.11f, 0.13f, 1));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.55f, 0.11f, 0.13f, 1));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75f, 0.15f, 0.18f, 1));
      const bool armed = lg_del_confirm_ == lg_box_;
      ImGui::BeginDisabled(platform::GameAlive() || FolderChanging());
      if (ImGui::Button(armed ? "TAP AGAIN TO DELETE" : "DELETE LOGO", ImVec2(side, D(48)))) {
        if (armed) lg_delete_ = lg_box_, lg_del_confirm_ = -1, lg_box_ = -1;
        else lg_del_confirm_ = lg_box_;
      }
      ImGui::EndDisabled();
      ImGui::PopStyleColor(3);
    }
    // A tap that began outside the panel closes it (never the release of the tap that opened it).
    if (lg_box_ >= 0 && ImGui::GetFrameCount() != lg_box_frame_ && ImGui::IsMouseReleased(0)) {
      const ImVec2 m = ImGui::GetIO().MouseClickedPos[0];
      if (m.x < p0.x || m.x > p1.x || m.y < p0.y || m.y > p1.y) lg_box_ = -1;
    }
    ImGui::End();
  }

  // ---- the import (S113 LOGOWRITE: the pictures written straight into free slots of the save, src\launcher\logo_write.h WriteLogosSafely;
  // no game run; the PC's StartLogoImport)
  void LogoStartImport() {
    if (TronsBlock("IMPORT LOGOS")) return;
    if (FolderBlock("IMPORT LOGOS")) return;
    if (platform::GameAlive()) return ShowToast("The game is still running: close it, then import.", 6000);
    LogoRefresh(true);
    if (!lg_save_.save_exists) return;
    if (!lg_save_.logos_file) {
      lg_result_ = launcher::kNoLogoFileText;
      return;
    }
    if (!lg_save_.error.empty()) {
      lg_result_ = "Can't read your logo save (" + lg_save_.error + "); nothing was changed.";
      return;
    }
    std::string err;
    const std::vector<launcher::LogoJob> jobs = launcher::PlanLogoJobs(lg_save_, lg_picks_, err, lg_size_);
    if (jobs.empty()) {
      lg_result_ = err.empty() ? "Nothing to import." : err;
      return;
    }
    std::vector<launcher::LogoPicture> pics;
    std::string bad;
    for (const launcher::LogoJob& j : jobs) {
      launcher::LogoPicture p;
      p.slot = j.slot, p.size = j.size, p.from = j.png;
      std::string e;
      if (launcher::LoadLogoPicture(j.png, j.size, p.rgba, e)) pics.push_back(std::move(p));
      else bad += U8(j.png.filename()) + ": " + e + "\n";
    }
    if (!bad.empty()) {
      lg_result_ = "Not imported (nothing was changed):\n" + bad;
      return;
    }
    const launcher::LogoWriteResult r = launcher::WriteLogosSafely(LogoBackupRoot(), lg_save_, pics, std::time(nullptr), 0, s_.logo_slots);  // (a full file grows to the setting)
    Log("IMPORT LOGOS: %zu picture(s): %s", pics.size(), r.detail.c_str());
    LogoReadSave(true);
    if (r.ok) {
      // Each written logo: its picture print from the slot as read back (what ReadLogoSave gives later), its picked file queued to be kept
      // as 2K14_LOGO<slot> (LogoKeepOriginals), the staged PNG off the list.
      std::error_code ec;
      std::ofstream k(LogoKeepPath(), std::ios::app);
      for (const launcher::LogoPicture& p : pics) {
        const launcher::LogoSlot& sl = lg_save_.slots[size_t(p.slot)];
        const std::string pe = logo_originals::SavePrint(LogoPrintsPath(), p.slot + 1, logo_originals::Print(sl.rgba, sl.w, sl.h));
        if (!pe.empty()) Log("logos: logo %d's picture print is not recorded: %s", p.slot + 1, pe.c_str());
        const fs::path orig = LogoOrigOf(p.from);
        if (!orig.empty()) k << (p.slot + 1) << '\t' << U8(orig) << '\n';
        fs::remove(p.from, ec);
      }
    }
    LogoKeepOriginals();
    LogoScanPicks();
    lg_result_ = r.ok ? std::to_string(r.written) + " logo(s) imported into your save.\n" + r.detail : r.detail;
  }
  // The originals' queue (LogoKeepPath: "<slot 1-20>\t<picked file>" a line): copied into the player's folder as 2K14_LOGO<slot>.<ext> when it
  // can be written (not while it moves or is out of reach). A line that worked, or whose file is gone, leaves the queue.
  void LogoKeepOriginals() {
    std::error_code ec;
    if (!fs::exists(LogoKeepPath(), ec) || FolderChanging() || uf_.state == "lost") return;
    std::vector<std::string> left;
    {
      std::ifstream in(LogoKeepPath());
      const std::string stamp = launcher::NowStamp("%Y%m%d_%H%M%S");
      for (std::string l; std::getline(in, l);) {
        const size_t t = l.find('\t');
        if (t == std::string::npos) continue;
        const int slot1 = std::atoi(l.substr(0, t).c_str());
        const fs::path orig = fs::u8path(l.substr(t + 1));
        if (slot1 < 1 || slot1 > launcher::kLogoSlotsMax || !fs::is_regular_file(orig, ec)) continue;
        const std::string e = logo_originals::Keep(orig, LogoOriginalsDir(), slot1, U8(orig.extension()), stamp);
        if (e.empty()) {
          Log("logos: logo %d's picked file kept as %s%s", slot1, logo_originals::Stem(slot1).c_str(), U8(orig.extension()).c_str());
          fs::remove(orig, ec);
        } else {
          Log("logos: logo %d's picked file is not kept yet: %s", slot1, e.c_str());
          left.push_back(l);
        }
      }
    }
    if (left.empty()) {
      fs::remove(LogoKeepPath(), ec);
      return;
    }
    std::ofstream out(LogoKeepPath(), std::ios::trunc);
    for (const std::string& x : left) out << x << '\n';
  }
  void LogoRestore(int i) {
    lg_restore_confirm_ = -1;
    if (platform::GameAlive()) return ShowToast("Close the game first, then restore", 6000);
    LogoRefresh(true);
    if (i < 0 || i >= int(lg_backups_.size())) return;
    const launcher::Backup b = lg_backups_[size_t(i)];
    const std::string err = launcher::RestoreBackupIn(LogoBackupRoot(), b, lg_save_.title_dir);
    Log("logos: restore %s: %s", b.label.c_str(), err.empty() ? "ok, byte-for-byte identical" : err.c_str());
    ShowToast(err.empty() ? "Restored the save from " + b.label + " (checked: identical)" : "Restore: " + err, 8000);
    LogoRefresh(true);
  }
  // S113 LOGODEL (docs\research\s113\LOGODEL.md): DELETE LOGO under the lightbox. The slot is freed in place as the game's own delete frees
  // it (logo_write.h DeleteLogosSafely: backup first, written, read back and checked); every other logo keeps its slot. The slot's picture
  // print is dropped (logo_originals::DropPrint); its kept original 2K14_LOGO<N> stays in the player's folder.
  void LogoDelete(int slot) {
    if (TronsBlock("DELETE LOGO")) return;
    if (FolderBlock("DELETE LOGO")) return;
    if (platform::GameAlive()) return ShowToast("The game is still running: close it, then delete.", 6000);
    LogoRefresh(true);
    if (slot < 0 || slot >= int(lg_save_.slots.size()) || !lg_save_.slots[size_t(slot)].used) return;
    const launcher::LogoWriteResult r = launcher::DeleteLogosSafely(LogoBackupRoot(), lg_save_, {slot}, std::time(nullptr));
    Log("DELETE LOGO %d: %s", slot + 1, r.detail.c_str());
    if (r.ok) {
      const std::string pe = logo_originals::DropPrint(LogoPrintsPath(), slot + 1);
      if (!pe.empty()) Log("logos: logo %d's picture print is not dropped: %s", slot + 1, pe.c_str());
    }
    LogoReadSave(true);
    lg_result_ = r.detail;
    ShowToast(r.ok ? "Logo " + std::to_string(slot + 1) + " deleted. The other logos keep their places." : std::string("DELETE LOGO: see LOGOS"), 6000);
  }

  // Before a game run on the player's save (Play, the tron export, the precompile; `args` = its arguments): the run's logo slot count
  // (logo_slots_run.h PrepareLogoSlotsRun: at least the logo file's own; the one-time backup first; the file's own 20 when that backup
  // fails) put in `args` as its one --wwe2k14_logo_slots (the PC's LogoSlotsForRun).
  void LogoSlotsBeforeRun(std::vector<std::string>& args) {
    const int asked = launcher::LogoSlotsHighestInArgs(args);
    if (!asked) return;
    const launcher::LogoSlotsRun r = launcher::PrepareLogoSlotsRun(LogoBackupRoot(), SaveDir(), asked);
    launcher::SetLogoSlotsInArgs(args, r.slots);
    if (r.backed_up) Log("logos: the save backed up before its first run at %d logo slots", r.slots), lg_loaded_ = false;
    if (!r.note.empty()) Log("logos: %s", r.note.c_str()), ShowToast(r.note, 8000);
  }
