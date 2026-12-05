// S112 SUPERDELETE (docs\research\s112\SUPERDELETE.md; Jarrod: "two buttons simply REMOVE which is current behavior, and DELETE which also
// deleted the file in the mods folder as well"). The ONE rule both launchers and the importer window use: which files are a superstar's own.
//
// What REMOVE does (SavePack -> lib::SaveCards): his entry leaves the list, his library folder (card, rows.bin, his own file, the pictures) is
// deleted, his seat is retired when his files were ever made for it (a save may hold his row). What it LEAVES: the files under
// <mods>\superstars\sources\ his entry names (the copy ExtractSource made of the pac he was imported from, until a build makes his own file; his
// attire rows' ring / entrance pacs always), and no later build takes them (BuildPackImpl's clean-up removes only a file a card named when that
// build began).
//
// DELETE = REMOVE, then exactly those files: a regular file inside <mods>\superstars\sources\, named by his entry, named by no other entry of the
// list (two imports of the same bytes share one copy: ExtractSource reuses it), and only while no library folder is a problem (the build's own
// clean-up rule: an unreadable folder may name one). Never a file outside sources\ (one the player placed in the mods folder himself, an old
// list's path elsewhere). Each file goes to `recycle` (the Recycle Bin on the PC; on the phone deleted for good, S112 DELETEREAL DeleteForGood).
// Not while a build holds <mods>\superstars\build.lock (BuildLock's rule, a lock older than 10 minutes is taken over): it reads those files.
//
// UNITY INCLUDE: importer_core.cpp includes this inside `namespace importer`, after library.h (LoadPack's list, BuildLock, PathU8, Lower,
// U8Path). Declared in importer_core.h. Host unit: tools\importer\star_delete_cases.h (test_core --delete-cases).
#pragma once

namespace stardel {

inline std::string Key(const fs::path& p) {
  std::string t = Lower(PathU8(p.lexically_normal()));
  for (char& ch : t)
    if (ch == '/') ch = '\\';
  return t;
}
// The files an entry names: his source and his attire rows' pacs (rows 1.. ring, every row's entrance), as LoadPack resolved them.
inline std::vector<std::string> NamedBy(const Superstar& s) {
  std::vector<std::string> v;
  if (!s.source_pac.empty()) v.push_back(s.source_pac);
  for (const std::string& p : lib::RowFiles(s)) v.push_back(p);
  return v;
}
inline bool Within(std::string dir, const std::string& f, char sep) {
  if (dir.empty() || f.empty()) return false;
  if (dir.back() != sep) dir += sep;
  return f.size() > dir.size() && f.compare(0, dir.size(), dir) == 0;
}
// Where a path really is (junctions and links followed; the file itself may be missing): "" when it cannot be resolved.
inline std::string RealKey(const fs::path& p, bool may_be_missing) {
  std::error_code ec;
  const fs::path r = may_be_missing ? fs::weakly_canonical(p, ec) : fs::canonical(p, ec);
  if (ec || r.empty()) return {};
#ifdef _WIN32
  return Key(r);
#else
  return PathU8(r);  // (the phone: a folder name in another case is another folder)
#endif
}
// Inside <root>\sources\ by its name (`..` folded, any case) AND where it really is (S112 SUPERDELETE review: a junction or link in the
// sources folder leads elsewhere; the unit's `junction` scene took a file outside the mods folder through one). Unresolvable = not inside.
inline bool InSources(const fs::path& root, const std::string& file) {
  if (!Within(Key(root / "sources"), Key(U8Path(file)), '\\')) return false;
#ifdef _WIN32
  const char sep = '\\';
#else
  const char sep = '/';
#endif
  return Within(RealKey(root / "sources", false), RealKey(U8Path(file), true), sep);
}
// A build holds the lock now (BuildLock's rule: a lock older than 10 minutes is a build that died).
inline bool LockHeld(const fs::path& root) {
  std::error_code ec;
  const auto t = fs::last_write_time(root / "build.lock", ec);
  return !ec && fs::file_time_type::clock::now() - t <= std::chrono::minutes(10);
}

inline bool OwnFiles(const fs::path& root, const PackState& st, size_t who, std::vector<std::string>& files, std::string& why) {
  files.clear();
  if (who >= st.stars.size()) return why = "he is no longer in the pack", false;
  if (!st.problems.empty()) return why = "a library folder cannot be read, and it may name his files: " + st.problems.front(), false;
  std::set<std::string> others, seen;
  // (review) each file by its name AND by where it really is: two names of one file (a link, a short name) are one file
  if (g_delete_plant != 1)
    for (size_t i = 0; i < st.stars.size(); ++i)
      if (i != who)
        for (const std::string& f : NamedBy(st.stars[i])) others.insert(Key(U8Path(f))), others.insert(RealKey(U8Path(f), true));
  others.erase(std::string());
  for (const std::string& f : NamedBy(st.stars[who])) {
    const std::string k = Key(U8Path(f)), real = RealKey(U8Path(f), true);
    if (others.count(k) || others.count(real) || !seen.insert(k).second) continue;
    if (g_delete_plant != 2 && !InSources(root, f)) continue;
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(U8Path(f), ec))) continue;
    files.push_back(f);
  }
  return true;
}

