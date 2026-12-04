  // ================================================================ S114 TRONSPHONE (docs\research\s114\TRONSPHONE.md): MODS > TRONS.
  // Included inside class App (mobile_main.cpp), after mods_home_group.inc. Jarrod 2026-12-03: "The thumbnail and assigned superstar
  // information at the top, then the table below with the listed current superstars, and then the second tab for adding new Trons to
  // their own slots ... just a red delete button ... the play button to preview the Tron". The page: the preview card (the picture, PLAY,
  // the EDIT pencil, the name and the video's facts), two tabs (SUPERSTARS: every superstar with a CUSTOM / DEFAULT badge, a search and a
  // red DELETE on the rows that have a custom tron; NEW TRONS: the custom tron slots, ADD A VIDEO), then USE MY VIDEOS and TRON PREVIEWS.
  // The rules are src\launcher\trons_page_core.h; the files go through the PC launcher's rules: src\tron_files_core.h (a superstar's tron:
  // AssignTron / RevertTron) and src\tron_slots_ui_core.h (a custom slot: CUSTOM TRONS). The game plays them with USE MY VIDEOS on, the
  // phone's one mods switch (= USE MY MUSIC, as the PC's USE MY VIDEOS is its one switch), through the tron shim (src\tron_shim.h; on the
  // phone src\tron_video_android.h decodes them).
  // S112 LAUNCHOPT's refresh model: the folders are read when the page opens (ModsReadAgain clears tp_read_), after this page's own changes
  // and after a picked video; never on a clock. The card's picture and PLAY come from the Arena Viewer's player (src\assets\view\
  // video_player.h, its worker thread decodes): a custom video, else the game's own tron from TRON PREVIEWS (<files>/trons/NNN.mp4).

  fs::path TronModsDir() const { return uf_.root / "mods" / "titantron"; }  // (the folder the game reads: src\mods.h FindTron)
  // A picked video's copy, moved into TronModsDir from here. S114 TRONSPHONE review: beside the titantron folder (the player's files
  // folder), so that move is a rename: from the app's own folder (getExternalFilesDir) to a player's folder elsewhere on the phone a rename
  // can fail across the mounts, and Assign's copy fallback would then copy the whole video on the draw thread.
  fs::path TronPickDir() const { return uf_.root / "mods" / ".tron_pick"; }

  int tp_tab_ = 0;          // 0 SUPERSTARS, 1 NEW TRONS
  bool tp_read_ = false;    // the folders read since the page opened (ModsReadAgain clears it)
  std::vector<tpage::Row> tp_rows_;
  std::vector<int> tp_shown_;  // the rows the search leaves (indices into tp_rows_)
  std::string tp_query_;
  bool tp_custom_only_ = false;
  wwe2k14::tron_slots_core::Library tp_lib_;
  tslots::Model tp_model_;
  std::map<int, fs::path> tp_stock_;  // tron number -> the game's own tron as a TRON PREVIEWS video
  int tp_sel_id_ = -1;     // the card's superstar (a character id), or -1
  int tp_sel_slot_ = -1;   // the card's custom tron (its number) when no superstar is picked
  int tp_confirm_ = -1;    // the row whose red DELETE was tapped once ("SURE?"): a second tap deletes
  bool tp_del_hit_ = false;  // TronListRow: its DELETE was tapped this frame
  bool tp_edit_open_ = false;  // the pencil's choices under the card
  std::unique_ptr<view::VideoPlayer> tp_player_;
  std::string tp_card_for_, tp_player_err_;
  bool tp_playing_ = false, tp_thumb_wait_ = false;
  uint64_t tp_play_start_ms_ = 0, tp_opened_ms_ = 0, tp_serial_ = 0;
  Texture tp_tex_;
  double tp_duration_ = 0;

  // ---- the folders, read once per page opening (and after a change)
  void TronsPageRead() {
    if (tp_read_) return;
    tp_read_ = true;
    const fs::path dir = TronModsDir();
    std::map<int, std::string> replaced;
    for (const auto& [tron, file] : tfiles::Overrides(dir)) replaced[tron] = tfiles::TronExt(file);
    std::vector<tpage::Wrestler> ws;
    for (const assets::IdName& c : assets::kCharacterNames) ws.push_back({c.id, c.name, assets::CharacterTron(c.id)});
    tp_rows_ = tpage::BuildRoster(ws, replaced);
    tp_lib_ = wwe2k14::tron_slots_core::ReadSlots(dir);
    tp_model_ = tslots::BuildModel(dir, tp_lib_);
    tp_stock_.clear();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(TronsDir(), ec)) {  // the TRON PREVIEWS' NNN.mp4 / NNN.alpha.mp4
      const std::string name = U8(e.path().filename());
      const size_t dot = name.find('.');
      if (dot == 0 || dot == std::string::npos || name.find_first_not_of("0123456789") != dot) continue;
      const std::string ext = name.substr(dot);
      if (ext == ".mp4" || (ext == ".alpha.mp4" && !tp_stock_.count(std::atoi(name.c_str())))) tp_stock_[std::atoi(name.c_str())] = e.path();
    }
    TronRefilter();
    bool still = false;  // the card keeps its pick while it exists
    for (const tpage::Row& r : tp_rows_) still |= r.id == tp_sel_id_;
    if (tp_sel_id_ >= 0 && !still) tp_sel_id_ = -1;
    if (tp_sel_slot_ >= 0 && !tslots::IsFilled(tp_model_.filled, tp_sel_slot_)) tp_sel_slot_ = -1;
    if (tp_sel_id_ < 0 && tp_sel_slot_ < 0 && !tp_rows_.empty()) {  // first look: a superstar with a custom tron, else the first
      tp_sel_id_ = tp_rows_.front().id;
      for (const tpage::Row& r : tp_rows_)
        if (r.custom) {
          tp_sel_id_ = r.id;
          break;
        }
    }
    tp_card_for_.clear();  // (the card opens its video again)
    Log("trons page: %zu superstars, %d with a custom tron, %zu custom trons, %zu problem(s), %zu tron previews", tp_rows_.size(),
        tpage::CountCustom(tp_rows_), tp_model_.filled.size(), tp_model_.problems.size(), tp_stock_.size());
  }
  void TronRefilter() { tp_shown_ = tpage::Filter(tp_rows_, tp_query_, tp_custom_only_); }
  // Before a file changes: the card lets its video go (the PC test build's decoder holds the file open, and Windows will not replace it).
  void TronBeforeChange() {
    TronStopPlay();
    if (tp_player_) tp_player_->Close();
    tp_card_for_.clear();
  }
  // After this page changed the folder: read again at the next draw.
  void TronsChanged() {
    tp_read_ = false;
    tp_confirm_ = -1;
    tp_card_for_.clear();
  }
  const tpage::Row* TronSelRow() const {
    for (const tpage::Row& r : tp_rows_)
      if (r.id == tp_sel_id_) return &r;
    return nullptr;
  }
  const wwe2k14::tron_slots_core::Slot* TronSelSlot() const {
    if (tp_sel_id_ >= 0) return nullptr;
    for (const auto& s : tp_model_.filled)
      if (s.id == tp_sel_slot_) return &s;
    return nullptr;
  }
  void TronSelect(int id, int slot) {
    tp_sel_id_ = id, tp_sel_slot_ = id >= 0 ? -1 : slot;
    tp_edit_open_ = false, tp_confirm_ = -1;
    TronStopPlay();
  }
  // Who plays tron `tron` (for a note): the superstar picked, or "Tron N".
  std::string TronWhoLabel(int tron) const {
    if (const tpage::Row* r = TronSelRow(); r && r->tron == tron) return r->name;
    for (const auto& s : tp_model_.filled)
      if (s.id == tron) return s.name;
    return "Tron " + std::to_string(tron);
  }

  // S112 TRONAUTOON (Jarrod 2026-12-04: "Automatically."): every place this page gives a tron a video calls this with the assignment's
  // error; one that succeeded turns USE MY VIDEOS on (s_.music: the phone's one mods switch, USE MY MUSIC too) and saves the settings
  // once. A delete never calls it. Returns the toast's tail ("" when nothing changed).
  std::string TronVideosOn(const std::string& err, wwe2k14::tron_auto_on::Change c = wwe2k14::tron_auto_on::Change::kAssign) {
    if (!wwe2k14::tron_auto_on::AfterChange(c, err, s_.music)) return "";
    Save();
    Log("trons: USE MY VIDEOS turned on (a tron was given a video)");
    return ". USE MY VIDEOS is now on";
  }

  // ---- the picker (LauncherActivity.jPickVideo): the copy lands in TronPickDir, OnTronVideoPicked moves it where `p` says
  void TronPick(const tpage::Purpose& p) {
    std::error_code ec;
    fs::remove_all(TronPickDir(), ec);  // (a copy an earlier answer left behind)
    fs::create_directories(TronPickDir(), ec);
    Log("trons: pick a video (%s)", tpage::PurposeTag(p).c_str());
    platform::PickVideo(TronPickDir(), tpage::PurposeTag(p));
  }
  void OnTronVideoPicked(const platform::Event& e) {
    const tpage::Purpose pu = tpage::ParsePurpose(e.b);
    Log("trons: video picked (%s): %s %s", e.b.c_str(), e.ok ? "copied" : "not copied:", e.a.c_str());
    if (!e.ok) {  // (cancelled: a is empty and nothing is said)
      if (!e.a.empty()) ShowToast(e.a, 6000);
      return;
    }
    TronBeforeChange();
    const fs::path staged = TronPickDir() / fs::u8path(e.a), dir = TronModsDir();
    auto move_to = [&](int n) { return tfiles::Assign(dir, n, staged, false, true); };
    std::string err, done;
    int added = -1;
    switch (pu.kind) {
      case tpage::Purpose::kAdd: {
        const std::string name = tpage::NameFromFile(e.a);
        err = tslots::AddSlot(dir, name, move_to, &added);
        const std::string shown = wwe2k14::tron_slots_core::CleanName(name);
        done = "Added " + (shown.empty() ? "a custom tron" : shown) + " (custom tron " + std::to_string(added) + ")";
        break;
      }
      case tpage::Purpose::kAssign:
        err = move_to(pu.tron);
        done = TronWhoLabel(pu.tron) + " now plays " + e.a;
        break;
      case tpage::Purpose::kRefill:
        err = tslots::RefillSlot(dir, pu.tron, move_to);
        done = "Custom tron " + std::to_string(pu.tron) + " has its video again";
        break;
      default: err = "the picker's answer had no purpose (" + e.b + ")"; break;
    }
    std::error_code ec;
    fs::remove(staged, ec);  // (gone already when it was moved)
    Log("trons: %s", err.empty() ? done.c_str() : ("not done: " + err).c_str());
    namespace tao = wwe2k14::tron_auto_on;
    const std::string on = TronVideosOn(err, pu.kind == tpage::Purpose::kAdd      ? tao::Change::kAdd
                                             : pu.kind == tpage::Purpose::kRefill ? tao::Change::kRefill
                                                                                  : tao::Change::kAssign);
    ShowToast(err.empty() ? done + on : "Not done: " + err, 7000);
    if (err.empty() && added >= 0) tp_tab_ = 1, TronSelect(-1, added);
    TronsChanged();
  }
  // PromptText's answers for this page: "tronsearch" (the search text), "tronname:N" (custom tron N's name).
  void OnTronText(const platform::Event& e) {
    if (!e.ok) return;
    if (e.b == "tronsearch") {
      tp_query_ = tpage::Trim(e.a);
      TronRefilter();
      return;
    }
    const int id = std::atoi(e.b.c_str() + 9);  // "tronname:"
    const std::string err = tslots::RenameSlot(TronModsDir(), id, e.a);
    Log("trons: rename custom tron %d -> '%s': %s", id, e.a.c_str(), err.empty() ? "ok" : err.c_str());
    ShowToast(err.empty() ? "Named: " + wwe2k14::tron_slots_core::CleanName(e.a) : "Not renamed: " + err, 5000);
    TronsChanged();
  }

  // ---- the card's video: what it plays, opened when the pick (or the file) changes; the picture comes from the player's worker
  std::string TronCardVideo() const {
    if (const tpage::Row* r = TronSelRow()) {
      const tpage::Preview pv = tpage::PickPreview(r->ext, tp_stock_.count(r->tron) != 0);
      if (pv.source == tpage::Source::kCustom) return U8(TronModsDir() / (std::to_string(r->tron) + r->ext));
      if (pv.source == tpage::Source::kStock) return U8(tp_stock_.at(r->tron));
      return {};
    }
    if (const auto* s = TronSelSlot())
      if (tpage::PickPreview(tfiles::TronExt(s->file), false).source == tpage::Source::kCustom) return U8(s->file);
    return {};
  }
  void TronCardSync() {
    const std::string path = TronCardVideo();
    const std::string key = std::to_string(tp_sel_id_) + "/" + std::to_string(tp_sel_slot_) + "/" + path;
    if (key == tp_card_for_) return;
    tp_card_for_ = key;
    TronStopPlay();
    tp_tex_.Reset(), tp_duration_ = 0, tp_player_err_.clear(), tp_thumb_wait_ = false;
    if (tp_player_) tp_player_->Close();
    if (path.empty()) return;
    if (!tp_player_) tp_player_ = std::make_unique<view::VideoPlayer>();
    std::string err;
    if (!tp_player_->Open(path, err)) {
      tp_player_err_ = err.empty() ? std::string("this video cannot be shown here") : err;
      Log("trons: card video %s: %s", path.c_str(), tp_player_err_.c_str());
      return;
    }
    tp_duration_ = tp_player_->Duration();
    tp_serial_ = 0, tp_thumb_wait_ = true, tp_opened_ms_ = SDL_GetTicks();
    tp_player_->Request(std::min(1.0, tp_duration_ * 0.25));  // the picture: a moment in (a tron often starts black)
  }
  // Each frame (Frame): the newest decoded picture into the card's texture; PLAY's clock; playback stops off the page.
  void TronsPageTick() {
    const bool on_page = page_ == kMods && mods_cat_ == mods_home::kTrons;
    if (!on_page && tp_playing_) TronStopPlay();
    if (!tp_player_ || !tp_player_->IsOpen()) {
      tp_thumb_wait_ = false;
      return;
    }
    view::VideoFrame f;
    if (tp_player_->TakeLatest(f, tp_serial_) && f.ok()) {
      SetPixels(renderer_, tp_tex_, f.rgba, f.w, f.h, SDL_BLENDMODE_NONE);
      tp_thumb_wait_ = false;
    }
    if (tp_thumb_wait_ && SDL_GetTicks() - tp_opened_ms_ > 3000) tp_thumb_wait_ = false;  // (no picture came: stop asking for frames)
    if (tp_playing_) tp_player_->Request(double(SDL_GetTicks() - tp_play_start_ms_) / 1000.0);  // (the player loops it: its Wrap)
  }
  void TronStopPlay() {
    if (tp_playing_) Log("trons: preview stopped");
    tp_playing_ = false;
  }
  void TronsPageReset() { tp_tex_.Reset(), tp_serial_ = 0; }  // (DeviceReset: the texture is made again from the next picture)

  // ---- the page
  void TronsPage() {
    TronsPageRead();
    TronCard();
    TronTabs();
    if (tp_tab_ == 0) TronRoster();
    else TronSlots();
    GroupTitle("IN THE GAME");
    if (Toggle("USE MY VIDEOS", s_.music,
               s_.music ? "On: your trons play in the game. The same switch as USE MY MUSIC."
                        : "Off: the game's own trons play; your videos stay in the mods folder. The same switch as USE MY MUSIC."))
      Save(false);
    TronsGroup();  // Session 98: TRON PREVIEWS (the game's own trons as videos: PLAY above, the Arena Viewer)
  }

  // The card: the picture (PLAY, the EDIT pencil) on the left, the superstar and the video's facts on the right.
  void TronCard() {
    TronCardSync();
    const tpage::Row* row = TronSelRow();
    const auto* slot = TronSelSlot();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float aw = ImGui::GetContentRegionAvail().x, pad = D(10);
    const float tw = std::floor(aw * (aw < D(520) ? 0.5f : 0.42f)), th = std::floor(tw * 9.f / 16.f);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto panel = [&](float ch) {  // the card's panel and its red edge
      dl->AddRectFilled(o, ImVec2(o.x + aw, o.y + ch), IM_COL32(30, 31, 37, 215), D(3));
      dl->AddRectFilled(o, ImVec2(o.x + D(5), o.y + ch), kMenuRed, D(3), ImDrawFlags_RoundCornersLeft);
    };
    const ImVec2 a(o.x + pad + D(4), o.y + pad), b(a.x + tw, a.y + th);
    if (!row && !slot) {
      const float ch = std::max(th + 2 * pad, D(132));
      panel(ch);
      dl->AddRectFilled(a, b, IM_COL32(10, 10, 12, 255), D(3));
      ImGui::SetCursorScreenPos(ImVec2(b.x + pad, o.y + pad));
      Note("Pick a superstar below, or a tron of yours in NEW TRONS.");
      ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + ch));
      ImGui::Dummy(ImVec2(1, D(8)));
      return;
    }
    // S114 TRONSPHONE review (the portrait shot clipped the facts): the facts wrap, so the card is as tall as they are. Its contents go in
    // channel 1 and the panel under them (channel 0) once their height is known.
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    dl->AddRectFilled(a, b, IM_COL32(10, 10, 12, 255), D(3));
    const float play_r = D(21);  // PLAY's radius (bottom right on the picture)
    const bool can_play = tp_player_ && tp_player_->IsOpen();
    const std::string ext = row ? row->ext : tfiles::TronExt(slot->file);
    const tpage::Preview pv = row ? tpage::PickPreview(row->ext, tp_stock_.count(row->tron) != 0) : tpage::PickPreview(ext, false);
    // The picture: the newest frame, letterboxed; a 320x320 tron sheet shows its big screen only (the top 224 rows).
    if (tp_tex_.tex && tp_tex_.w > 0 && tp_tex_.h > 0) {
      const bool sheet = tp_tex_.w == int(wwe2k14::tron_sheet::kSheetSize) && tp_tex_.h == int(wwe2k14::tron_sheet::kSheetSize);
      const float v1 = sheet ? float(wwe2k14::tron_sheet::kSheetBigRows) / float(wwe2k14::tron_sheet::kSheetSize) : 1.f;
      const float ar = float(tp_tex_.w) / (float(tp_tex_.h) * v1);
      float iw = tw, ih = tw / ar;
      if (ih > th) ih = th, iw = th * ar;
      const ImVec2 ia(a.x + (tw - iw) / 2, a.y + (th - ih) / 2);
      dl->AddImage(tp_tex_.Ref(), ia, ImVec2(ia.x + iw, ia.y + ih), ImVec2(0, 0), ImVec2(1, v1));
    } else {
      const std::string why = !tp_player_err_.empty() ? "No picture: " + tp_player_err_
                              : !pv.why.empty()       ? pv.why
                              : tp_thumb_wait_        ? std::string("Loading...")
                                                      : std::string("No picture");
      // (left of PLAY's column, under the pencil, inside the picture: the review's shot had it running under PLAY)
      dl->PushClipRect(a, b, true);
      WrapText(dl, ImVec2(a.x + D(8), a.y + D(48)), why.c_str(), 0.78f, tw - D(20) - 2 * play_r - D(6), ImGui::GetColorU32(kDim));
      dl->PopClipRect();
    }
    // EDIT: the pencil, top left on the picture.
    {
      const float s = D(40);
      const ImVec2 p(a.x + D(4), a.y + D(4));
      ImGui::SetCursorScreenPos(p);
      const bool tap = ImGui::InvisibleButton("##tpedit", ImVec2(s, s)) && !drag_cancelled_;
      const bool held = ImGui::IsItemActive() && !drag_cancelled_;
      dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), held ? IM_COL32(120, 16, 22, 230) : IM_COL32(0, 0, 0, 170), D(4));
      dl->AddRect(p, ImVec2(p.x + s, p.y + s), tp_edit_open_ ? kMenuRed : IM_COL32(255, 255, 255, 120), D(4), 0, D(1.5f));
      const ImVec2 p0(p.x + D(11), p.y + s - D(11)), p1(p.x + s - D(11), p.y + D(11));  // the pencil: a slanted bar, its tip at p0
      dl->AddLine(ImVec2(p0.x + D(3), p0.y - D(3)), p1, IM_COL32_WHITE, D(4.5f));
      dl->AddTriangleFilled(p0, ImVec2(p0.x + D(6), p0.y - D(1.5f)), ImVec2(p0.x + D(1.5f), p0.y - D(6)), IM_COL32_WHITE);
      if (tap) tp_edit_open_ = !tp_edit_open_, tp_confirm_ = -1;
    }
    // PLAY / PAUSE: bottom right on the picture (his tron as it is now: yours, else the game's own from TRON PREVIEWS).
    {
      const float r = play_r;
      const ImVec2 c(b.x - r - D(6), b.y - r - D(6));
      const bool can = can_play;
      ImGui::SetCursorScreenPos(ImVec2(c.x - r, c.y - r));
      ImGui::BeginDisabled(!can);
      const bool tap = ImGui::InvisibleButton("##tpplay", ImVec2(2 * r, 2 * r)) && !drag_cancelled_;
      ImGui::EndDisabled();
      const bool held = can && ImGui::IsItemActive() && !drag_cancelled_;
      dl->AddCircleFilled(c, r, held ? IM_COL32(120, 16, 22, 230) : IM_COL32(0, 0, 0, 170));
      dl->AddCircle(c, r, can ? IM_COL32_WHITE : IM_COL32(120, 120, 126, 255), 0, D(2));
      const ImU32 ic = can ? IM_COL32_WHITE : IM_COL32(120, 120, 126, 255);
      if (tp_playing_) {
        dl->AddRectFilled(ImVec2(c.x - D(7), c.y - D(8)), ImVec2(c.x - D(2), c.y + D(8)), ic);
        dl->AddRectFilled(ImVec2(c.x + D(2), c.y - D(8)), ImVec2(c.x + D(7), c.y + D(8)), ic);
      } else {
        dl->AddTriangleFilled(ImVec2(c.x - D(5), c.y - D(9)), ImVec2(c.x + D(9), c.y), ImVec2(c.x - D(5), c.y + D(9)), ic);
      }
      if (tap && can) {
        tp_playing_ = !tp_playing_;
        if (tp_playing_) tp_play_start_ms_ = SDL_GetTicks(), Log("trons: preview %s", tp_card_for_.c_str());
      }
    }
    // The facts.
    const float x = b.x + pad, room = o.x + aw - pad - x;
    float y = o.y + pad;
    const std::string name = row ? row->name : slot->name;
    float px = D(22);
    if (const float nw = MenuTextSize(px, name.c_str()).x; nw > room && nw > 0) px *= room / nw;
    MenuText(dl, ImVec2(x, y), px, IM_COL32_WHITE, name.c_str());
    y += px + D(8);
    const bool custom = row ? row->custom : true;
    // Text that wraps inside the right column: its height (the review's shot clipped "BINK 2 (THE GAME'S)" and the USE MY VIDEOS line).
    auto wrapped = [&](ImVec2 at, float scale, ImU32 col, const std::string& text) {
      const float fs = ImGui::GetFontSize() * scale, wrap = std::max(D(40), o.x + aw - pad - at.x);
      dl->AddText(ImGui::GetFont(), fs, at, col, text.c_str(), nullptr, wrap);
      return ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, wrap, text.c_str()).y;
    };
    {  // the badge, then the tron line (beside it when it fits, else under it)
      const char* badge = tpage::Badge(custom);
      const ImVec2 bs = ImGui::CalcTextSize(badge);
      const ImVec2 b0(x, y), b1(x + bs.x * 0.82f + D(14), y + bs.y * 0.82f + D(6));
      dl->AddRectFilled(b0, b1, custom ? IM_COL32(214, 22, 30, 70) : IM_COL32(0, 0, 0, 0), D(9));
      dl->AddRect(b0, b1, custom ? kMenuRed : IM_COL32(110, 112, 120, 255), D(9), 0, D(1.5f));
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.82f, ImVec2(b0.x + D(7), b0.y + D(3)),
                  custom ? IM_COL32_WHITE : ImGui::GetColorU32(kDim), badge);
      const std::string line = row ? tpage::TronLine(row->tron, row->shared.size()) : "CUSTOM TRON " + std::to_string(slot->id);
      const float lw = ImGui::CalcTextSize(line.c_str()).x * 0.82f;
      if (b1.x + D(8) + lw <= o.x + aw - pad) {
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.82f, ImVec2(b1.x + D(8), b0.y + D(3)), ImGui::GetColorU32(kDim), line.c_str());
        y = b1.y + D(8);
      } else {
        y = b1.y + D(5);
        y += wrapped(ImVec2(x, y), 0.82f, ImGui::GetColorU32(kDim), line) + D(8);
      }
    }
    auto fact = [&](const char* label, const std::string& value) {
      if (value.empty()) return;
      const float s = 0.82f, lw = D(66);
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * s, ImVec2(x, y), ImGui::GetColorU32(kDim), label);
      y += wrapped(ImVec2(x + lw, y), s, IM_COL32_WHITE, value) + D(5);
    };
    fact("FORMAT", custom ? tpage::FormatLabel(ext) : std::string("BINK 2 (GAME'S OWN)"));
    if (tp_tex_.tex) fact("SIZE", tpage::SizeLabel(tp_tex_.w, tp_tex_.h));
    fact("LENGTH", tpage::LengthLabel(tp_duration_));
    // S114 TRONBLACK review: what the switch being off means for THIS tron (the game gets the mods folder only with it on: MakeContext; a
    // NEW TRONS slot then has no video and no original, so its big screen stays empty)
    if (!s_.music)
      y += wrapped(ImVec2(x, y), 0.78f, ImGui::GetColorU32(kBad),
                   row ? "USE MY VIDEOS is off (below): the game plays its own tron" : "USE MY VIDEOS is off (below): the game shows nothing for this tron") +
           D(5);
    const float ch = std::max({th + 2 * pad, D(132), y - o.y + pad});
    split.SetCurrentChannel(dl, 0);
    panel(ch);
    split.Merge(dl);
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + ch));
    ImGui::Dummy(ImVec2(1, D(8)));
    if (tp_edit_open_) TronEditChoices(row, slot);
  }

  // The pencil's choices: a video file for him (or for the custom tron), or one of your custom trons copied to his number.
  void TronEditChoices(const tpage::Row* row, const wwe2k14::tron_slots_core::Slot* slot) {
    if (row) {
      std::string upper = row->name;
      for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
      if (Button(("PICK A VIDEO FOR " + upper).c_str(), !TronZipRunning())) {
        tpage::Purpose p;
        p.kind = tpage::Purpose::kAssign, p.tron = row->tron;
        TronPick(p);
        tp_edit_open_ = false;
      }
      if (!row->shared.empty()) Note(("Tron " + std::to_string(row->tron) + " is shared: the others who play it get the new video too.").c_str());
      if (!tp_model_.filled.empty()) Note("Or give him one of your new trons (a copy goes to his number):");
      for (const auto& s : tp_model_.filled) {
        ImGui::PushID(s.id);
        if (Choice(("USE  " + s.name).c_str(), false)) {
          TronBeforeChange();
          const std::string err = tfiles::Assign(TronModsDir(), row->tron, s.file, false, false);
          Log("trons: tron %d <- custom tron %d: %s", row->tron, s.id, err.empty() ? "ok" : err.c_str());
          const std::string on = TronVideosOn(err);
          ShowToast(err.empty() ? row->name + " now plays " + s.name + on : "Not done: " + err, 5000);
          tp_edit_open_ = false;
          TronsChanged();
          ImGui::PopID();
          return;  // (the rows are read again: `row` is not used past here)
        }
        ImGui::PopID();
      }
    } else if (slot) {
      if (Button("PICK A NEW VIDEO", !TronZipRunning())) {
        tpage::Purpose p;
        p.kind = tpage::Purpose::kAssign, p.tron = slot->id;
        TronPick(p);
        tp_edit_open_ = false;
      }
      if (Button("RENAME")) platform::PromptText("Name in the lists", slot->name, "tronname:" + std::to_string(slot->id));
    }
    if (Button("CANCEL")) tp_edit_open_ = false;
  }

  // The two tabs: SUPERSTARS | NEW TRONS (the open one red).
  void TronTabs() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float aw = ImGui::GetContentRegionAvail().x, h = D(48), gap = D(6), w = (aw - gap) / 2;
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const char* names[2] = {"SUPERSTARS", "NEW TRONS"};
    for (int i = 0; i < 2; ++i) {
      const ImVec2 a(o.x + i * (w + gap), o.y), b(a.x + w, a.y + h);
      ImGui::SetCursorScreenPos(a);
      ImGui::PushID(i);
      const bool tap = ImGui::InvisibleButton("##tptab", ImVec2(w, h)) && !drag_cancelled_;
      const bool held = ImGui::IsItemActive() && !drag_cancelled_;
      ImGui::PopID();
      const bool on = tp_tab_ == i;
      dl->AddRectFilled(a, b, on ? IM_COL32(150, 18, 26, 255) : held ? IM_COL32(120, 16, 22, 255) : IM_COL32(30, 31, 37, 215), D(3));
      if (on) dl->AddRectFilled(ImVec2(a.x, b.y - D(3)), b, IM_COL32_WHITE);
      float px = D(20);
      if (const float tw = MenuTextSize(px, names[i]).x; tw > w - D(16) && tw > 0) px *= (w - D(16)) / tw;
      const ImVec2 ts = MenuTextSize(px, names[i]);
      MenuText(dl, ImVec2(a.x + (w - ts.x) / 2, a.y + (h - ts.y) / 2), px, on ? IM_COL32_WHITE : IM_COL32(200, 200, 206, 255), names[i]);
      if (tap) tp_tab_ = i, tp_confirm_ = -1;
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + h));
    ImGui::Dummy(ImVec2(1, D(8)));
  }

  // One list row: the name and a dim line, a badge (-1 none, 0 DEFAULT, 1 CUSTOM) and, when `deletable`, a red DELETE at its right end
  // (tapped: tp_del_hit_). True when the rest of the row was tapped. `key` = the row's delete key (tp_confirm_ shows "SURE?").
  bool TronListRow(int key, const std::string& name, const std::string& sub, bool selected, int badge, bool deletable) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = ImGui::GetContentRegionAvail().x, h = D(58);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(key);
    ImGui::SetNextItemAllowOverlap();
    const bool tap = ImGui::InvisibleButton("##tprow", ImVec2(w, h)) && !drag_cancelled_;
    const bool held = ImGui::IsItemActive() && !drag_cancelled_;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), held ? IM_COL32(120, 16, 22, 255) : selected ? IM_COL32(32, 8, 10, 235) : IM_COL32(30, 31, 37, 215), D(3));
    if (selected) dl->AddRectFilled(p, ImVec2(p.x + D(5), p.y + h), kMenuRed, D(3), ImDrawFlags_RoundCornersLeft);
    float right = p.x + w - D(8);
    tp_del_hit_ = false;
    if (deletable) {
      const float dw = D(86), dh = D(40);
      const ImVec2 d0(right - dw, p.y + (h - dh) / 2);
      ImGui::SetCursorScreenPos(d0);
      const bool del = ImGui::InvisibleButton("##tpdel", ImVec2(dw, dh)) && !drag_cancelled_;
      const bool dheld = ImGui::IsItemActive() && !drag_cancelled_;
      const bool sure = tp_confirm_ == key;
      dl->AddRectFilled(d0, ImVec2(d0.x + dw, d0.y + dh), dheld ? IM_COL32(255, 60, 66, 255) : sure ? IM_COL32(235, 40, 48, 255) : kMenuRed, D(3));
      const char* t = sure ? "SURE?" : "DELETE";
      const ImVec2 ts = MenuTextSize(D(17), t);
      MenuText(dl, ImVec2(d0.x + (dw - ts.x) / 2, d0.y + (dh - ts.y) / 2), D(17), IM_COL32_WHITE, t);
      right = d0.x - D(8);
      if (del) tp_del_hit_ = true;
    }
    if (badge >= 0) {
      const char* t = tpage::Badge(badge == 1);
      const float s = 0.78f;
      const ImVec2 ts(ImGui::CalcTextSize(t).x * s, ImGui::GetFontSize() * s);
      const ImVec2 b0(right - ts.x - D(14), p.y + (h - ts.y - D(8)) / 2), b1(right, b0.y + ts.y + D(8));
      dl->AddRectFilled(b0, b1, badge == 1 ? IM_COL32(214, 22, 30, 70) : IM_COL32(0, 0, 0, 0), D(9));
      dl->AddRect(b0, b1, badge == 1 ? kMenuRed : IM_COL32(110, 112, 120, 255), D(9), 0, D(1.5f));
      dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * s, ImVec2(b0.x + D(7), b0.y + D(4)),
                  badge == 1 ? IM_COL32_WHITE : ImGui::GetColorU32(kDim), t);
      right = b0.x - D(8);
    }
    const float line = ImGui::GetTextLineHeight();
    dl->PushClipRect(ImVec2(p.x + D(12), p.y), ImVec2(std::max(p.x + D(40), right), p.y + h), true);
    dl->AddText(ImVec2(p.x + D(16), p.y + h / 2 - line + D(2)), IM_COL32_WHITE, name.c_str());
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.8f, ImVec2(p.x + D(16), p.y + h / 2 + D(3)), ImGui::GetColorU32(kDim), sub.c_str());
    dl->PopClipRect();
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
    ImGui::Dummy(ImVec2(1, D(4)));
    return tap && !tp_del_hit_;
  }

  // SUPERSTARS: the search, CUSTOM ONLY, then every superstar.
  void TronRoster() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float aw = ImGui::GetContentRegionAvail().x, h = D(48), chip = D(118), gap = D(6);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    {  // the search box: a tap asks for the text (Android's text box); the x clears it
      const float sw = aw - chip - gap;
      ImGui::SetCursorScreenPos(o);
      ImGui::SetNextItemAllowOverlap();
      const bool tap = ImGui::InvisibleButton("##tpsearch", ImVec2(sw, h)) && !drag_cancelled_;
      const bool held = ImGui::IsItemActive() && !drag_cancelled_;
      dl->AddRectFilled(o, ImVec2(o.x + sw, o.y + h), held ? IM_COL32(60, 14, 18, 255) : IM_COL32(18, 19, 23, 235), D(3));
      dl->AddRect(o, ImVec2(o.x + sw, o.y + h), IM_COL32(90, 92, 100, 255), D(3), 0, D(1.2f));
      const ImVec2 mc(o.x + D(22), o.y + h / 2 - D(2));  // a magnifier
      dl->AddCircle(mc, D(7), IM_COL32(200, 200, 206, 255), 0, D(2));
      dl->AddLine(ImVec2(mc.x + D(5), mc.y + D(5)), ImVec2(mc.x + D(11), mc.y + D(11)), IM_COL32(200, 200, 206, 255), D(2.5f));
      const bool has = !tp_query_.empty();
      dl->PushClipRect(o, ImVec2(o.x + sw - D(44), o.y + h), true);
      dl->AddText(ImVec2(o.x + D(42), o.y + (h - ImGui::GetTextLineHeight()) / 2), has ? IM_COL32_WHITE : ImGui::GetColorU32(kDim),
                  has ? tp_query_.c_str() : "Search a name or a number");
      dl->PopClipRect();
      bool cleared = false;
      if (has) {
        const ImVec2 x0(o.x + sw - D(42), o.y + D(4));
        ImGui::SetCursorScreenPos(x0);
        cleared = ImGui::InvisibleButton("##tpclear", ImVec2(D(38), h - D(8))) && !drag_cancelled_;
        const ImVec2 c(x0.x + D(19), o.y + h / 2);
        dl->AddLine(ImVec2(c.x - D(6), c.y - D(6)), ImVec2(c.x + D(6), c.y + D(6)), IM_COL32_WHITE, D(2.5f));
        dl->AddLine(ImVec2(c.x - D(6), c.y + D(6)), ImVec2(c.x + D(6), c.y - D(6)), IM_COL32_WHITE, D(2.5f));
        if (cleared) tp_query_.clear(), TronRefilter();
      }
      if (tap && !cleared) platform::PromptText("Search superstars", tp_query_, "tronsearch");
    }
    {  // CUSTOM ONLY
      const ImVec2 a(o.x + aw - chip, o.y);
      ImGui::SetCursorScreenPos(a);
      const bool tap = ImGui::InvisibleButton("##tpcustom", ImVec2(chip, h)) && !drag_cancelled_;
      dl->AddRectFilled(a, ImVec2(a.x + chip, a.y + h), tp_custom_only_ ? IM_COL32(150, 18, 26, 255) : IM_COL32(30, 31, 37, 215), D(3));
      const char* t = "CUSTOM ONLY";
      float px = D(16);
      if (const float tw = MenuTextSize(px, t).x; tw > chip - D(12) && tw > 0) px *= (chip - D(12)) / tw;
      const ImVec2 ts = MenuTextSize(px, t);
      MenuText(dl, ImVec2(a.x + (chip - ts.x) / 2, a.y + (h - ts.y) / 2), px, IM_COL32_WHITE, t);
      if (tap) tp_custom_only_ = !tp_custom_only_, TronRefilter();
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + h));
    ImGui::Dummy(ImVec2(1, D(6)));
    {
      char head[160];
      std::snprintf(head, sizeof head, "%d of %d superstars have a custom tron. Tap one for the card above; DELETE gives him the game's own again.",
                    tpage::CountCustom(tp_rows_), int(tp_rows_.size()));
      Note(head);
    }
    for (int i : tp_shown_) {
      const tpage::Row& r = tp_rows_[size_t(i)];
      const float row_h = D(62);  // (rows far outside the screen are only space: TronListRow's height and gap)
      const ImVec2 cp = ImGui::GetCursorScreenPos();
      if (!ImGui::IsRectVisible(cp, ImVec2(cp.x + 10, cp.y + row_h))) {
        ImGui::Dummy(ImVec2(1, row_h));
        continue;
      }
      std::string sub = "tron " + std::to_string(r.tron);
      if (!r.shared.empty()) sub += ", shared with " + std::to_string(r.shared.size());
      if (r.custom) sub += "  -  " + tpage::FormatLabel(r.ext);
      if (TronListRow(r.id, r.name, sub, r.id == tp_sel_id_, r.custom ? 1 : 0, r.custom)) TronSelect(r.id, -1);
      if (tp_del_hit_) {
        tp_del_hit_ = false;
        if (tp_confirm_ != r.id) {
          tp_confirm_ = r.id;
        } else {
          TronBeforeChange();
          const int n = tfiles::Revert(TronModsDir(), r.tron);
          Log("trons: %s (tron %d) back to the game's own: %d video(s) removed", r.name.c_str(), r.tron, n);
          ShowToast(r.name + ": the game's own tron again", 5000);
          TronsChanged();
          break;  // (the rows are read again)
        }
      }
    }
    if (tp_shown_.empty()) Note(tp_custom_only_ ? "No superstar has a custom tron yet: tap one with CUSTOM ONLY off, then the pencil above."
                                                : "No superstar matches.");
  }

  // NEW TRONS: the custom tron slots (src\tron_slots_ui_core.h: only filled ones are rows; a broken one is a problem with its fix).
  void TronSlots() {
    Note("A new tron gets a number of its own: it replaces nothing. Give it to a superstar you imported (SUPERSTARS > his TRON) or to "
         "anyone through the game's entrance editor (its MOVIE row). MP4, MOV or MKV; a .bik2 too.");
    if (Button("ADD A VIDEO", !TronZipRunning())) {
      tpage::Purpose p;
      p.kind = tpage::Purpose::kAdd;
      TronPick(p);
    }
    for (const auto& s : tp_model_.filled) {
      const std::string sub = "custom tron " + std::to_string(s.id) + "  -  " + tpage::FormatLabel(tfiles::TronExt(s.file));
      if (TronListRow(100000 + s.id, s.name, sub, tp_sel_id_ < 0 && tp_sel_slot_ == s.id, -1, true)) TronSelect(-1, s.id);
      if (tp_del_hit_) {
        tp_del_hit_ = false;
        if (tp_confirm_ != 100000 + s.id) {
          tp_confirm_ = 100000 + s.id;
        } else {
          TronBeforeChange();
          const std::string name = s.name;
          const std::string err = tslots::RemoveSlot(TronModsDir(), s.id);
          Log("trons: remove custom tron %d (%s): %s", s.id, name.c_str(), err.empty() ? "ok" : err.c_str());
          ShowToast(err.empty() ? "Removed: " + name + ". A superstar who had it shows an idle big screen." : "Not removed: " + err, 6000);
          if (tp_sel_slot_ == s.id) tp_sel_slot_ = -1;
          TronsChanged();
          break;  // (the list is read again)
        }
      }
    }
    for (const tslots::Problem& p : tp_model_.problems) {
      ImGui::PushID(p.id);
      ImGui::PushStyleColor(ImGuiCol_Text, kBad);
      ImGui::TextWrapped("%s", p.text.c_str());
      ImGui::PopStyleColor();
      if (p.kind == tslots::Problem::kVideoMissing && Button("ADD ITS VIDEO", !TronZipRunning())) {
        tpage::Purpose pu;
        pu.kind = tpage::Purpose::kRefill, pu.tron = p.id;
        TronPick(pu);
      }
      if (p.kind == tslots::Problem::kNameMissing && Button("GIVE IT A NAME"))
        platform::PromptText("Name in the lists", "Custom tron " + std::to_string(p.id), "tronname:" + std::to_string(p.id));
      ImGui::PopID();
    }
    if (tp_model_.filled.empty() && tp_model_.problems.empty()) Note("None yet: ADD A VIDEO.");
    else Note((std::to_string(tp_model_.filled.size()) + " new tron(s). DELETE removes the video; its number goes to a new one only when all 116 are used.").c_str());
  }
