// S115 SLOTPHONE: the unit for src\launcher_mobile\save_slots_phone.h, the phone launcher's save slots (the SAVES page's actions, PLAY's
// flags, export -> import) on the shared core src\launcher\save_slots_core.h. 0 game runs; never Jarrod's save: synthetic saves only.
//   save_slots_phone_test WORKDIR
// WORKDIR is emptied and used for everything. Built and run by tools\tests\save_slots_phone_test.ps1. PASS / FAIL lines; exit 0 = all passed.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "launcher_mobile/save_slots_phone.h"
#include "importer/deflate.h"

namespace fs = std::filesystem;
namespace ss = saveslots;
namespace sp = mlauncher::slotphone;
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
static std::string Native(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
// Every file of the save (IsSaveItem top-level names) under dir: rel -> bytes.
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
// The payload header as the game checks it (sizes, 48 / 55 / 42 / 2, the byte sum): S115 SLOTTRONS, an import that renumbers a song checks it.
static void Header(std::vector<uint8_t>& p) {
  const uint32_t h[6] = {L::kSizeA, L::kSizeB, 48, 55, 42, 2};
  for (int i = 0; i < 6; ++i) Be32(p, size_t(4 * i), h[i]);
  Be32(p, 24, ss::detail::PayloadSum(p));
}
// A synthetic save (as tools\tests\save_slots_test.cpp MakeSave): 2 created superstars (+ 1 attire), songs 6001 (a CAW) and 6002 (a stock
// profile), 2 created arenas, DLC packs 2 + 6, a 20-slot logo file with 3 logos; the sidecars; the shared things beside it.
static void MakeSave(const fs::path& root, char salt = 'a') {
  std::vector<uint8_t> p(L::kPayload, 0);
  for (int i = 0; i < 3; ++i) p[L::kA + L::kCaw + L::kCawStride * size_t(i) + L::kCawUsed] = uint8_t('A' + i);
  Be32(p, L::kA + L::kCaw + L::kCawStride * 2 + L::kCawAttire, 1);
  Be16(p, L::kA + L::kCaw + L::kCawMusic, 6001);
  Be16(p, L::kB + L::kProfile + L::kProfileStride * 5 + L::kProfileMusic, 6002);
  Be32(p, L::kA + L::kCard + L::kCardUsed, 1);
  Be32(p, L::kA + L::kCard + L::kCardStride * 7 + L::kCardUsed, 7);
  Be32(p, L::kB + L::kMask, (1u << 2) | (1u << 6));
  p[L::kPayload - 1] = uint8_t(salt);
  Header(p);
  std::vector<uint8_t> main(L::kMainPrefix);
  for (size_t i = 0; i < main.size(); ++i) main[i] = uint8_t(i * 7 + salt);
  const auto zb = ZlibBlock(p);
  main.insert(main.end(), zb.begin(), zb.end());
  const fs::path t = root / "B13EBABEBABEBABE" / "545408B2";
  PutBytes(t / "00000001" / "SaveData.dat" / "SaveData.Dat", main);
  std::vector<uint8_t> blob(L::kLogoHeader + 20 * L::kLogoSlot + 4, 0);
  for (int s : {0, 3, 19}) Be32(blob, L::kLogoHeader + L::kLogoSlot * size_t(s), 1);
  std::vector<uint8_t> logo;
  const size_t q = blob.size() / 4;
  for (int b = 0; b < 4; ++b) {
    const auto zl = ZlibBlock(std::vector<uint8_t>(blob.begin() + q * b, b == 3 ? blob.end() : blob.begin() + q * (b + 1)));
    logo.insert(logo.end(), zl.begin(), zl.end());
  }
  PutBytes(t / "00000001" / "00PaintTool.pt" / "SaveData.Dat", logo);
  Put(t / "00000001" / "00CustomArena.car" / "SaveData.Dat", std::string(3000, char(salt + 1)));
  Put(t / "Headers" / "00000001" / "SaveData.dat.header", "header");
  Put(root / "superstars" / "seats.txt", "seats");
  Put(root / "titles" / "logos" / "t.lgx", "title logo");
  Put(root / "music" / "jukebox_custom.txt", "choice");
  Put(root / "cache" / "shaders" / "x.bin", "shader");
  Put(root / "achievements" / "545408B2.toml", "ach");
  Put(root / "keybinds.toml", "keys");
  Put(root / "0000000000000000" / "545408B2" / "00000002" / "x.bin", "marketplace content");  // (shared: DLC / title updates)
}
static void MakeMods(const fs::path& mods) {
  Put(mods / "music" / "new" / "slots.txt", "# header\n6001\tKingdom.mp3\n6002\tOther Song.mp3\tOTHER\n");
  Put(mods / "music" / "new" / "Kingdom.mp3", std::string(4000, 'K'));
  Put(mods / "music" / "new" / "Other Song.mp3", std::string(3000, 'O'));
}
static int Count(const std::vector<std::string>& args, const std::string& prefix) {
  int n = 0;
  for (const auto& a : args) n += a.rfind(prefix, 0) == 0;
  return n;
}
static bool Has(const std::vector<std::string>& args, const std::string& a) { return std::find(args.begin(), args.end(), a) != args.end(); }
// The page's wait for a job (the launcher polls once a frame; here a short sleep, 30 s at most).
static bool Wait(const std::shared_ptr<sp::Job>& j) {
  for (int i = 0; i < 6000 && !j->done.load(std::memory_order_acquire); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  return j->done.load(std::memory_order_acquire);
}
static std::shared_ptr<sp::Job> NewJob(sp::Job::Kind k, int slot, const fs::path& zip = {}) {
  auto j = std::make_shared<sp::Job>();
  j->kind = k, j->slot = slot, j->zip = zip;
  return j;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: save_slots_phone_test WORKDIR\n");
    return 2;
  }
  const fs::path w = fs::u8path(argv[1]);
  std::error_code ec;
  // (Windows can answer "not empty" while a just-deleted file is still pending (a scanner holds it): a few tries, 2 s at most)
  for (int i = 0; i < 20 && (fs::remove_all(w, ec), fs::exists(w)); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  if (fs::exists(w)) {  // (a work folder left by an earlier run must go, or the first checks read its state)
    std::printf("FAIL  cannot empty the work folder %s: %s\n", U8(w).c_str(), ec.message().c_str());
    return 2;
  }
  fs::create_directories(w);

  // ---------------------------------------------------------------- the launcher's start
  const fs::path R = w / "saves";  // (the phone's <app>/.local/share/wwe2k14; short: a slot backup path must stay under Windows' 260)
  MakeSave(R);
  const auto save = SaveSnap(R);
  Check(sp::Startup(R, "migrate").empty() && !fs::exists(R / "slots") && SaveSnap(R) == save,
        "start while a 0.5.x folder is still to be copied in: nothing moves, no slot is made");
  Check(sp::Startup(R, "app").empty() && ss::Active(R) == 1 && SaveSnap(ss::SlotDir(R, 1)) == save && SaveSnap(R).empty(),
        "start: the save in the save folder moves into slot 1, byte for byte, and it is active");
  Check(Get(R / "keybinds.toml") == "keys" && fs::exists(R / "cache" / "shaders" / "x.bin") && fs::exists(R / "achievements" / "545408B2.toml"),
        "start: keybinds.toml, cache and achievements stay in the save folder (the shared root)");
  Check(Get(R / "0000000000000000" / "545408B2" / "00000002" / "x.bin") == "marketplace content" &&
            !fs::exists(ss::SlotDir(R, 1) / "0000000000000000"),
        "start: the marketplace content folder (0000000000000000) stays in the shared root, not in the slot");
  Check(sp::Startup(R, "app").empty() && ss::Active(R) == 1 && !ss::SlotExists(R, 2), "start again: nothing more happens");
  {
    const fs::path E = w / "fresh";
    Check(sp::Startup(E, "app").empty() && ss::Active(E) == 1 && !ss::Info(E, 1).has_save, "a fresh phone (no save folder yet): an empty slot 1, active");
  }

  // ---------------------------------------------------------------- a game start's flags
  {
    std::vector<std::string> args = {"--game_data_root=@GAME_FD@", "--user_data_root=/old", "--wwe2k14_logo_slots=20", "--wwe2k14_use_launcher_settings=false"};
    Check(sp::AddSlotArgs(args, R, 1), "PLAY's flags: slot 1 is a slot");
    Check(Count(args, "--user_data_root=") == 1 && Has(args, "--user_data_root=" + Native(ss::SlotDir(R, 1))),
          "PLAY's flags: one --user_data_root, the slot's folder (the one given before is replaced)");
    Check(Count(args, "--wwe2k14_shared_root=") == 1 && Has(args, "--wwe2k14_shared_root=" + Native(R)), "PLAY's flags: --wwe2k14_shared_root = the save folder");
    Check(Count(args, "--wwe2k14_logo_slots=") == 1 && Has(args, launcher::LogoSlotsFlag(ss::LogoSlotsOf(R, 1))),
          "PLAY's flags: one --wwe2k14_logo_slots, the slot's own count (" + std::to_string(ss::LogoSlotsOf(R, 1)) + ")");
    Check(Has(args, "--game_data_root=@GAME_FD@") && Has(args, "--wwe2k14_use_launcher_settings=false"), "PLAY's flags: the other flags are kept");
    std::vector<std::string> none = {"--x=1"};
    Check(!sp::AddSlotArgs(none, R, 0) && none.size() == 1, "no slot (0): nothing added, the start is refused");
  }

  // ---------------------------------------------------------------- DLC on PLAY and on the page
  {
    const std::vector<std::string> needs = ss::Info(R, 1).needs_dlc;
    Check(needs == std::vector<std::string>{"2", "6"}, "slot 1's save was made with packs 2 and 6");
    const std::vector<int> offered = sp::OfferedPacks({1, 2, 3}, {3}, true, false);
    Check(offered == std::vector<int>{1, 2}, "offered: the ready packs not switched off (1, 2)");
    const auto miss = ss::MissingDlc(needs, offered);
    Check(miss == std::vector<std::string>{"6"}, "missing on PLAY: pack 6 (USE MY SUPERSTARS off)");
    const std::string t = sp::MissingDlcText(miss);
    Check(t.find("imported superstars (pack 6)") != std::string::npos && t.find("which is not on") != std::string::npos, "the PLAY card names it: " + t);
    Check(ss::MissingDlc(needs, sp::OfferedPacks({1, 2, 3}, {}, true, true)).empty() && sp::MissingDlcText({}).empty(),
          "USE MY SUPERSTARS on: nothing missing, no card");
    Check(sp::OfferedPacks({1, 2}, {}, false, false).empty() && sp::MissingOnSlot(needs, {}) == "Needs DLC pack 2, imported superstars (pack 6): not on for PLAY",
          "USE MY DLC off: the slot's red line names both packs");
    // (S115 SLOTPHONE review) the importer's own pack id, read from its frame's superstars.txt: only that id is offered
    const std::vector<int> one = sp::OfferedPacks({1, 2}, {}, true, true, 6);
    Check(one == std::vector<int>{1, 2, 6} && ss::MissingDlc({"2", "7"}, one) == std::vector<std::string>{"7"},
          "USE MY SUPERSTARS on, the importer's pack is 6: 6 is offered, 7 is not");
    Check(sp::OfferedPacks({}, {}, false, true, 0).size() == 26 && sp::OfferedPacks({}, {}, false, true, 40).size() == 26,
          "no frame built yet (or an id outside 6..31): every importer id 6..31 counts as offered");
  }

  // ---------------------------------------------------------------- export -> import (the jobs, off the calling thread)
  const fs::path M = w / "mods_here", out = w / "save_export";
  MakeMods(M);
  fs::path zip;
  {
    auto j = sp::Run(NewJob(sp::Job::kExport, 1), [&](sp::Job& jj) { jj.error = sp::Export(R, jj.slot, M, out, "20261207_1405", jj.zip); });
    Check(Wait(j) && j->error.empty() && fs::is_regular_file(j->zip), "EXPORT job: the zip is written (" + j->error + ")");
    zip = j->zip;
    Check(U8(zip.filename()) == "wwe2k14_save_My_save_20261207_1405.zip", "EXPORT: the file is named after the slot (" + U8(zip.filename()) + ")");
    fs::path zip2;
    Check(sp::Export(R, 1, M, out, "20261207_1406", zip2).empty() && !fs::exists(zip) && fs::is_regular_file(zip2),
          "EXPORT again: the last export left in the launcher's folder is cleared");
    zip = w / "picked.zip";  // (the picker's copy: ImportSaves)
    fs::copy_file(zip2, zip, fs::copy_options::overwrite_existing);
  }
  {
    auto j = sp::Run(NewJob(sp::Job::kInspect, 0, zip), [](sp::Job& jj) {
      jj.info = ss::Inspect(jj.zip);
      jj.error = jj.info.error;
    });
    Check(Wait(j) && j->error.empty(), "IMPORT: the picked zip reads (" + j->error + ")");
    Check(j->info.caws == 2 && j->info.arenas == 2 && j->info.logos == 3 && j->info.songs == 2 && j->info.needs_dlc == std::vector<std::string>{"2", "6"},
          "IMPORT: the zip's counts, songs and DLC are shown before the slot is picked");
    const auto lines = sp::ImportLines(j->info, {1, 2});
    Check(lines.size() == 3 && lines[2].find("imported superstars (pack 6) (NOT ON THIS PHONE)") != std::string::npos &&
              lines[2].find("DLC pack 2 (NOT") == std::string::npos,
          "IMPORT: the missing pack is marked, the present one is not: " + (lines.size() == 3 ? lines[2] : std::string("?")));
  }
  Check(sp::FirstFree(R) == 2, "the import's default slot: the first free one (2)");
  const fs::path M2 = w / "mods_other";
  {
    ss::ImportResult r;
    auto j = sp::Run(NewJob(sp::Job::kImport, 2, zip), [&](sp::Job& jj) { jj.error = sp::Import(R, jj.zip, jj.slot, M2, jj.result); });
    Check(Wait(j) && j->error.empty(), "IMPORT job into slot 2 (empty) (" + j->error + ")");
    r = j->result;
    Check(SaveSnap(ss::SlotDir(R, 2)) == save, "IMPORT: slot 2 holds the save byte for byte");
    Check(r.songs_added.size() == 2 && r.clashes.empty() && r.backup.empty(), "IMPORT: both songs go into the other phone's NEW SONGS, no backup");
    const std::string note = sp::SongsNote(r);
    Check(note == "2 songs added to NEW SONGS.", "IMPORT: the page's song line: " + note);
    Check(ss::Active(R) == 1, "IMPORT: the active slot does not change");
  }
  {  // a clash: the importer already has another song 6001
    const fs::path M3 = w / "mods_clash";
    Put(M3 / "music" / "new" / "slots.txt", "6001\tMine.mp3\n");
    Put(M3 / "music" / "new" / "Mine.mp3", std::string(10, 'z'));
    ss::ImportResult r;
    Check(sp::Import(R, zip, 3, M3, r).empty() && r.clashes.size() == 1 && r.clashes[0].save_id == 6001, "IMPORT with a song clash: reported");
    const std::string note = sp::SongsNote(r);
    Check(note.find("number 6001 was already used by a different song here") != std::string::npos && r.clashes[0].renumbered &&
              Get(M3 / "music" / "new" / "Mine.mp3") == std::string(10, 'z'),
          "IMPORT clash: the page says so (S115 SLOTTRONS: the save's song renumbered); the importer's own song is untouched: " + note);
  }
  {  // replace (occupied): a backup first
    ss::ImportResult r;
    Check(sp::Import(R, zip, 2, M2, r).empty() && !r.backup.empty() && fs::is_directory(r.backup) && SaveSnap(ss::SlotDir(R, 2)) == save,
          "IMPORT into a used slot: it is backed up first, then replaced");
  }

  // ---------------------------------------------------------------- the page's other actions
  {
    Check(ss::NewEmpty(R, 4, "Save 4").empty() && ss::SlotExists(R, 4) && sp::SlotLine(ss::Info(R, 4)).rfind("No save yet", 0) == 0,
          "NEW EMPTY SLOT: slot 4, 'No save yet'");
    Check(ss::Rename(R, 4, "Phone save").empty() && ss::Info(R, 4).name == "Phone save", "RENAME: slot 4 is 'Phone save'");
    Check(ss::SetActive(R, 4).empty() && ss::Active(R) == 4, "SET ACTIVE: slot 4");
    std::vector<std::string> args;
    Check(sp::AddSlotArgs(args, R, ss::Active(R)) && Has(args, "--user_data_root=" + Native(ss::SlotDir(R, 4))), "PLAY after SET ACTIVE starts slot 4");
    Check(ss::MarkPlayed(R, 4).empty() && sp::SlotLine(ss::Info(R, 4)).find("Last played 20") != std::string::npos, "PLAY: the slot's last played is written");
    auto j = sp::Run(NewJob(sp::Job::kDuplicate, 1), [&](sp::Job& jj) {
      jj.to = sp::FirstFree(R);
      jj.error = ss::Duplicate(R, jj.slot, jj.to);
    });
    Check(Wait(j) && j->error.empty() && j->to == 5 && SaveSnap(ss::SlotDir(R, 5)) == save, "DUPLICATE job: slot 1 into slot 5, byte for byte");
    Check(ss::Delete(R, 4).empty() && !ss::SlotExists(R, 4) && ss::Active(R) == 1, "DELETE the active slot: PLAY falls back to the lowest slot (1)");
    const std::string line = sp::SlotLine(ss::Info(R, 1));
    Check(line.rfind("2 superstars, 2 arenas, 3 logos", 0) == 0, "a slot's line: its counts first: " + line);
  }

  // ---------------------------------------------------------------- the words
  Check(sp::ExportFileName("My save: #1!", "20261207_1405") == "wwe2k14_save_My_save_1_20261207_1405.zip", "the export's file name keeps letters and digits");
  Check(sp::ExportFileName("", "x") == "wwe2k14_save_slot_x.zip", "an empty name: 'slot'");
  Check(sp::CountsText(1, 0, 2) == "1 superstar, 0 arenas, 2 logos", "counts: singular and plural");

  std::printf("%s\n", g_fail ? "save_slots_phone: FAILURES" : "save_slots_phone: all checks pass");
  return g_fail ? 1 : 0;
}
