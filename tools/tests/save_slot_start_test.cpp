// S115 SLOTDIRECT: the unit for src\save_slot_start.h (the game picks the launcher's active save slot itself when it starts on a folder that
// holds slots and no --wwe2k14_shared_root was given). 0 game runs; never Jarrod's save.
//   save_slot_start_test REPO WORKDIR [FROZEN_MIRROR] [--plant 1|2]
// The folders are built with the launchers' own core (src\launcher\save_slots_core.h: MigrateIfNeeded, NewEmpty, SetActive, Delete) and the
// game's answer is checked against the core's (Active, SlotDir, LogoSlotsOf, GameRootArgs): one layout, two readers. FROZEN_MIRROR
// (out\bench\userdata_frozen, what run_list mirrors for every test run) is only READ: the game must start on it exactly as given.
// (e) static: OnConfigurePaths resolves the slot after the game-files search / direct_start::Configure and before MoveCache.
// Planted twins (each must FAIL): --plant 1 ignores slots\migrating.json (a half-moved save would start), --plant 2 ignores slots.json.
// Built and run by tools\tests\save_slot_start_test.ps1. Prints PASS / FAIL lines; exit code 0 = all passed.
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

#include "launcher/save_slots_core.h"
#if defined(_WIN32)
#include <fcntl.h>  // S115 SAVEMOVECOPY: a file held with no read sharing (_wsopen_s _SH_DENYRW)
#include <io.h>
#include <share.h>
#endif

#include <rex/cvar.h>  // the menu layout unit's stub: REXCVAR_DECLARE = extern, REXCVAR_GET = the variable

std::string wwe2k14_shared_root;
int32_t wwe2k14_logo_slots = 100;
std::string wwe2k14_input_script, wwe2k14_live, wwe2k14_equiv, wwe2k14_bink_selftest;  // (review) Unattended: the runs nobody watches

// The two SDK calls Apply makes (rex\cvar.h), on the variables above.
namespace rex::cvar {
enum class Source { kDefault, kConfig, kEnvironment, kCommandLine, kRuntime };
inline std::map<std::string, Source> g_source;
inline bool SetFlagByName(std::string_view name, std::string_view value) {
  if (name == "wwe2k14_shared_root") wwe2k14_shared_root = std::string(value);
  else if (name == "wwe2k14_logo_slots") wwe2k14_logo_slots = std::atoi(std::string(value).c_str());
  else return false;
  g_source[std::string(name)] = Source::kRuntime;
  return true;
}
inline Source GetFlagSource(std::string_view name) {
  const auto it = g_source.find(std::string(name));
  return it == g_source.end() ? Source::kDefault : it->second;
}
}  // namespace rex::cvar

#include "save_slot_start.h"

