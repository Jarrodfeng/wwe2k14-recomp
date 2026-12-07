
  // ---------------- S112 MODSHOME (docs\research\s112\MODSHOME.md): the MODS page's home (Jarrod 2026-12-03: "a dedicated enter point via
  // these square images for GAMEPLAY, SUPERSTARS, MUSIC, LOGOS, TRONS. Then the arena viewer should be its own wide button below the
  // squares"). The tiles come from mods_home_core.h's kCategories (2 columns when the page is narrow, 3 when wide, sized to the page so
  // the whole home fits the window); each opens its category page (ModsPage, mods_superstars.inc), whose < BACK comes back here. The
  // picture is Jarrod's own art, built in as RCDATA 104 (CMakeLists.txt, like the logo's 101); without it the tiles draw a red glow.
  int mods_cat_ = -1;  // -1 the home, else the open category (mods_home::Cat)
  ID3D11ShaderResourceView* mods_tile_srv_ = nullptr;
  int mods_tile_w_ = 0, mods_tile_h_ = 0;
  bool mods_tile_tried_ = false;

  // Opens a category page (-1 = the home). A page with tabs sets its own (ModsPage<Id> below).
  void OpenModsCategory(int cat) { mods_cat_ = cat, ReadAgain(); }  // (S112 FRAMEIOCLEAR) a page opens: its disk reads again

  mods_home::TileImage ModsTileImage() {
    if (!mods_tile_tried_) {
      mods_tile_tried_ = true;
      const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(mods_home::kTileImageResource), MAKEINTRESOURCEW(10) /* RT_RCDATA */);
      const HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr;
      const auto* data = static_cast<const unsigned char*>(g ? LockResource(g) : nullptr);
      std::vector<uint8_t> px;
      if (data && mods_home::DecodeTileImage(data, size_t(SizeofResource(nullptr, r)), px, mods_tile_w_, mods_tile_h_))
        mods_tile_srv_ = MakeTexture(px, mods_tile_w_, mods_tile_h_);
      if (!mods_tile_srv_) mods_tile_w_ = mods_tile_h_ = 0;
    }
    mods_home::TileImage img;
    if (mods_tile_srv_) img.tex = ImTextureRef(reinterpret_cast<ImTextureID>(mods_tile_srv_)), img.w = mods_tile_w_, img.h = mods_tile_h_;
    return img;
  }

  // The home: MODS, the tiles, the ARENA VIEWER under them and the TRON EDITOR under it.
  // S115 TELAUNCH (Jarrod 2026-12-06: "simply a 'TRON EDITOR' button in the launcher under arena viewer that shows the previews"): the
  // wide buttons, top to bottom; each starts the Arena Viewer (LaunchArenaViewer) with the same arguments plus its `more`.
  struct ModsWideButton {
    const char* id;
    const char* name;
    const char* tip;
    const char* more;
  };
  static constexpr ModsWideButton kModsWide[] = {
      {"##arenaviewer", "ARENA VIEWER", "Preview arenas, wrestlers and your mods in 3D, without starting the game.", ""},
      {"##troneditor", "TRON EDITOR",
       "The game's trons as previews, in the Arena Viewer's tron editor. No previews yet? Build previews on the TRONS page makes them.",
       "--tron-editor"}};
  static constexpr int kModsWideCount = int(sizeof(kModsWide) / sizeof(kModsWide[0]));

  void ModsHome() {
    const float d = Dpi();
    Heading("MODS", 1.6f);
    if (!asset_viewer_note_.empty()) ImGui::TextUnformatted(asset_viewer_note_.c_str());
    ImGui::Dummy(ImVec2(1, 8 * d));
    const ImVec2 avail = ImGui::GetContentRegionAvail(), o = ImGui::GetCursorScreenPos();
    mods_home::Params p;
    p.width = avail.x, p.height = avail.y - 8 * d, p.unit = d, p.wides = kModsWideCount;
    const mods_home::Grid g = mods_home::Layout(p);
    const mods_home::TileImage img = ModsTileImage();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto size = [this](float px, const char* t) { return MenuTextSize(px, t); };
    auto text = [this](ImDrawList* l, ImVec2 at, float px, ImU32 col, const char* t) { MenuTextRaw(l, at, px, col, t); };
    const float px = mods_home::CategoryTextPx(g.side, size);
    for (int i = 0; i < mods_home::kCategoryCount; ++i) {
      const mods_home::Rect r = g.Tile(i);
      const ImVec2 a(o.x + r.x, o.y + r.y), b(a.x + r.w, a.y + r.h);
      ImGui::SetCursorScreenPos(a);
      ImGui::PushID(i);
      const bool pressed = ImGui::InvisibleButton("##modscat", ImVec2(r.w, r.h));
      ImGui::PopID();
      mods_home::TileLook look;
      look.hover = ImGui::IsItemHovered(), look.held = ImGui::IsItemActive(), look.focused = ImGui::IsItemFocused() && !look.hover;
      mods_home::DrawTile(dl, a, b, img, mods_home::kCategories[i].name, px, look, d, size, text);
      if (pressed) OpenModsCategory(mods_home::kCategories[i].id);
    }
    {  // the ARENA VIEWER (Session 98: wwe2k14_assets.exe beside the launcher; LaunchArenaViewer), the TRON EDITOR under it (S115)
      float wpx = 0;  // one text size for the wide buttons (they read as a set): the smallest one's
      for (int i = 0; i < kModsWideCount; ++i) {
        const float t = mods_home::WideTextPx(g.wide.w, g.wide.h, kModsWide[i].name, size);
        wpx = i == 0 ? t : std::min(wpx, t);
      }
      for (int i = 0; i < kModsWideCount; ++i) {
        const mods_home::Rect r = g.Wide(i);
        const ImVec2 a(o.x + r.x, o.y + r.y), b(a.x + r.w, a.y + r.h);
        ImGui::SetCursorScreenPos(a);
        const bool pressed = ImGui::InvisibleButton(kModsWide[i].id, ImVec2(r.w, r.h));
        mods_home::TileLook look;
        look.hover = ImGui::IsItemHovered(), look.held = ImGui::IsItemActive(), look.focused = ImGui::IsItemFocused() && !look.hover;
        if (look.hover) ImGui::SetTooltip("%s", kModsWide[i].tip);
        mods_home::DrawTile(dl, a, b, img, kModsWide[i].name, wpx, look, d, size, text);
        if (pressed) LaunchArenaViewer(kModsWide[i].more);
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + g.height));
    ImGui::Dummy(ImVec2(1, 4 * d));
  }

  // The category pages, one per mods_home_core.h LAUNCHER_MODS_CATEGORIES row (ModsPage's switch calls ModsPage<Id>: a row with no page
  // here does not compile). Each is its head row (ModsHeadRow, mods_superstars.inc), then the section its tab held on the one MODS page,
  // called as before. A page with tabs sets s.mods_tab (saved: TRONS reopens on TITLES when that was the last one).
  static constexpr const char* kModsOn = "On: your trons, title reveals and music play in the game (one switch for all).";
  static constexpr const char* kModsOff = "Off: every original plays; your files stay in the mods folder.";

  // GAMEPLAY (the phone's GAMEPLAY MODS): PERMANENT BLOOD, the same setting as SETTINGS > IN THE GAME (one key, s.permanent_blood).
  void ModsPageGameplay() {
    if (!ModsHeadRow(ModsHead{})) return;
    ImGui::Dummy(ImVec2(1, 6 * Dpi()));
    OptionToggle("PERMANENT BLOOD", s.permanent_blood, true,
                 "A mod: the blood that drips on the mat and the floor stays for the whole match instead of fading after "
                 "about 10 seconds. Needs the game's blood option on.");
  }
  void ModsPageSuperstars() {
    s.mods_tab = 4;
    ModsHead h;
    h.toggle = "USE MY SUPERSTARS", h.value = &s.superstars, h.save_now = true, h.importer = true;
    h.tip_on = "On: the superstars you built into the pack are in the game (DOWNLOADED SUPERSTARS).";
    h.tip_off = "Off: the game's own roster only; your pack stays in the mods folder.";
    if (ModsHeadRow(h)) SuperstarsTab();
  }
  // Trons, titles and music are all read from the mods folder by --wwe2k14_mods: one switch, on each of their pages (named for what the
  // page holds).
  void ModsPageMusic() {
    s.mods_tab = 3;
    ModsHead h;
    h.toggle = "USE MY MUSIC", h.value = &s.mods, h.tip_on = kModsOn, h.tip_off = kModsOff;
    if (ModsHeadRow(h)) MusicTab();
  }
  void ModsPageLogos() {
    s.mods_tab = 2;
    if (ModsHeadRow(ModsHead{})) LogosTab();
  }
  void ModsPageTrons() {
    if (s.mods_tab != 1) s.mods_tab = 0;  // (its own tabs: TRONS 0, TITLES 1)
    ModsHead h;
    h.tabs = true, h.toggle = "USE MY VIDEOS", h.value = &s.mods, h.tip_on = kModsOn, h.tip_off = kModsOff;
    if (!ModsHeadRow(h)) return;
    if (s.mods_tab == 1) TitlesTab();
    else TronsTab();
  }
