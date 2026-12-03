  // ================================================================ S112 FRAMEIOCLEAR (docs\research\s112\FRAMEIOCLEAR.md): what the PC
  // launcher's pages read from disk, and when. Included inside class App (launcher_main.cpp), after advanced_play.inc.
  // The launcher draws at the screen's rate while something moves (a preview playing, the mouse, a scroll), so a page's draw code uses only
  // what it already holds (the phone launcher's LAUNCHOPT rule, launcher_revisit.inc). A page's files change through this launcher's own
  // actions (each resets its read where it writes), the game (PollGame: it closed), a page opening (GoPage, OpenModsCategory), Reload, or
  // another program (the Arena Viewer / Superstar Importer, Explorer, an editor): the launcher becomes the active window again after those
  // (WM_ACTIVATEAPP -> OnFocusBack). Never on a clock while drawing (before: the settings file stat'ed every frame, the superstars folder,
  // NEW SONGS, the tron previews and media, the logo save every 2 s, the custom trons every 1 s, the DLC folder every 10 / 30 s, the
  // ADVANCED command line rebuilt (a folder listing) every frame).
 public:
  // The window became the active one again: what another program may have written is read again.
  void OnFocusBack() {
    SyncSuperstarsKey(true);  // USE MY SUPERSTARS / USE MY LIGHTING (the importer and the Arena Viewer edit this launcher's settings file)
    RefreshOverrides();       // the trons in <mods>\titantron (a file dropped in by hand)
    ReadAgain();
  }

 private:
  // Every page's disk reads are made again at its next draw (each read below keeps its answer until this).
  void ReadAgain() {
    ForgetMedia();  // trons / titles: media, overrides, stills' times, banner pictures, .bik2 headers, the previews' count
    thumb_looked_ = false, banner_tron_ = -1, orig_of_.clear();  // (the shown video's time is looked at again; it is decoded again only if it changed)
    custom_read_ = false;                                         // CUSTOM TRONS
    stars_read_ = false, stars_fit_read_ = false;                 // SUPERSTARS and the check before PLAY
    songs_read_ = false, song_stamp_.clear(), music_of_.clear();  // MUSIC
    logo_read_ = false;                                           // the logo save
    dlc_read_ = false;                                            // the DLC folder
    ship_read_ = false, streamline_in_.clear();                   // the files beside the exe, the Streamline folder
    adv_key_.clear();                                             // ADVANCED's command line
  }

  bool custom_read_ = false, songs_read_ = false, stars_read_ = false, stars_fit_read_ = false, logo_read_ = false, dlc_read_ = false;
  bool previews_read_ = false;
  bool thumb_looked_ = false;  // UpdateThumb: the shown video's file time looked at since the last ReadAgain
  uint64_t stars_seats_landed_ = 0;  // importer::SeatCountsLanded when RefreshStarsFit last asked the seat count
  std::map<int, bool> still_looked_;  // StillImage: the stills whose file time was looked at since the last ForgetMedia

  // A tron's replacement in the mods folder (OverrideFor: up to 4 stats), asked once per tron until ForgetMedia.
  std::map<int, fs::path> override_of_;
  const fs::path& OverrideOf(int tron) {
    auto it = override_of_.find(tron);
    if (it == override_of_.end()) it = override_of_.emplace(tron, OverrideFor(paths_, tron)).first;
    return it->second;
  }
  // A wrestler's entrance music in the mods folder (MusicFor: a stat per audio extension), asked once per wrestler until ReadAgain, an
  // assign (MusicTick) or ORIGINAL MUSIC.
  std::map<int, fs::path> music_of_;
  const fs::path& MusicOf(int id) {
    auto it = music_of_.find(id);
    if (it == music_of_.end()) it = music_of_.emplace(id, MusicFor(paths_, id)).first;
    return it->second;
  }
  // fs::exists, asked once per path until ForgetMedia (the banner strips' preview picture, ADVANCED's folder rows).
  std::map<fs::path, bool> there_;
  bool There(const fs::path& p) {
    auto it = there_.find(p);
    if (it == there_.end()) {
      std::error_code ec;
      it = there_.emplace(p, fs::exists(p, ec)).first;
    }
    return it->second;
  }
  // A .bik2's header (BinkInfo opens the file), read once per file until ForgetMedia.
  std::map<fs::path, VideoInfo> bink_info_;
  const VideoInfo& BinkInfoOf(const fs::path& f) {
    auto it = bink_info_.find(f);
    if (it == bink_info_.end()) it = bink_info_.emplace(f, BinkInfo(f)).first;
    return it->second;
  }
  // The game's own tron / title video (in the game files: a folder or a disc image), read once per id until ReadAgain.
  struct OrigTron {
    bool exists = false;
    VideoInfo info;
  };
  std::map<int, OrigTron> orig_of_;
  const OrigTron& OrigOf(int tron) {
    auto it = orig_of_.find(tron);
    if (it == orig_of_.end()) {
      OrigTron o;
      o.exists = OriginalTronExists(paths_, tron);
      if (o.exists) o.info = OriginalTronInfo(paths_, tron);
      it = orig_of_.emplace(tron, o).first;
    }
    return it->second;
  }
  // GRAPHICS: a Streamline folder has sl.interposer.dll (HasStreamline), asked once per folder text until ReadAgain.
  std::map<std::string, bool> streamline_in_;
  bool StreamlineIn(const std::string& dir) {
    auto it = streamline_in_.find(dir);
    if (it == streamline_in_.end()) it = streamline_in_.emplace(dir, HasStreamline(dir)).first;
    return it->second;
  }
  // The files that come with a build beside the exe: the performance test's route, the determinism check's files, the benchmark's, the FSR
  // runtime. Looked at once until ReadAgain (they were stat'ed every frame on PLAY, GRAPHICS and in the popups).
  struct ShipFiles {
    bool perf = false, check = false, bench = false, fsr = false;
  };
  ShipFiles ship_;
  bool ship_read_ = false;
  const ShipFiles& Ship() {
    if (ship_read_) return ship_;
    ship_read_ = true;
    const fs::path dir = paths_.game_exe.parent_path();
    std::error_code ec;
    ship_.perf = fs::exists(dir / kPerfRoute, ec);
    ship_.check = fs::exists(dir / kCheckDir / "xdet_check.rec", ec) && fs::exists(dir / kCheckDir / "check_route.txt", ec);
    ship_.bench = launcher::bench::MissingFiles(dir).empty();
    ship_.fsr = wwe2k14::gfxs::HasFsrRuntime();
    return ship_;
  }
  // PLAY > ADVANCED's command line: made again when a setting changed (the settings as JSON, in memory) or after ReadAgain; BuildCommand
  // lists the music folder and stats the exe.
  std::string adv_key_;
  Command adv_cmd_;
  const Command& AdvancedCommand() {
    std::string key = json(s).dump();
    if (key != adv_key_) adv_key_ = std::move(key), adv_cmd_ = BuildCommand(s, paths_);
    return adv_cmd_;
  }
