// S112 SUPERDELETE: REMOVE and DELETE of one superstar (src\importer\star_delete.h) on a temp mods folder, no game files.
// Included by test_core.cpp; `importer_test.exe --mods DIR --delete-cases`. Scratch under <DIR>\star_delete_cases (made fresh per scene).
//
// The scene: Alpha (source sources\a.pac; attire rows: row 0 entrance sources\shared.pac, row 1 ring sources\row a.pac, row 1 entrance a file
// OUTSIDE the mods folder), Bravo (source sources\shared.pac: the file Alpha's row also names), Charlie (source a pac the player placed in
// <mods>\superstars himself, not in sources\).
#pragma once

#include <fstream>

static void StarDeleteCases(const std::string& mods_base) {
  std::printf("star delete (SUPERDELETE):\n");
  // (review: absolute, as the launchers' mods folder is: a relative one made the card's outside path resolve under the superstars folder, a
  // file that does not exist, so the outside checks passed on any rule)
  const fs::path base = fs::absolute(fs::u8path(mods_base)) / "star_delete_cases";
  auto U = [](const fs::path& p) {
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
  };
  auto put = [](const fs::path& p, const std::string& t) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary) << t;
  };
  auto has = [](const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
  };
  struct Scene {
    fs::path mods, src, loose, out_file;
    std::string ka, kb, kc;
  };
  auto make = [&](const std::string& name) {
    Scene s;
    std::error_code ec;
    const fs::path d = base / name;
    fs::remove_all(d, ec);
    s.mods = d / "mods", s.src = s.mods / "superstars" / "sources", s.loose = s.mods / "superstars" / "loose c.pac";
    s.out_file = d / "elsewhere" / "x.pac";
    put(s.src / "a.pac", "A"), put(s.src / "row a.pac", "RA"), put(s.src / "shared.pac", "S"), put(s.loose, "C"), put(s.out_file, "X");
    importer::PackState st;
    importer::Superstar a, b, c;
    a.name = "Alpha", a.short_name = "ALPHA", a.slot = 400, a.source_pac = U(s.src / "a.pac");
    a.attires = importer::AttireList(2);
    a.attires[0].ring = a.source_pac, a.attires[0].entrance = U(s.src / "shared.pac");
    a.attires[1].ring = U(s.src / "row a.pac"), a.attires[1].entrance = U(s.out_file);
    b.name = "Bravo", b.short_name = "BRAVO", b.slot = 401, b.source_pac = U(s.src / "shared.pac");
    c.name = "Charlie", c.short_name = "CHARLIE", c.slot = 402, c.source_pac = U(s.loose);
    st.stars = {a, b, c};
    std::string e;
    Say(importer::SavePack(U(s.mods), st, e) && st.stars.size() == 3, "scene " + name + ": the list of 3 written" + (e.empty() ? "" : ": " + e));
    s.ka = st.stars[0].key, s.kb = st.stars[1].key, s.kc = st.stars[2].key;
    return s;
  };
  auto names = [&](const Scene& s) {
    importer::PackState st;
    std::string e;
    std::set<std::string> v;
    if (importer::LoadPack(U(s.mods), st, e))
      for (const auto& x : st.stars) v.insert(x.name);
    return v;
  };
  auto file_names = [](const std::vector<std::string>& v) {
    std::set<std::string> o;
    for (const std::string& f : v) {
      const auto u = fs::u8path(f).filename().u8string();
      o.insert(std::string(u.begin(), u.end()));
    }
    return o;
  };
  auto link_to = [&](const fs::path& link, const fs::path& target) {  // (review) a directory link: a symlink, else (Windows) a junction
    std::error_code ec;
    fs::create_directory_symlink(target, link, ec);
#ifdef _WIN32
    if (ec) std::system(("mklink /J \"" + U(link) + "\" \"" + U(target) + "\" >nul 2>&1").c_str());  // (no symlink right without developer mode)
#endif
  };
  auto all_there = [&](const Scene& s) {
    return has(s.src / "a.pac") && has(s.src / "row a.pac") && has(s.src / "shared.pac") && has(s.loose) && has(s.out_file);
  };
  auto nowhere = [&](const Scene& s, const std::string& name) {  // (S112 DELETEREAL) no file of that name anywhere in the scene's folder
    std::error_code ec;
    for (fs::recursive_directory_iterator it(s.mods.parent_path(), ec), end; !ec && it != end; it.increment(ec))
      if (it->path().filename() == fs::u8path(name)) return false;
    return true;
  };

  {  // REMOVE: today's behaviour: he leaves the list and his library folder goes; every file stays
    const Scene s = make("remove");
    const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, false, {});
    Say(r.removed && r.err.empty() && r.gone.empty(), "REMOVE: removed, nothing moved" + (r.err.empty() ? "" : ": " + r.err));
    Say(names(s) == std::set<std::string>{"Bravo", "Charlie"}, "REMOVE: the list holds Bravo and Charlie");
    Say(!fs::exists(s.mods / "superstars" / "library" / fs::u8path(s.ka)), "REMOVE: his library folder is gone");
    Say(all_there(s), "REMOVE: every source file stays (sources\\, the placed pac, the file outside)");
  }
  {  // DELETE: exactly his own files in sources\, deleted for good (the phone's DeleteForGood); shared / placed / outside files stay
    const Scene s = make("delete");
    const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    Say(r.removed && r.err.empty(), "DELETE Alpha: removed" + (r.err.empty() ? "" : ": " + r.err));
    Say(file_names(r.gone) == std::set<std::string>{"a.pac", "row a.pac"}, "DELETE Alpha: deleted exactly a.pac and row a.pac (" + std::to_string(r.gone.size()) + ")");
    Say(nowhere(s, "a.pac") && nowhere(s, "row a.pac"), "DELETE Alpha: both are gone for good, no copy anywhere in the scene's folder");
    const bool shared_kept = has(s.src / "shared.pac");
    Say(shared_kept, "DELETE Alpha: shared.pac stays (Bravo names it)");
    const bool outside_kept = has(s.out_file);
    Say(outside_kept && has(s.loose), "DELETE Alpha: the file outside the mods folder and Charlie's placed pac stay");
    Say(names(s) == std::set<std::string>{"Bravo", "Charlie"}, "DELETE Alpha: the list holds Bravo and Charlie (as REMOVE)");
    const importer::RemoveResult rb = importer::RemoveSuperstar(U(s.mods), s.kb, 401, true, importer::DeleteForGood());
    Say(rb.removed && file_names(rb.gone) == std::set<std::string>{"shared.pac"} && nowhere(s, "shared.pac"), "DELETE Bravo afterwards: shared.pac goes now (no one else names it)");
    const importer::RemoveResult rc = importer::RemoveSuperstar(U(s.mods), s.kc, 402, true, importer::DeleteForGood());
    Say(rc.removed && rc.gone.empty() && has(s.loose), "DELETE Charlie: removed; his pac outside sources\\ stays (not the importer's copy)");
    Say(names(s).empty(), "the list is empty");
    const importer::RemoveResult again = importer::RemoveSuperstar(U(s.mods), s.kc, 402, true, importer::DeleteForGood());
    Say(!again.removed && again.err == "he is no longer in the pack", "DELETE of one no longer in the list: refused with the launchers' sentence");
  }
  {  // a build holds build.lock: DELETE does nothing; REMOVE as before (no lock)
    const Scene s = make("lock");
    put(s.mods / "superstars" / "build.lock", "superstars build\n");
    const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    Say(!r.removed && r.err.find("another build") != std::string::npos && names(s).size() == 3 && all_there(s), "DELETE while a build runs: nothing changed: " + r.err);
    std::vector<std::string> files;
    std::string why;
    importer::PackState st;
    std::string e;
    importer::LoadPack(U(s.mods), st, e);
    Say(!importer::OwnSourceFiles(U(s.mods), st, 0, files, why) && files.empty(), "the importer's step 1 while a build runs: refused: " + why);
    Say(importer::RemoveSuperstar(U(s.mods), s.ka, 400, false, {}).removed && has(s.mods / "superstars" / "build.lock"), "REMOVE while the lock is there: as before (no lock taken), the lock untouched");
  }
  {  // a library folder that is not a card: DELETE keeps every file (the build's clean-up rule)
    const Scene s = make("problem");
    put(s.mods / "superstars" / "library" / "hand copy" / "card.txt", "key HANDCOPY\n");
    const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    Say(!r.removed && r.err.find("library folder cannot be read") != std::string::npos && names(s).size() == 3 && all_there(s), "DELETE with a problem folder: nothing changed: " + r.err);
  }
  {  // the importer's two steps: OwnSourceFiles before its own REMOVE, RecycleOwnFiles after; a file outside sources\ is refused there too
    const Scene s = make("steps");
    importer::PackState st;
    std::string e, why;
    importer::LoadPack(U(s.mods), st, e);
    size_t ia = 0;
    while (ia < st.stars.size() && st.stars[ia].key != s.ka) ++ia;
    std::vector<std::string> files;
    Say(importer::OwnSourceFiles(U(s.mods), st, ia, files, why) && file_names(files) == std::set<std::string>{"a.pac", "row a.pac"}, "OwnSourceFiles: a.pac and row a.pac");
    std::vector<std::string> gone, bad = {U(s.out_file)};
    const std::string w = importer::RecycleOwnFiles(U(s.mods), bad, importer::DeleteForGood(), &gone);
    Say(!w.empty() && gone.empty() && has(s.out_file), "RecycleOwnFiles: a file outside superstars\\sources is refused: " + w);
    Say(importer::RecycleOwnFiles(U(s.mods), files, importer::DeleteForGood(), &gone).empty() && gone.size() == 2 && nowhere(s, "a.pac"), "RecycleOwnFiles: his two files deleted");
    Say(!has(s.mods / "superstars" / "build.lock"), "RecycleOwnFiles: the lock it took is released");
  }
  {  // (review) another superstar (Charlie) names his file by another path (a junction outside the mods folder leading INTO sources\): still shared, kept
    const Scene s = make("alias");
    const fs::path alias = s.mods.parent_path() / "alias";
    link_to(alias, s.src);
    if (!has(alias / "a.pac")) {
      std::printf("  SKIP alias: no link could be made here\n");
    } else {
      importer::PackState st;
      std::string e;
      importer::LoadPack(U(s.mods), st, e);
      for (auto& x : st.stars)
        if (x.key == s.kc) x.source_pac = U(alias / "a.pac");
      Say(importer::SavePack(U(s.mods), st, e), "alias: Charlie's source names <outside>\\alias\\a.pac (= sources\\a.pac)" + (e.empty() ? "" : ": " + e));
      const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
      Say(r.removed && file_names(r.gone) == std::set<std::string>{"row a.pac"} && has(s.src / "a.pac"),
          "DELETE Alpha while Charlie names a.pac through another path: a.pac stays, only row a.pac moved (" + std::to_string(r.gone.size()) + ")");
    }
    std::error_code ec;
    fs::remove(alias, ec);
  }
  {  // (review) a folder under sources\ that is a junction / link to a folder elsewhere: its file is not in sources\, whatever its name says
    const Scene s = make("junction");
    std::error_code ec;
    const fs::path link = s.src / "link";
    link_to(link, s.out_file.parent_path());
    if (!has(link / "x.pac")) {
      std::printf("  SKIP junction: no link could be made here\n");
    } else {
      importer::PackState st;
      std::string e;
      importer::LoadPack(U(s.mods), st, e);
      for (auto& x : st.stars)
        if (x.key == s.ka) x.attires[1].entrance = U(link / "x.pac");
      Say(importer::SavePack(U(s.mods), st, e), "junction: Alpha's row 1 entrance names sources\\link\\x.pac" + (e.empty() ? "" : ": " + e));
      const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
      Say(r.removed && file_names(r.gone) == std::set<std::string>{"a.pac", "row a.pac"} && has(s.out_file),
          "DELETE through a junction under sources\\: the file it leads to (outside) stays; a.pac and row a.pac moved (" + std::to_string(r.gone.size()) + ")");
    }
    fs::remove(link, ec);  // (the link itself, before the scene's folder goes)
  }
  {  // (review) no recycle: refused before he leaves the list (not "removed, but")
    const Scene s = make("norecycle");
    const importer::RemoveResult r = importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, {});
    Say(!r.removed && names(s).size() == 3 && all_there(s), "DELETE with no recycle: refused, nothing changed: " + r.err);
  }
  {  // (S112 DELETEREAL) the phone's delete: the file is gone for good; a file that is not there, or a folder, fails and nothing changes
    const Scene s = make("gone");
    const importer::RecycleFn del = importer::DeleteForGood();
    std::string e;
    Say(del(U(s.src / "a.pac"), e) && nowhere(s, "a.pac"), "delete: a.pac is gone, no copy of it anywhere" + (e.empty() ? "" : ": " + e));
    e.clear();
    Say(!del(U(s.src / "gone.pac"), e) && !e.empty(), "delete of a file that is not there: fails: " + e);
    e.clear();
    Say(!del(U(s.src), e) && fs::is_directory(s.src) && has(s.src / "row a.pac"), "delete of a folder: refused, the folder and its files stay: " + e);
    // (review) an EMPTY folder: a plain remove would take it, so only DeleteForGood's folder check refuses it (the folder above is refused by
    // the OS anyway: it is not empty)
    std::error_code ec;
    fs::create_directories(s.src / "empty", ec);
    e.clear();
    Say(!del(U(s.src / "empty"), e) && fs::is_directory(s.src / "empty"), "delete of an empty folder: refused, it stays: " + e);
  }
  // planted twins: each check above, on a rule with one guard taken out, fails
  {
    const Scene s = make("twin_shared");
    importer::g_delete_plant = 1;  // another entry's file not kept
    importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    importer::g_delete_plant = 0;
    Say(!has(s.src / "shared.pac"), "planted twin (a file another superstar names is not kept): caught, the shared.pac check fails on it");
  }
  {
    const Scene s = make("twin_outside");
    importer::g_delete_plant = 2;  // the sources\ check left out
    importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    importer::g_delete_plant = 0;
    Say(!has(s.out_file), "planted twin (no superstars\\sources check): caught, the file OUTSIDE the mods folder is taken and the outside check fails on it");
  }
  {
    const Scene s = make("twin_move");
    importer::g_delete_plant = 3;  // (S112 DELETEREAL) the old phone recycle: his files moved into a removed folder, not deleted
    importer::RemoveSuperstar(U(s.mods), s.ka, 400, true, importer::DeleteForGood());
    importer::g_delete_plant = 0;
    Say(!nowhere(s, "a.pac"), "planted twin (DELETE moves his files into a removed folder): caught, the no-copy-anywhere check fails on it");
  }
  std::error_code ec;
  fs::remove_all(base, ec);
}
