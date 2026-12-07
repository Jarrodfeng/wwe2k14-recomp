// S115 GAMEROOT (save slots; docs\research\s115\GAMEROOT.md): the unit of src\shared_root.h and the static check of its sites. Built and run by
// tools\tests\shared_root_test.ps1 (argv[1] = the repo root). 0 game runs.
//   (a) with --wwe2k14_shared_root set, every SHARED path (the SDK's default cache, cache_partition, the achievements file, keybinds.toml)
//       resolves under the shared root and not under the save folder; every PER-SAVE path the pure cores build (the sign store, the side record,
//       the state files, the logo backups) under the save folder and not under the shared root;
//   (b) with the flag empty nothing moves: the root is the save folder, the cache stays, each shared path is the old <user data> one;
//   (c) MoveCache leaves an explicit --cache_root and a cache somewhere else alone; the flag's UTF-8 survives;
//   (d) static: the sites call shared_root (cache_partition, keybinds, achievements, the cache move before direct_start), the per-save Installs
//       keep user_data_root(), the cvar is defined, and no game-side source outside shared_root.h builds a shared folder by hand.
// Planted twins (each must FAIL): `--plant path` builds cache_partition from the save folder in (a); `--plant site` adds a line to the
// OnPostSetup unit's text that builds cache_partition from user_data_root() (d).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "logo_slots.h"
#include "shared_root.h"
#include "sign_store_core.h"
#include "slot_handover_core.h"

int32_t wwe2k14_logo_slots = 100;   // the cvars the included headers declare (the stub's REXCVAR_DECLARE is an extern)
bool wwe2k14_mem_unbound = true;
std::string wwe2k14_shared_root;

namespace fs = std::filesystem;
namespace sr = wwe2k14::shared_root;

static int g_checks = 0, g_failed = 0;
static void Check(bool ok, const std::string& what) {
  ++g_checks;
  if (!ok) ++g_failed;
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
}

static bool Under(const fs::path& p, const fs::path& root) {
  const fs::path rel = p.lexically_normal().lexically_relative(root.lexically_normal());
  return !rel.empty() && rel != fs::path(".") && *rel.begin() != fs::path("..");
}

