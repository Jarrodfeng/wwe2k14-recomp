  // ================================================================ S112 MODSHOME (docs\research\s112\MODSHOME.md): the MODS page's home.
  // Included inside class App (mobile_main.cpp). Jarrod 2026-12-03: "a dedicated enter point via these square images for GAMEPLAY,
  // SUPERSTARS, MUSIC, LOGOS, TRONS. Then the arena viewer should be its own wide button below the squares ... two columns for a vertical
  // phone, three for widescreen". The tiles come from src\launcher\mods_home_core.h's kCategories and are drawn by src\launcher\mods_home.h
  // (shared with the PC launcher); 2 columns when the page is narrow (a phone held upright), 3 when wide (turned), sized from the page's
  // width every frame, so a rotation reflows them. A tile opens its category page (ModsPage); "< MODS" at its top, or Back, returns here.
  // The picture is Jarrod's own art next to the launcher (assets\launcher\mods_tile_bg.jpg in the APK's assets; beside the PC test exe),
  // read the way the logo is; without it the tiles draw a red glow.
  int mods_cat_ = -1;  // -1 the home, else the open category (mods_home::Cat)
  Texture mods_tile_tex_;
  bool mods_tile_tried_ = false;

  // Opens a category page (-1 = the home) through GoPage, so a category page gets the same opening work as the MODS page (scroll to the
  // top, S112 LAUNCHOPT's ModsReadAgain: the folders read again), one hook for every category. GoPage(kMods) sets the home; the category follows it.
  void OpenModsCategory(int cat) {
    GoPage(kMods);
    mods_cat_ = cat;
    if (cat >= 0) Log("mods: %s", mods_home::Name(cat));
  }
  void ModsHomeReset() { mods_tile_tex_.Reset(), mods_tile_tried_ = false; }  // (DeviceReset: the renderer lost its textures)

  mods_home::TileImage ModsTileImage() {
    if (!mods_tile_tried_) {
      mods_tile_tried_ = true;
      size_t n = 0;
      void* bytes = SDL_LoadFile(mods_home::kTileImageFile, &n);  // (Android: the APK's assets)
      if (!bytes)
        if (const char* base = SDL_GetBasePath()) bytes = SDL_LoadFile((std::string(base) + mods_home::kTileImageFile).c_str(), &n);
      std::vector<uint8_t> px;
      int w = 0, h = 0;
      if (bytes && mods_home::DecodeTileImage(static_cast<const unsigned char*>(bytes), n, px, w, h))
        mods_tile_tex_ = MakeTexture(renderer_, px, w, h, SDL_BLENDMODE_NONE);
      if (!mods_tile_tex_.tex) Log("mods tiles: %s not found or unreadable: the tiles draw the red glow", mods_home::kTileImageFile);
      SDL_free(bytes);
    }
    mods_home::TileImage img;
    if (mods_tile_tex_.tex) img.tex = mods_tile_tex_.Ref(), img.w = mods_tile_tex_.w, img.h = mods_tile_tex_.h;
    return img;
  }

  // The home: the tiles, the ARENA VIEWER under them (Session 98, stage C: the viewer in its own activity over this launcher) and the
  // TRON EDITOR under it. S115 TEPHONE (Jarrod 2026-12-06: "Add the phone button"; the PC home's kModsWide, S115 TELAUNCH): the wide
  // buttons, top to bottom; each starts the viewer (StartViewer) with the same arguments plus its `more` ("" = none).
  struct ModsWideButton {
    const char* id;
    const char* name;
    const char* more;
  };
  static constexpr ModsWideButton kModsWide[] = {{"##arenaviewer", "ARENA VIEWER", ""}, {"##troneditor", "TRON EDITOR", "--tron-editor"}};
  static constexpr int kModsWideCount = int(sizeof(kModsWide) / sizeof(kModsWide[0]));

  void ModsHome() {
    ImGui::Dummy(ImVec2(1, D(6)));
    const ImVec2 o = ImGui::GetCursorScreenPos();
    mods_home::Params p;
    p.width = ImGui::GetContentRegionAvail().x, p.unit = D(1), p.wides = kModsWideCount;  // (no height: the page scrolls)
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
      const bool tap = ImGui::InvisibleButton("##modscat", ImVec2(r.w, r.h)) && !drag_cancelled_;
      ImGui::PopID();
      mods_home::TileLook look;
      look.held = ImGui::IsItemActive() && !drag_cancelled_, look.focused = ImGui::IsItemFocused();
      mods_home::DrawTile(dl, a, b, img, mods_home::kCategories[i].name, px, look, D(1), size, text);
      if (tap) OpenModsCategory(mods_home::kCategories[i].id);
    }
    {  // the ARENA VIEWER, the TRON EDITOR under it (S115 TEPHONE)
      const bool ok = game_ok_ && !TronZipRunning();
      float wpx = 0;  // one text size for the wide buttons (they read as a set): the smallest one's
      for (int i = 0; i < kModsWideCount; ++i) {
        const float t = mods_home::WideTextPx(g.wide.w, g.wide.h, kModsWide[i].name, size);
        wpx = i == 0 ? t : std::min(wpx, t);
      }
      for (int i = 0; i < kModsWideCount; ++i) {
        const mods_home::Rect r = g.Wide(i);
        const ImVec2 a(o.x + r.x, o.y + r.y), b(a.x + r.w, a.y + r.h);
        ImGui::SetCursorScreenPos(a);
        ImGui::BeginDisabled(!ok);
        const bool tap = ImGui::InvisibleButton(kModsWide[i].id, ImVec2(r.w, r.h)) && !drag_cancelled_;
        ImGui::EndDisabled();
        mods_home::TileLook look;
        look.enabled = ok, look.held = ok && ImGui::IsItemActive() && !drag_cancelled_, look.focused = ImGui::IsItemFocused();
        mods_home::DrawTile(dl, a, b, img, kModsWide[i].name, wpx, look, D(1), size, text);
        if (tap && ok) {
          if (*kModsWide[i].more) StartViewer({kModsWide[i].more});
          else StartViewer();
        }
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + g.height + D(8)));
    Note("Walk around the arenas and wrestlers of your own game files. One finger looks, two fingers move, pinch goes forward "
         "or back, a tap picks a part. Landscape only; Back leaves it. TRON EDITOR opens it on the trons and the arenas' screens, "
         "your created arenas listed too.");
    if (!game_ok_) Note("Choose your game files first.");
  }

  // A category page's head: "< MODS", back to the home (Back does the same). True when tapped (the page is not drawn this frame).
  bool ModsBackRow() {
    const float h = D(46), px = D(22);
    const char* label = "MODS";
    const float w = D(14) + D(12) + D(10) + MenuTextSize(px, label).x + D(16);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool tap = ImGui::InvisibleButton("##modsback", ImVec2(w, h)) && !drag_cancelled_;
    const bool held = ImGui::IsItemActive() && !drag_cancelled_;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), held ? IM_COL32(120, 16, 22, 255) : IM_COL32(30, 31, 37, 215), D(3));
    if (ImGui::IsItemFocused()) dl->AddRect(p, ImVec2(p.x + w, p.y + h), IM_COL32(255, 255, 255, 160), D(3), 0, D(1.5f));
    const float cx = p.x + D(14), cy = p.y + h / 2;  // the chevron, drawn (the menu face may have no '<')
    dl->AddTriangleFilled(ImVec2(cx, cy), ImVec2(cx + D(12), cy - D(9)), ImVec2(cx + D(12), cy + D(9)), kMenuRed);
    MenuText(dl, ImVec2(cx + D(12) + D(10), p.y + (h - px) / 2), px, IM_COL32_WHITE, label);
    ImGui::Dummy(ImVec2(1, D(2)));
    if (tap) OpenModsCategory(-1);
    return tap;
  }

  // The category pages, one per mods_home_core.h LAUNCHER_MODS_CATEGORIES row (ModsPage's switch calls ModsPage<Id>: a row with no page
  // here does not compile). Each calls the group the one MODS page drew for it.
  void ModsPageGameplay() { GameplayGroup(); }
  void ModsPageSuperstars() { SuperstarsGroup(); }  // Session 98 (Superstar Importer)
  void ModsPageMusic() { MusicGroup(); }            // Lane 286 (custom music on the phone)
  void ModsPageLogos() { LogosGroup(); }            // S113 ANDLOGO (the PC launcher's Mods -> Logos)
  void ModsPageTrons() { TronsPage(); }             // S114 TRONSPHONE (trons_page.inc: the card, the tabs, then TRON PREVIEWS)

  // GAMEPLAY: S111 (Jarrod: "We don't have a toggle for permanent blood on the android launcher. We should add it to the top of the MODS
  // page, with a 'Gameplay Mods' category"): the PC launcher's PERMANENT BLOOD (settings_pages.inc), the same key and flag.
  void GameplayGroup() {
    GroupTitle("GAMEPLAY MODS");
    if (Toggle("PERMANENT BLOOD", s_.permanent_blood,
               "The blood on the mat and the floor stays for the whole match instead of fading after about 10 seconds. "
               "Needs the game's blood option on."))
      Save();
  }
