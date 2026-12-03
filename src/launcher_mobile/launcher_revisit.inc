  // ================================================================ S112 LAUNCHOPT (docs\research\s112\LAUNCHOPT.md): what the launcher
  // reads from disk while it draws. Included inside class App (mobile_main.cpp), after logos_group.inc.
  // The launcher draws at the display's rate (120 Hz on Jarrod's phone) while a page scrolls or flings, so a page's draw code uses only
  // what it already holds. The folders a page shows change through this launcher's own actions (each resets its read), another process
  // (the Superstar Importer / Arena Viewer in ":viewer", the game in ":game": the launcher comes back to the front after them), or the
  // platform's file-copy events; so they are read when a page opens, when the app comes back (Revisit) and after those events, never on a
  // clock while drawing (before: the MODS page re-listed its folders every 0.7 to 2 s, the SAVES page read state.txt every frame, the
  // settings file was stat'ed every frame, the wrestlers' themes were looked up for every wrestler on every frame).
 public:
  // The app came back to the front (Android's onResume: SDL_EVENT_DID_ENTER_FOREGROUND) or the window got the focus back (a split-screen
  // file manager, the PC test build's viewer window): what another process may have written is read again.
  void Revisit() {
    SyncSuperstarsKey();  // the Superstar Importer's USE MY SUPERSTARS switch (it edits this launcher's settings file)
    ReadTouchLayout();    // (SCROLLFEEL review) the touch editor may have written its file
    ModsReadAgain();
  }

 private:
  // MODS: its folders are read again at its next draw (the superstars pack, the song library and NEW SONGS, the wrestlers' themes, the
  // logo save and staged picks, the tron previews' count).
  void ModsReadAgain() {
    stars_checked_ = {};
    songs_checked_ = {}, lib_checked_ = {};
    theme_of_.clear();
    lg_checked_ = {};
    trons_checked_ = {};
    tp_read_ = false;  // S114 TRONSPHONE: MODS > TRONS (trons_page.inc TronsPageRead)
  }

  // MUSIC > WRESTLERS' THEMES: each wrestler's own theme file (music::ThemeFor: up to 10 file names stat'ed), asked once per wrestler and
  // kept until ModsReadAgain, a library worker answer or ORIGINAL MUSIC clears it.
  std::map<int, fs::path> theme_of_;
  const fs::path& ThemeOf(const fs::path& mods, int id) {
    auto it = theme_of_.find(id);
    if (it == theme_of_.end()) it = theme_of_.emplace(id, music::ThemeFor(mods, id)).first;
    return it->second;
  }

  // MUSIC > LIBRARY: the list as the page draws it, copied from the library (Entries) only after RefreshLibrary has listed the folder again.
  // (The library's entries are written only on this thread: Library::Refresh and SetCurrent.)
  std::vector<musiclib::Entry> lib_entries_;
  bool lib_entries_stale_ = true;

  // SAVES > SNAPSHOTS BEFORE PLAY: which snapshots exist and when they were kept (state.txt), read by ScanSaves and after a new snapshot.
  bool snap_have_[2] = {false, false};
  std::string snap_time_[2];
  void ScanSnapshots() {
    for (int slot = 0; slot < 2; ++slot) {
      std::error_code ec;
      snap_have_[slot] = fs::is_directory(SnapDir(slot), ec);
      snap_time_[slot] = snap_have_[slot] ? SnapTime(slot) : std::string();
    }
  }

  // 30 YEARS: each match's two lines (its title, else its people; the show and the date), made once when the list is read.
  std::vector<std::pair<std::string, std::string>> wm30_lines_;
  void Wm30Lines() {
    wm30_lines_.clear();
    for (const auto& m : wm30_.matches) {
      std::string people;
      for (const auto& x : m.people) people += (people.empty() ? "" : " vs ") + x;
      wm30_lines_.emplace_back(m.title.empty() ? people : m.title, m.show + (m.date.empty() ? "" : "  -  " + m.date));
    }
  }

  // MODS > SUPERSTARS: the list's order (seated first, in seat order; then by name), made when the pack is read.
  std::vector<size_t> stars_order_;