static std::string ReadSource(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: shared_root_test <repo root> [--plant path|site]\n");
    return 2;
  }
  const fs::path repo = argv[1];
  const std::string plant = argc >= 4 && std::string(argv[2]) == "--plant" ? argv[3] : "";

  const fs::path base = fs::path("C:/") / "wwe_shared_root_test";
  const fs::path user = base / "slots" / "slot03";
  const fs::path shared_dir = base / "shared";

  // (a) the flag set
  const std::u8string flag = shared_dir.u8string();
  wwe2k14_shared_root.assign(flag.begin(), flag.end());
  const fs::path shared = sr::Root(user);
  Check(shared == shared_dir, "(a) Root() = the flag's folder");
  fs::path cache = user / "cache";
  Check(sr::MoveCache(shared, user, true, cache) && cache == shared / "cache", "(a) the SDK's default cache moves to <shared>\\cache");
  struct Named { const char* name; fs::path p; };
  const std::vector<Named> shared_paths = {
      {"cache", cache},
      {"cache_partition", plant == "path" ? user / "cache_partition" : sr::CachePartition(shared)},
      {"achievements", sr::AchievementsFile(shared, 0x545408B2u)},
      {"keybinds.toml", sr::KeybindsFile(shared)},
  };
  for (const Named& n : shared_paths)
    Check(Under(n.p, shared) && !Under(n.p, user), std::string("(a) SHARED ") + n.name + " -> " + n.p.generic_string());
  Check(sr::AchievementsFile(shared, 0x545408B2u).filename() == "545408B2.toml", "(a) the achievements file keeps the SDK's name (title id, 8 upper hex)");
  const std::string key = "0123ABCD";
  const std::vector<Named> per_save = {
      {"superstars\\signs\\<KEY>.bin", wwe2k14::sign_store::SignPath(user, key)},
      {"superstars\\signs\\written.txt", wwe2k14::sign_store::WrittenPath(user)},
      {"superstars\\seats.txt", wwe2k14::slot_handover::RecordPath(user)},
      {"superstars\\state\\<KEY>.bin", wwe2k14::slot_handover::StatePath(user, key)},
      {"logo_backups", wwe2k14::logo_slots::LogoBackupDir(user)},
  };
  for (const Named& n : per_save)
    Check(Under(n.p, user) && !Under(n.p, shared), std::string("(a) PER-SAVE ") + n.name + " -> " + n.p.generic_string());

  // (b) the flag empty: nothing moves
  wwe2k14_shared_root.clear();
  const fs::path same = sr::Root(user);
  Check(same == user, "(b) no flag: Root() = the save folder");
  fs::path cache2 = user / "cache";
  Check(!sr::MoveCache(same, user, true, cache2) && cache2 == user / "cache", "(b) no flag: the cache stays <user data>\\cache");
  Check(sr::CachePartition(same) == user / "cache_partition" && sr::KeybindsFile(same) == user / "keybinds.toml" &&
            sr::AchievementsFile(same, 0x545408B2u) == user / "achievements" / "545408B2.toml",
        "(b) no flag: cache_partition, keybinds.toml and the achievements file are the old <user data> paths");

  // (c) an explicit --cache_root, a cache elsewhere, UTF-8
  fs::path explicit_cache = base / "elsewhere" / "cache";
  Check(!sr::MoveCache(shared_dir, user, false, explicit_cache) && explicit_cache == base / "elsewhere" / "cache",
        "(c) an explicit --cache_root stays (the phone passes one)");
  fs::path explicit_default = user / "cache";
  Check(!sr::MoveCache(shared_dir, user, false, explicit_default) && explicit_default == user / "cache",
        "(c) --cache_root=<user data>\\cache given on the command line stays");
  fs::path other_cache = base / "elsewhere" / "cache";
  Check(!sr::MoveCache(shared_dir, user, true, other_cache) && other_cache == base / "elsewhere" / "cache",
        "(c) a cache not at <user data>\\cache stays");
  const std::string utf8 = "C:/Users/J\xC3\xA9r\xC3\xB4me/shared";
  const std::u8string got = sr::Resolve(utf8, user).u8string();
  Check(std::string(got.begin(), got.end()) == utf8, "(c) the flag's UTF-8 survives into the path");

  // (d) static
  std::string post = ReadSource(repo / "src" / "app" / "app_post_setup.cpp");
  const std::string pre = ReadSource(repo / "src" / "app" / "app_pre_setup.cpp");
  const std::string keys = ReadSource(repo / "src" / "keybinds_save.h");
  const std::string hand = ReadSource(repo / "src" / "cvars" / "cvars_hand.cpp");
  Check(!post.empty() && !pre.empty() && !keys.empty() && !hand.empty(), "(d) the four sources read");
  if (plant == "site") post += "\n    const auto host_path = user_data_root() / \"cache_partition\";\n";
  Check(post.find("wwe2k14::shared_root::CachePartition(wwe2k14::shared_root::Root(user_data_root()))") != std::string::npos,
        "(d) MountCachePartition mounts <shared>\\cache_partition");
  Check(post.find("wwe2k14::keybinds_save::Install(wwe2k14::shared_root::Root(user_data_root()))") != std::string::npos,
        "(d) keybinds_save::Install gets the shared root");
  Check(post.find("SetUnlockSavePath(") != std::string::npos && post.find("wwe2k14::shared_root::AchievementsFile(") != std::string::npos,
        "(d) OnPostSetup re-points the achievements file");
  for (const char* name : {"slot_handover", "seat_bind", "logo_slots_file", "jukebox_custom", "logo_store_ext", "title_logo_ext", "arena_logo_ext"})
    Check(post.find(std::string("wwe2k14::") + name + "::Install(user_data_root());") != std::string::npos,
          std::string("(d) PER-SAVE ") + name + "::Install keeps user_data_root()");
  const size_t xdet = pre.find("wwe2k14::xdet_check::ConfigurePaths(paths);"), move = pre.find("wwe2k14::shared_root::MoveCache("),
               direct = pre.find("wwe2k14::direct_start::Configure(paths);");
  Check(xdet != std::string::npos && move != std::string::npos && direct != std::string::npos && xdet < direct && direct < move,
        "(d) OnConfigurePaths moves the cache after the tester profile and after direct_start (S115 SLOTDIRECT: the save folder is final there)");
  Check(keys.find("shared_root::KeybindsFile(") != std::string::npos, "(d) keybinds_save names its file through shared_root");
  Check(hand.find("REXCVAR_DEFINE_STRING(wwe2k14_shared_root") != std::string::npos, "(d) the cvar is defined (src\\cvars\\cvars_hand.cpp)");
  // No game-side source builds a shared folder by hand (the launchers are SLOTCORE's: src\launcher, src\launcher_mobile).
  std::vector<std::string> hand_built;
  const fs::path src = repo / "src";
  for (const auto& e : fs::recursive_directory_iterator(src)) {
    if (!e.is_regular_file()) continue;
    const std::string ext = e.path().extension().string();
    if (ext != ".h" && ext != ".cpp" && ext != ".inc") continue;
    const std::string rel = e.path().lexically_relative(src).generic_string();
    if (rel == "shared_root.h" || rel.rfind("launcher/", 0) == 0 || rel.rfind("launcher_mobile/", 0) == 0) continue;
    const std::string text = rel == "app/app_post_setup.cpp" ? post : ReadSource(e.path());
    for (const char* name : {"/ \"cache_partition\"", "/ \"keybinds.toml\"", "/ \"achievements\""})
      if (text.find(name) != std::string::npos) hand_built.push_back(rel + " " + name);
  }
  std::string list;
  for (const std::string& h : hand_built) list += " " + h;
  Check(hand_built.empty(), "(d) no game-side source builds a shared folder from a root by hand" + list);

  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