inline std::string RecycleFiles(const fs::path& root, const std::vector<std::string>& files, const RecycleFn& recycle, std::vector<std::string>* gone) {
  if (!files.empty() && !recycle) return "no Recycle Bin on this platform";
  for (const std::string& f : files) {
    if (g_delete_plant != 2 && !InSources(root, f)) return "refusing: " + f + " is not in the superstars\\sources folder";
    std::string err;
    if (!recycle(f, err)) return PathU8(U8Path(f).filename()) + " could not be removed: " + err;
    if (gone) gone->push_back(f);
  }
  return {};
}

}  // namespace stardel

bool OwnSourceFiles(const std::string& mods_dir, const PackState& st, size_t who, std::vector<std::string>& files, std::string& why) {
  try {
    files.clear();
    if (mods_dir.empty()) return why = "no mods folder", false;
    const fs::path root = U8Path(mods_dir) / "superstars";
    if (stardel::LockHeld(root)) return why = "a build of your superstars is running (the importer or the launcher): try again when it has finished", false;
    return stardel::OwnFiles(root, st, who, files, why);
  } catch (const std::exception& e) {
    return why = std::string("could not read his files: ") + e.what(), false;
  }
}

std::string RecycleOwnFiles(const std::string& mods_dir, const std::vector<std::string>& files, const RecycleFn& recycle, std::vector<std::string>* gone) {
  try {
    if (files.empty()) return {};
    if (mods_dir.empty()) return "no mods folder";
    const fs::path root = U8Path(mods_dir) / "superstars";
    BuildLock held(root);  // (he has already left the list: a retry cannot take them, so the sentence says where they are)
    if (!held.ok) return "a build of your superstars has started, so his files stay in the mods folder (superstars\\sources)";
    return stardel::RecycleFiles(root, files, recycle, gone);
  } catch (const std::exception& e) {
    return std::string("could not remove his files: ") + e.what();
  }
}

RemoveResult RemoveSuperstar(const std::string& mods_dir, const std::string& key, int slot, bool delete_files, const RecycleFn& recycle) {
  RemoveResult r;
  try {
    if (mods_dir.empty()) return r.err = "no mods folder", r;
    if (delete_files && !recycle) return r.err = "no Recycle Bin on this platform", r;  // (before he leaves the list, not "removed, but")
    const fs::path root = U8Path(mods_dir) / "superstars";
    std::unique_ptr<BuildLock> held;
    if (delete_files) {  // (DELETE only: REMOVE stays as it was, with no lock)
      held = std::make_unique<BuildLock>(root);
      if (!held->ok) return r.err = held->why, r;
    }
    PackState st;
    std::string err;
    // (importer review: read fresh - the importer may have changed the list since the screen drew it; S110 SEAT-C: by his key, a character with
    // no seat has no slot)
    const bool read = LoadPack(mods_dir, st, err);
    const auto it = std::find_if(st.stars.begin(), st.stars.end(), [&](const Superstar& y) { return !key.empty() ? y.key == key : slot >= 0 && y.slot == slot; });
    if (!read || it == st.stars.end()) return r.err = err.empty() ? std::string("he is no longer in the pack") : err, r;
    std::vector<std::string> files;
    if (delete_files && !stardel::OwnFiles(root, st, size_t(it - st.stars.begin()), files, r.err)) return r;
    st.stars.erase(it);
    st.needs_build = true;
    if (!SavePack(mods_dir, st, err)) return r.err = err, r;
    r.removed = true;
    if (delete_files) r.err = stardel::RecycleFiles(root, files, recycle, &r.gone);
  } catch (const std::exception& e) {
    r.err = std::string("could not change the pack: ") + e.what();
  }
  return r;
}

// S112 DELETEREAL (Jarrod: "Delete should literally just delete the file on Android, we've already got the warning, and part of it was people
// worried about the storage"): the phone's recycle (the launcher's DELETE; the viewer's Plat().recycle, mods_android.cpp DeleteModFile): the
// file is deleted for good, no copy kept anywhere. A folder, a file that is not there, or a delete that fails: false + why, nothing changed.
RecycleFn DeleteForGood() {
  return [](const std::string& file, std::string& err) -> bool {
    const fs::path f = U8Path(file);
    std::error_code ec;
    if (fs::is_directory(fs::symlink_status(f, ec))) return err = "it is a folder", false;
    ec.clear();
    if (g_delete_plant == 3) {  // (test: the old phone recycle, a move into a removed folder beside his folder)
      const fs::path to = f.parent_path().parent_path() / "removed";
      fs::create_directories(to, ec);
      fs::rename(f, to / f.filename(), ec);
      return ec ? (err = "could not delete it: " + ec.message(), false) : true;
    }
    if (fs::remove(f, ec)) return true;
    err = "could not delete it: " + (ec ? ec.message() : std::string("it is not there"));
    return false;
  };
}