namespace fs = std::filesystem;
namespace ss = saveslots;
namespace gs = wwe2k14::save_slot_start;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static void Put(const fs::path& f, const std::string& data) {
  fs::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc) << data;
}
static std::string ReadText(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}
static std::string U8(const fs::path& p) {
  const std::u8string s = p.u8string();
  return std::string(s.begin(), s.end());
}
static fs::path Fresh(const fs::path& work, const char* name) {
  const fs::path d = work / name;
  std::error_code ec;
  fs::remove_all(d, ec);
  fs::create_directories(d);
  return d;
}
// The game's answer equals the core's: the slot PLAY starts, its folder, the shared root, the logo count, the flags the launcher passes.
static void SameAsCore(const fs::path& root, const gs::Start& s, const std::string& what) {
  const int a = ss::Active(root);
  const auto args = ss::GameRootArgs(root, a);
  Check(s.kind == gs::Kind::kSlot && s.slot == a && s.user == ss::SlotDir(root, a) && s.shared == ss::SharedRoot(root) &&
            s.logo_slots == ss::LogoSlotsOf(root, a) && args.size() == 2 && args[0] == std::string(ss::kUserDataRootFlag) + U8(s.user) &&
            args[1] == std::string(ss::kSharedRootFlag) + U8(s.shared),
        what + ": the game picks slot " + std::to_string(s.slot) + " (core: " + std::to_string(a) + "), logo slots " +
            std::to_string(s.logo_slots) + " (core: " + std::to_string(a ? ss::LogoSlotsOf(root, a) : 0) + ")");
}

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: save_slot_start_test REPO WORKDIR [FROZEN_MIRROR] [--plant 1|2]\n");
    return 2;
  }
  const fs::path repo = argv[1], work = argv[2];
  fs::path frozen;
  for (int i = 3; i < argc; ++i) {
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) gs::g_plant = std::atoi(argv[++i]);
    else frozen = argv[i];
  }

  // (a) one layout: the names and every slot folder agree with the core
  Check(gs::kMaxSlots == ss::kMaxSlots && std::string(gs::kSlotsDir) == ss::kSlotsDir && std::string(gs::kStateFile) == ss::kStateFile &&
            std::string(gs::kJournal) == ss::kJournal && std::string(gs::kSlotFile) == ss::kSlotFile &&
            gs::kLogoSlots == launcher::kLogoSlots && gs::kLogoSlotsMax == launcher::kLogoSlotsMax,
        "(a) the names: slots, slots.json, migrating.json, slot.json, 10 slots, 20 / 100 logo slots");
  bool dirs = true;
  for (int i = 1; i <= ss::kMaxSlots; ++i) dirs = dirs && gs::SlotDir(work, i) == ss::SlotDir(work, i);
  Check(dirs, "(a) SlotDir 1..10 = the core's");

  // (b) no slots: exactly as given (a plain save folder, an empty slots\ folder, the frozen mirror every test run starts on)
  {
    const fs::path root = Fresh(work, "plain");
    Put(root / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat", "save");
    Check(gs::Decide(root, false).kind == gs::Kind::kAsGiven, "(b) a save folder without slots: as given");
    fs::create_directories(root / "slots");
    Check(gs::Decide(root, false).kind == gs::Kind::kAsGiven, "(b) an empty slots\\ folder (no slots.json, no slot, no journal): as given");
    if (!frozen.empty()) {
      std::error_code ec;
      Check(fs::is_directory(frozen, ec) && !fs::exists(frozen / "slots", ec) && gs::Decide(frozen, false).kind == gs::Kind::kAsGiven,
            "(b) the frozen mirror (" + U8(frozen) + ") has no slots\\: the test runs start on it as given");
    }
  }

#if defined(_WIN32)
  // (b2) S115 SAVEMOVEFAIL: a move Windows refused is put back whole by the core: no record, no slots.json and no slot, so the game plays the
  // folder as given (the save in it), never a slot. S115 SAVEMOVECOPY: a refused rename is copied, so the refusal here is a file NO other
  // program may read (no read sharing): nothing is moved.
  {
    const fs::path denied = Fresh(work, "denied");
    const fs::path f = denied / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat";
    Put(f, "save");
    std::string e;
    {
      int fd = -1;
      _wsopen_s(&fd, f.c_str(), _O_RDONLY | _O_BINARY, _SH_DENYRW, 0);
      e = ss::MigrateIfNeeded(denied);
      if (fd >= 0) _close(fd);
    }
    Check(!e.empty() && !fs::exists(denied / "slots" / ss::kStateFile) && !ss::MoveUnfinished(denied) &&
              gs::Decide(denied, false).kind == gs::Kind::kAsGiven && ReadText(f) == "save",
          "(b2) a refused move, put back: no slots.json, no slot, no record; the game plays the save in the folder as given (" + e + ")");
  }
  // (b3) S115 SAVEMOVECOPY: a program that only reads a file in the save (read sharing on, delete sharing off) refused the rename AND the
  // delete: the core copied the save into slot 1 and listed the original as a leftover. The game plays slot 1 (as the launcher's PLAY), on
  // this start and after a second launcher start; it never takes the original for the save. Planted twin (the core's 10: the leftover taken
  // for a save): the second launcher start moves it into slot 2 and the game would play that one.
  for (const int plant : {0, 10}) {
    const fs::path copied = Fresh(work, plant ? "copied10" : "copied");
    const fs::path f = copied / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat";
    Put(f, "save");
    std::ifstream held(f, std::ios::binary);
    const std::string e = ss::MigrateIfNeeded(copied);
    const gs::Start first = gs::Decide(copied, false);
    ss::detail::g_plant = plant;
    const std::string e2 = ss::MigrateIfNeeded(copied);  // (a second launcher start, the reader still there)
    ss::detail::g_plant = 0;
    const gs::Start s = gs::Decide(copied, false);
    const bool ok = e.empty() && e2.empty() && fs::exists(f) && ss::LeftoverItems(copied) == std::vector<std::string>{"E000012345678901"} &&
                    first.kind == gs::Kind::kSlot && first.slot == 1 && s.kind == gs::Kind::kSlot && s.slot == 1 && !ss::SlotExists(copied, 2) &&
                    ReadText(ss::SlotDir(copied, 1) / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat") == "save";
    if (plant) {
      Check(!ok && s.slot == 2, "(b3) planted twin (the leftover taken for a save): the game would play slot 2; the check below would catch it");
      continue;
    }
    Check(ok, "(b3) a copied move whose original could not be deleted: the game plays slot 1, never the original (" + e + e2 + ")");
    SameAsCore(copied, s, "(b3) a copied move");
  }
#endif

  // (c) the launcher moved the save into slot 1: the game follows it
  const fs::path root = Fresh(work, "root");
  Put(root / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat", "save");
  Put(root / "keybinds.toml", "binds");
  Check(ss::MigrateIfNeeded(root).empty() && ss::Active(root) == 1, "(c) set-up: the core moved the save into slot 1");
  SameAsCore(root, gs::Decide(root, false), "(c) after the move");
  Check(gs::Decide(root, true).kind == gs::Kind::kAsGiven, "(c) --wwe2k14_shared_root given: as given (explicit flags win)");
  Check(gs::Decide(ss::SlotDir(root, 1), false).kind == gs::Kind::kAsGiven, "(c) started on a slot's own folder: as given");

  // (d) the active slot, a missing one, the logo count
  Check(ss::NewEmpty(root, 3, "Third").empty() && ss::SetActive(root, 3).empty(), "(d) set-up: slot 3 made and chosen");
  SameAsCore(root, gs::Decide(root, false), "(d) slot 3 chosen");
  {
    nlohmann::json meta;
    std::ifstream(ss::SlotDir(root, 3) / ss::kSlotFile) >> meta;
    meta["logo_slots"] = 20;
    std::ofstream(ss::SlotDir(root, 3) / ss::kSlotFile, std::ios::trunc) << meta.dump(1);
  }
  const gs::Start twenty = gs::Decide(root, false);
  SameAsCore(root, twenty, "(d) slot 3 holds a 20-slot logo setting");
  Check(twenty.logo_slots == 20, "(d) the slot's 20 logo slots reach the game's count");
  Check(ss::Delete(root, 3).empty(), "(d) set-up: slot 3 deleted (slots.json still names it)");
  SameAsCore(root, gs::Decide(root, false), "(d) the chosen slot missing: the lowest existing (the core's Active)");

  // (e) Apply: the save folder, the shared root and the logo count, as the launcher would pass them
  {
    fs::path user = root;
    wwe2k14_shared_root.clear();
    wwe2k14_logo_slots = 100;
    rex::cvar::g_source.clear();
    const gs::Start s = gs::Apply(user);
    Check(s.kind == gs::Kind::kSlot && user == ss::SlotDir(root, 1) && wwe2k14_shared_root == U8(root) && wwe2k14_logo_slots == 100 &&
              gs::g_chosen == 1,
          "(e) Apply: user_data_root = slot 1, --wwe2k14_shared_root = the folder given, logo slots = the slot's");
    fs::path again = user;
    gs::Apply(again);
    Check(again == user, "(e) Apply again (the shared root now set): nothing changes");
    wwe2k14_shared_root.clear();
    rex::cvar::g_source.clear();
    rex::cvar::g_source["wwe2k14_logo_slots"] = rex::cvar::Source::kCommandLine;
    wwe2k14_logo_slots = 20;
    fs::path user2 = root;
    gs::Apply(user2);
    Check(user2 == ss::SlotDir(root, 1) && wwe2k14_logo_slots == 20, "(e) --wwe2k14_logo_slots given: kept");
  }

  // (f) never on a half-moved save: the journal, or slots with none there
  {
    const fs::path half = Fresh(work, "half");
    Put(half / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat", "save");
    Check(ss::MigrateIfNeeded(half).empty(), "(f) set-up: a migrated folder");
    Put(half / "slots" / "migrating.json", "{\"target\": 2, \"items\": [], \"files\": []}");
    const gs::Start s = gs::Decide(half, false);
    Check(s.kind == gs::Kind::kRefuse && s.why.find("move has not finished") != std::string::npos,
          "(f) slots\\migrating.json pending: the game refuses (the launcher finishes the move)");
    const fs::path first = Fresh(work, "first");
    Put(first / "E000012345678901" / "545408B2" / "00000001" / "SaveData.dat", "save");
    Put(first / "slots" / "migrating.json", "{\"target\": 1, \"items\": [\"E000012345678901\"], \"files\": []}");
    Check(gs::Decide(first, false).kind == gs::Kind::kRefuse, "(f) a journal before the first slot exists: refused, not started on the root");
    const fs::path none = Fresh(work, "none");
    Check(ss::MigrateIfNeeded(none).empty() && ss::Delete(none, 1).empty() && ss::Active(none) == 0, "(f) set-up: slots.json, no slot");
    const gs::Start n = gs::Decide(none, false);
    Check(n.kind == gs::Kind::kRefuse && n.why.find("none of them") != std::string::npos, "(f) slots.json but no slot: refused");
  }

  // (h) review: a refusal never waits on a click in a run nobody watches (run_list / Surface / phone test runs carry an input script; the
  // equiv and Bink self-tests are headless), and a non-numeric "active" is read as the core reads it (the lowest existing slot)
  {
    Check(!gs::Unattended(), "(h) no input script, live channel or self-test: a player's start (the refusal shows its box)");
    bool each = true;
    for (std::string* v : {&wwe2k14_input_script, &wwe2k14_live, &wwe2k14_equiv, &wwe2k14_bink_selftest}) {
      *v = "x";
      each = each && gs::Unattended();
      v->clear();
    }
    Check(each, "(h) an input script, the live channel, --wwe2k14_equiv or --wwe2k14_bink_selftest: unattended (the refusal only prints and exits 1)");
    Check(ss::NewEmpty(root, 4, "Fourth").empty() && ss::SetActive(root, 4).empty(), "(h) set-up: slot 4 made and chosen");
    Put(root / "slots" / "slots.json", "{\"active\": \"4\"}");
    SameAsCore(root, gs::Decide(root, false), "(h) slots.json \"active\" a string: the lowest existing slot, as the core");
  }

  // (g) static: the start order in OnConfigurePaths and the log line
  {
    const std::string pre = ReadText(repo / "src" / "app" / "app_pre_setup.cpp");
    const std::string post = ReadText(repo / "src" / "app" / "app_post_setup.cpp");
    const size_t fn = pre.find("void Wwe2k14App::OnConfigurePaths("), direct = pre.find("wwe2k14::direct_start::Configure(paths);"),
                 apply = pre.find("wwe2k14::save_slot_start::Apply(paths.user_data_root);"), move = pre.find("wwe2k14::shared_root::MoveCache(");
    Check(fn != std::string::npos && direct != std::string::npos && apply != std::string::npos && move != std::string::npos && fn < direct &&
              direct < apply && apply < move,
          "(g) OnConfigurePaths: direct_start::Configure, then save_slot_start::Apply, then MoveCache");
    Check(post.find("wwe2k14::save_slot_start::g_chosen") != std::string::npos, "(g) OnPostSetup logs the slot the game chose");
  }

  std::printf("%s\n", g_fail ? "FAILED" : "ALL PASS");
  return g_fail ? 1 : 0;
}
