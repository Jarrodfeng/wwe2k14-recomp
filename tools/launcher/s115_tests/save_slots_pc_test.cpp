// S115 SLOTPC: the unit for the PC launcher's save slots (src\launcher\save_slots_pc.h on src\launcher\save_slots_core.h). 0 game runs, no
// window: it drives the SAVES page's actions (the Page model app\saves.inc draws) and the save flags every PLAY passes (SaveForStart, what
// launcher_core.h GameFlags / HelperPathFlags / DlcFlags send) on a SCRATCH root made here. Never Documents\wwe2k14, never the launcher's
// settings file.
//   save_slots_pc_test WORKDIR        (WORKDIR is emptied and used for everything)
// Built and run by run_save_slots_pc.py, which also builds it against planted copies of save_slots_pc.h (each must FAIL this test).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "launcher/save_slots_pc.h"
#include "importer/deflate.h"
#include "launcher/save_move_why.h"  // S115 SAVEMOVEFAIL (Windows: the cause of a refused move)
#include <fcntl.h>                   // S115 SAVEMOVECOPY: a file held with no read sharing (_wsopen_s _SH_DENYRW)
#include <io.h>
#include <share.h>

namespace fs = std::filesystem;
namespace ss = saveslots;
namespace L = saveslots::save_layout;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static void Put(const fs::path& f, const std::string& data) {
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc) << data;
}
static void PutBytes(const fs::path& f, const std::vector<uint8_t>& d) {
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}
static std::string Get(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
static std::string U8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}
static std::map<std::string, std::string> SaveSnap(const fs::path& dir) {
  std::map<std::string, std::string> m;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return m;
  for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it) {
    if (!it->is_regular_file()) continue;
    const std::string rel = U8(it->path().lexically_relative(dir));
    if (ss::IsSaveItem(rel.substr(0, rel.find('/')))) m[rel] = Get(it->path());
  }
  return m;
}
static void Be16(std::vector<uint8_t>& p, size_t o, uint32_t v) { p[o] = uint8_t(v >> 8), p[o + 1] = uint8_t(v); }
static void Be32(std::vector<uint8_t>& p, size_t o, uint32_t v) {
  p[o] = uint8_t(v >> 24), p[o + 1] = uint8_t(v >> 16), p[o + 2] = uint8_t(v >> 8), p[o + 3] = uint8_t(v);
}
static void Le32(std::vector<uint8_t>& d, uint32_t v) {
  for (int i = 0; i < 4; ++i) d.push_back(uint8_t(v >> (8 * i)));
}
static std::vector<uint8_t> ZlibBlock(const std::vector<uint8_t>& payload) {
  const auto z = importer::deflate::ZlibCompress(payload);
  std::vector<uint8_t> d = {'Z', 'L', 'I', 'B'};
  Le32(d, L::kZlibWord), Le32(d, uint32_t(z.size())), Le32(d, uint32_t(payload.size()));
  d.insert(d.end(), z.begin(), z.end());
  return d;
}
// A synthetic save as the game keeps it in its save folder before slots (the core's unit makes the same one): 2 created superstars, 2
// created arenas, DLC packs 2 + 6, song 6001 on a created superstar, 3 logos; the sidecars; the shared things beside it.
static void MakeLegacySave(const fs::path& root) {
  std::vector<uint8_t> p(L::kPayload, 0);
  for (int i = 0; i < 3; ++i) p[L::kA + L::kCaw + L::kCawStride * size_t(i) + L::kCawUsed] = uint8_t('A' + i);
  Be32(p, L::kA + L::kCaw + L::kCawStride * 2 + L::kCawAttire, 1);
  Be16(p, L::kA + L::kCaw + L::kCawMusic, 6001);
  Be32(p, L::kA + L::kCard + L::kCardUsed, 1);
  Be32(p, L::kA + L::kCard + L::kCardStride * 7 + L::kCardUsed, 7);
  Be32(p, L::kB + L::kMask, (1u << 2) | (1u << 6));
  std::vector<uint8_t> main(L::kMainPrefix);
  for (size_t i = 0; i < main.size(); ++i) main[i] = uint8_t(i * 7);
  const auto zb = ZlibBlock(p);
  main.insert(main.end(), zb.begin(), zb.end());
  const fs::path t = root / "B13EBABEBABEBABE" / "545408B2";
  PutBytes(t / "00000001" / "SaveData.dat" / "SaveData.Dat", main);
  std::vector<uint8_t> blob(L::kLogoHeader + 20 * L::kLogoSlot + 4, 0);
  for (int s : {0, 3, 19}) Be32(blob, L::kLogoHeader + L::kLogoSlot * size_t(s), 1);
  PutBytes(t / "00000001" / "00PaintTool.pt" / "SaveData.Dat", ZlibBlock(blob));
  Put(t / "Headers" / "00000001" / "SaveData.dat.header", "header");
  Put(root / "superstars" / "seats.txt", "seats");
  Put(root / "music" / "jukebox_custom.txt", "choice");
  Put(root / "cache" / "shaders" / "x.bin", "shader");  // shared: stays in the root
  Put(root / "keybinds.toml", "keys");                  // shared: stays in the root
}
// What launcher_core.h Quote does to a value without a trailing backslash.
static std::string Q(const std::string& v) { return "\"" + v + "\""; }

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: save_slots_pc_test WORKDIR\n");
    return 2;
  }
  const fs::path w = fs::u8path(argv[1]);
  std::error_code ec;
  fs::remove_all(w, ec);
  fs::create_directories(w);
  const fs::path root = w / "Saves Root";  // (a space: the flags must quote it)
  const fs::path mods = w / "mods";
  MakeLegacySave(root);
  Put(mods / "music" / "new" / "slots.txt", "6001\tKingdom.mp3\tKINGDOM\n");
  Put(mods / "music" / "new" / "Kingdom.mp3", std::string(4000, 'K'));
  const auto save_before = SaveSnap(root);

  // ---------------------------------------------------------------- startup: the save moves into slot 1 (App::Reload)
  Check(ss::pc::RootOf(fs::path(), w / "default") == w / "default" && ss::pc::RootOf(root, w / "default") == root,
        "the root: the Save folder setting, else the default folder");
  Check(ss::MigrateIfNeeded(root).empty(), "startup: MigrateIfNeeded moves the save in the root into a slot");
  Check(ss::Active(root) == 1 && SaveSnap(ss::SlotDir(root, 1)) == save_before && SaveSnap(root).empty(),
        "startup: slot 1 is active and holds the save byte for byte; nothing of the save is left in the root");
  Check(Get(root / "keybinds.toml") == "keys" && fs::exists(root / "cache" / "shaders" / "x.bin"), "startup: the shared keybinds.toml and cache stay in the root");

  // ---------------------------------------------------------------- the flags PLAY passes (both flags + the logo slots)
  const std::string setting = U8(root);
  {
    const ss::pc::StartSave sv = ss::pc::SaveForStart(root, setting, 20, Q);
    const std::string slot1 = Q(ss::detail::U8Native(ss::SlotDir(root, 1))), shared = Q(ss::detail::U8Native(root));
    Check(sv.slot == 1 && sv.user_data == ss::SlotDir(root, 1), "PLAY: the active slot's folder is the save the game gets");
    Check(sv.flags.size() == 2 && sv.flags[0] == "--user_data_root=" + slot1 && sv.flags[1] == "--wwe2k14_shared_root=" + shared,
          "PLAY: --user_data_root=<slot 1> --wwe2k14_shared_root=<root>, each value quoted (" + (sv.flags.empty() ? std::string() : sv.flags[0]) + ")");
    bool old_root = false;
    for (const std::string& f : sv.flags) old_root = old_root || f == "--user_data_root=" + Q(setting) || f == "--user_data_root=" + shared;
    Check(!old_root, "PLAY: the old save folder (the root itself) is never passed as --user_data_root");
    Check(sv.logo_slots == ss::LogoSlotsOf(root, 1) && sv.logo_slots == launcher::kLogoSlotsMax,
          "PLAY: --wwe2k14_logo_slots is the slot's own count (LogoSlotsOf = " + std::to_string(sv.logo_slots) + "), not the legacy setting (20)");
  }
  {  // a root with no slot (a test run's own save copy): the form before slots
    const fs::path bench = w / "bench_save";
    fs::create_directories(bench);
    const ss::pc::StartSave sv = ss::pc::SaveForStart(bench, U8(bench), 20, Q);
    Check(sv.slot == 0 && sv.flags.size() == 1 && sv.flags[0] == "--user_data_root=" + Q(U8(bench)) && sv.logo_slots == 20,
          "a test run's own save folder (no slots in it) keeps --user_data_root=<that folder> and its own logo count");
    Check(ss::pc::SaveForStart(bench, "", 20, Q).flags.empty(), "the default folder with no slots: no --user_data_root (the game's default)");
  }

  // ---------------------------------------------------------------- the SAVES page
  ss::pc::Page page;
  int wakes = 0;
  page.root = root, page.mods = mods, page.wake = [&wakes] { ++wakes; };
  page.Refresh();
  Check(page.slots.size() == size_t(ss::kMaxSlots) && page.active == 1 && page.slots[0].exists && page.slots[0].caws == 2 &&
            page.slots[0].arenas == 2 && page.slots[0].logos == 3,
        "page: 10 slots listed; slot 1 shows 2 CAWs, 2 created arenas, 3 logos");
  Check(page.NewEmpty() && ss::SlotExists(root, 2) && !ss::Info(root, 2).has_save, "page: NEW EMPTY makes slot 2 (no save yet)");
  Check(page.Rename(2, "  Second  ") && ss::Info(root, 2).name == "Second", "page: RENAME (trimmed)");
  Check(page.SetActive(2) && ss::Active(root) == 2 && page.active == 2, "page: PLAY-active slot 2");
  {
    const ss::pc::StartSave sv = ss::pc::SaveForStart(root, setting, 20, Q);
    Check(sv.slot == 2 && !sv.flags.empty() && sv.flags[0] == "--user_data_root=" + Q(ss::detail::U8Native(ss::SlotDir(root, 2))),
          "PLAY after set active: --user_data_root is slot 2's folder");
    Check(ss::MarkPlayed(root, 2).empty() && !ss::Info(root, 2).last_played.empty() && ss::Info(root, 1).last_played.empty(),
          "PLAY: MarkPlayed stamps only the slot that was started");
  }

  // EXPORT slot 1 -> IMPORT into a new slot, then over an occupied one (confirm, backup)
  const fs::path zip = w / "out" / ss::pc::ExportFileName(ss::Info(root, 1).name);
  fs::create_directories(zip.parent_path());
  Check(zip.filename().u8string() == u8"My save - wwe2k14 save.zip", "export: the file name is \"<slot name> - wwe2k14 save.zip\"");
  Check(ss::pc::ExportFileName("a/b:c?") == "a_b_c_ - wwe2k14 save.zip", "export: characters a file name cannot hold become _");
  Check(page.Export(1, zip) && page.Busy() == (page.BusyKind() == ss::pc::Page::kExport), "export: runs as a long action (busy while it runs)");
  page.Wait();
  Check(!page.message_bad && fs::is_regular_file(zip) && wakes >= 1, "export: the zip is written and the UI is woken (" + page.message + ")");
  Check(page.Inspect(zip, {2}) && page.import_info.name == "My save" && page.import_info.caws == 2 && page.import_info.arenas == 2 &&
            page.import_info.logos == 3,
        "import: Inspect shows the name and the counts");
  Check(page.import_missing.size() == 1 && page.import_missing[0] == "6" && page.import_to == 3,
        "import: DLC pack 2 is offered, pack 6 is marked missing; the target starts at the lowest free slot (3)");
  Check(page.StartImport(), "import: into the free slot 3 starts at once (no confirm)");
  page.Wait();
  Check(!page.message_bad && ss::SlotExists(root, 3) && SaveSnap(ss::SlotDir(root, 3)) == SaveSnap(ss::SlotDir(root, 1)),
        "import: slot 3 holds the exported save byte for byte (" + page.message + ")");
  Check(page.import_done && page.import_zip.empty(), "import: done is flagged for the App (its MUSIC step) and the import form is cleared");
  page.import_done = false;
  Check(page.Inspect(zip, {2, 6}) && page.import_missing.empty(), "import: with pack 6 offered nothing is missing");
  page.import_to = 2;  // slot 2 is in use
  const auto two_before = SaveSnap(ss::SlotDir(root, 2));
  Check(!page.StartImport() && page.confirm_import == 2 && !page.Busy() && ss::Info(root, 2).name == "Second",
        "import over an occupied slot: the first IMPORT only asks");
  Check(page.StartImport(), "import over an occupied slot: the second IMPORT replaces");
  page.Wait();
  Check(!page.message_bad && ss::Info(root, 2).has_save && !page.last_import.backup.empty() && fs::exists(page.last_import.backup / "slot.json"),
        "import over an occupied slot: replaced, and the old slot is backed up first (" + page.message + ")");
  (void)two_before;

  // DUPLICATE
  Check(page.Duplicate(1), "duplicate: starts");
  page.Wait();
  Check(!page.message_bad && ss::SlotExists(root, 4) && SaveSnap(ss::SlotDir(root, 4)) == SaveSnap(ss::SlotDir(root, 1)),
        "duplicate: slot 4 is a byte copy of slot 1 (" + page.message + ")");

  // DELETE: the second click confirms
  Check(!page.Delete(4) && ss::SlotExists(root, 4) && page.confirm_delete == 4, "delete: the first click only asks");
  Check(!page.Delete(3) && ss::SlotExists(root, 3) && ss::SlotExists(root, 4) && page.confirm_delete == 3,
        "delete: a click on another slot asks again for that one (nothing deleted)");
  page.SetActive(1);
  Check(page.confirm_delete == 0, "delete: any other action takes the question back");
  Check(!page.Delete(4) && page.Delete(4) && !ss::SlotExists(root, 4), "delete: the second click on the same slot deletes it");
  Check(page.SetActive(3) && page.Delete(3) == false && page.Delete(3) && ss::Active(root) == 1, "delete: the active slot deleted -> the lowest remaining is active");
  for (int i : {1, 2}) page.Delete(i), page.Delete(i);
  Check(ss::Active(root) == 1 && ss::SlotExists(root, 1) && !ss::Info(root, 1).has_save,
        "delete: with no slot left an empty slot 1 is made (PLAY always has a slot)");

  // ---------------------------------------------------------------- S115 SAVEMOVEFAIL: Windows refuses the move (a file inside the save open)
  // S115 SAVEMOVECOPY: a refused rename is copied, so what still stops the move is a file NO other program may read (no read sharing)
  {
    const fs::path r3 = w / "denied";
    MakeLegacySave(r3);
    const auto before = SaveSnap(r3);
    std::error_code why;
    std::string e;
    {
      int fd = -1;
      _wsopen_s(&fd, (r3 / "B13EBABEBABEBABE" / "545408B2" / "00000001" / "00PaintTool.pt" / "SaveData.Dat").c_str(), _O_RDONLY | _O_BINARY,
                _SH_DENYRW, 0);
      e = ss::pc::MigrateRefusal(r3, mods);
      if (e.empty()) e = ss::MigrateIfNeeded(r3, &why);
      if (fd >= 0) _close(fd);
    }
    Check(!e.empty() && ss::detail::RenameRefused(why) && e.find("00PaintTool.pt/SaveData.Dat") != std::string::npos,
          "a file inside the save no other program may read: refused (" + std::to_string(why.value()) + "), the file named: " + e);
    Check(SaveSnap(r3) == before && !ss::MoveUnfinished(r3) && ss::Active(r3) == 0,
          "a refused move: the whole save is back in the Save folder, no record, no slot (not half-moved: the starts are not refused)");
    const ss::pc::StartSave sv = ss::pc::SaveForStart(r3, "", 20, Q);
    Check(sv.slot == 0 && sv.flags.empty() && sv.user_data == r3 && sv.logo_slots == 20,
          "a refused move: PLAY starts the Save folder as before slots (no slot flags; the default folder = no --user_data_root)");
    {  // S115 SAVEMOVEFAIL review (the main session's call): the SAVES page EXPORTs the save left in the Save folder, read only
      ss::pc::Page p3;
      p3.root = r3, p3.mods = mods;
      p3.Refresh();
      const fs::path z = w / "denied_export.zip";
      Check(p3.root_save && p3.root_facts.save && p3.active == 0 && p3.ExportRoot(z, 20), "a refused move: the page offers the Save folder's save for EXPORT");
      p3.Wait();
      const ss::ImportInfo i = ss::Inspect(z);
      Check(!p3.message_bad && i.error.empty() && i.caws == 2 && SaveSnap(r3) == before && !ss::SlotExists(r3, 1) && !ss::MoveUnfinished(r3),
            "a refused move: EXPORT of the Save folder's save makes a whole zip and changes nothing there: " + p3.message);
      ss::pc::Page p4;  // the Mods folder IS the Save folder: its music\ and titles\ would be taken as the save's
      p4.root = r3, p4.mods = r3;
      p4.Refresh();
      Check(!p4.ExportRoot(w / "denied_mods.zip", 20) && p4.message_bad && !p4.Busy() && !fs::exists(w / "denied_mods.zip"),
            "a refused move: EXPORT refuses when the Mods folder is the Save folder (never the player's mods as the save's)");
    }
    const std::string open = ss::pc::MoveFailHelp(why, false, 0), cfa = ss::pc::MoveFailHelp(why, false, 1),
                      game = ss::pc::MoveFailHelp(why, true, 0), unknown = ss::pc::MoveFailHelp(why, false, -1);
    Check(open.find("does not let other programs read it") != std::string::npos && cfa.find("Controlled folder access is ON") != std::string::npos &&
              game.find("close the game") != std::string::npos && unknown.find("If Windows Security's Controlled folder access is on") != std::string::npos &&
              ss::pc::MoveFailHelp(std::error_code(), false, 1).empty(),
          "the message names the cause: the game running / Controlled folder access on / another program holding a file open");
    // S115 SAVEMOVECOPY review: "another program keeps it to itself" only for what Windows says is held elsewhere (a sharing or lock
    // violation, here the no-read-share holder's); an access denied (the file's permissions, a file being deleted) is not said to be that.
    const std::error_code denied(ERROR_ACCESS_DENIED, std::system_category());
    const std::string denied0 = ss::pc::MoveFailHelp(denied, false, 0), denied_unknown = ss::pc::MoveFailHelp(denied, false, -1);
    Check(why.value() == ERROR_SHARING_VIOLATION && denied0.find("nother program") == std::string::npos &&
              denied_unknown.find("nother program") == std::string::npos && denied_unknown.find("Controlled folder access") != std::string::npos,
          "an access denied is not said to be another program's doing (only a sharing / lock violation is): '" + denied0 + "' / '" + denied_unknown + "'");
    std::printf("(Controlled folder access on this PC: %d; -1 = the setting could not be read)\n", ss::pc::ControlledFolderAccess());
    Check(ss::MigrateIfNeeded(r3).empty() && ss::Active(r3) == 1 && SaveSnap(ss::SlotDir(r3, 1)) == before,
          "the file closed: the next start moves the save into slot 1");
  }

  // ---------------------------------------------------------------- S115 SAVEMOVECOPY: a program that only READS a file in the save
  // (the player's v0.5.4.2 report): the save is copied into slot 1; PLAY starts slot 1; the SAVES page lists the original that could not be
  // deleted yet as a leftover, never as a save in the Save folder (no EXPORT row); the next start deletes it
  {
    const fs::path r5 = w / "reader";
    MakeLegacySave(r5);
    const auto before = SaveSnap(r5);
    ss::pc::Page p5;
    p5.root = r5, p5.mods = mods;
    {
      std::ifstream held(r5 / "B13EBABEBABEBABE" / "545408B2" / "00000001" / "00PaintTool.pt" / "SaveData.Dat", std::ios::binary);
      std::error_code why;
      const std::string e = ss::MigrateIfNeeded(r5, &why);
      p5.Refresh();
      Check(e.empty() && !why && ss::Active(r5) == 1 && SaveSnap(ss::SlotDir(r5, 1)) == before && !p5.root_save &&
                p5.leftovers == std::vector<std::string>{"B13EBABEBABEBABE"},
            "a reader holds a file in the save: copied into slot 1 byte for byte; the page lists the original as a leftover, not as a save " + e);
      const ss::pc::StartSave sv = ss::pc::SaveForStart(r5, "", 20, Q);
      Check(sv.slot == 1 && sv.user_data == ss::SlotDir(r5, 1), "a copied move: PLAY starts slot 1, never the original left in the Save folder");
    }
    p5.Refresh();
    Check(ss::MigrateIfNeeded(r5).empty() && (p5.Refresh(), p5.leftovers.empty()) && SaveSnap(r5).empty() && !ss::SlotExists(r5, 2),
          "the reader closed: the next start deletes the original");
  }

  // ---------------------------------------------------------------- what a first move must never take (MigrateRefusal; SLOTPC review)
  {
    const fs::path r2 = w / "refuse";
    MakeLegacySave(r2);
    Check(ss::pc::MigrateRefusal(r2, w / "mods_elsewhere").empty(), "migration: the game's save in the folder, the mods elsewhere: it may move");
    Check(ss::pc::MigrateRefusal(r2, r2 / "mods").empty(), "migration: a Mods folder beside the save (<root>\\mods, not a save item) does not stop it");
    Check(!ss::pc::MigrateRefusal(r2, r2).empty(), "migration refused: the Mods folder IS the Save folder (its music\\ and titles\\ would move into slot 1)");
    Check(!ss::pc::MigrateRefusal(r2, r2 / "music" / "my mods").empty(), "migration refused: the Mods folder lies inside a save item (music\\)");
    Check(!ss::pc::MigrateRefusal(r2, r2 / "TITLES").empty(), "migration refused: the same, the folder name in another case (Windows)");
    const fs::path typo = w / "typo";
    Put(typo / "music" / "song.mp3", "the player's own song");
    Put(typo / "titles" / "notes.txt", "the player's own file");
    const std::string typo_why = ss::pc::MigrateRefusal(typo, mods);
    Check(!typo_why.empty() && typo_why.find("music") != std::string::npos,
          "migration refused: a folder with music\\ and titles\\ but no save of the game's (a Save folder typed by mistake): " + typo_why);
    Check(Get(typo / "music" / "song.mp3") == "the player's own song", "migration refused: nothing of that folder moved");
    Check(ss::pc::MigrateRefusal(w / "new folder not made yet", mods).empty(), "migration: a new, empty Save folder may get its empty slot 1");
    Check(ss::pc::MigrateRefusal(root, mods).empty(), "migration: a folder that already holds the slots is never refused for its names");
  }

  std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
