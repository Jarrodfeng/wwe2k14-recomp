// S113 LOGOSLOTS-B: the unit of src/logo_slots_paint_core.h, built and run by tools/tests/logo_slots_paint_test.ps1 (which passes the repo
// root as argv[1] for the static checks). 0 game runs.
//   (a) the layouts at 20 are the game's numbers (holder 0x695CE4, working slot +0x64582C, dirty words +0x695C94, grid 392 bytes, the
//       allocator units) and at 100 hold 100 slots past the blob without overlap;
//   (b) the page step: a literal model of sub_833D08A0's edge test and (page + 1) mod 2 equals EdgeDir / StepPage at 2 pages for every
//       column state; at 10 pages it goes round both ways; a planted twin (mod 2 kept) fails at 10 pages;
//   (c) the side table: slots under 20 and past 99 are never held, Reset clears, Take forgets;
//   (d) static: each hook of src/logo_slots_paint.h defined once there and nowhere else in src (two definitions = a link error), each
//       mid-asm hook named in config/logo_slots_hooks.toml defined with one parameter per register and bool exactly when it may skip,
//       the toml in the manifest's includes, the header included once from src/wwe2k14_app.h.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "logo_slots_paint_core.h"

namespace fs = std::filesystem;
using namespace wwe2k14::logo_slots::paint;

namespace {
int fails = 0;
#define CHECK(x)                                       \
  do {                                                 \
    if (!(x)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #x); \
      ++fails;                                         \
    }                                                  \
  } while (0)

std::string ReadAll(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
size_t Count(const std::string& s, const std::string& w) {
  size_t n = 0;
  for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++n;
  return n;
}

// sub_833D08A0 as its listing reads (0x833D08B4..0x833D0918): the edge test and the page store; returns the page, sets dir.
int GameStep(int prev, int col, int cols, int page, int& dir) {
  dir = 0;
  if (prev == 0 && col == cols - 1) {
    dir = -1;
  } else if (prev == cols - 1 && col == 0) {
    dir = 1;
  }
  if (dir == 0) return page;
  const int x = page + 1;
  return x - (x / 2) * 2;  // srawi / addze / rlwinm / subf: (page + 1) mod 2
}
int TwinStep(int page, int dir, int pages) { (void)dir, (void)pages; return (page + 1) % 2; }  // the planted twin: mod 2 kept
}  // namespace

int main(int argc, char** argv) {
  // (a) layouts
  CHECK(HolderWorking(20) == 0x64582Cu && HolderDirty(20) == 0x695C94u && HolderBytes(20) == 0x695CE4u);
  CHECK(HolderDirty(20) / 4 == 0x1A5725u);  // sub_833D0C10's word index
  CHECK(GridBytes(20) == 392u && Units(392) == 25u && Units(0x695CE4) == 0x695CFu);
  CHECK(HolderWorking(100) == 8u + 100u * kSlot + 4u);  // the working slot right after the 100-slot blob's trailer
  CHECK(HolderDirty(100) + 4u * 99u + 4u == HolderBytes(100) && HolderBytes(100) == 33210020u);
  CHECK(GridBytes(100) == 712u && kGridMarks + 4u * 99u < GridBytes(100));
  CHECK(InSide(20, 100) && InSide(99, 100) && !InSide(19, 100) && !InSide(100, 100) && !InSide(20, 20));

  // (b) the page step
  bool equal2 = true;
  for (int cols = 1; cols <= 6; ++cols)
    for (int prev = 0; prev < cols; ++prev)
      for (int col = 0; col < cols; ++col)
        for (int page = 0; page < 2; ++page) {
          int dir = 0;
          const int game = GameStep(prev, col, cols, page, dir);
          const int d = EdgeDir(prev, col, cols);
          equal2 = equal2 && d == dir && (d == 0 ? page : StepPage(page, d, 2)) == game;
        }
  CHECK(equal2);
  CHECK(StepPage(0, -1, 10) == 9 && StepPage(9, 1, 10) == 0 && StepPage(4, 1, 10) == 5 && StepPage(4, -1, 10) == 3);
  CHECK(StepPage(3, 1, 0) == 3);
  CHECK(TwinStep(4, 1, 10) != StepPage(4, 1, 10));  // the planted twin is caught at 10 pages
  bool round = true;
  for (int p = 0, i = 0; i < 10; ++i) p = StepPage(p, 1, 10), round = round && (i < 9 ? p != 0 : p == 0);
  CHECK(round);

  // (c) the side table
  SideTable t;
  CHECK(t.Get(0x1000, 25) == 0 && t.Owners() == 0);
  t.Set(0x1000, 19, 5);
  t.Set(0x1000, 100, 5);
  CHECK(t.Owners() == 0);
  t.Set(0x1000, 20, 7), t.Set(0x1000, 99, 9), t.Set(0x2000, 20, 3);
  CHECK(t.Get(0x1000, 20) == 7 && t.Get(0x1000, 99) == 9 && t.Get(0x2000, 20) == 3 && t.Get(0x1000, 19) == 0);
  t.Reset(0x2000);
  CHECK(t.Get(0x2000, 20) == 0 && t.Get(0x1000, 20) == 7);
  const SideTable::Row r = t.Take(0x1000);
  CHECK(r[0] == 7 && r[79] == 9 && t.Get(0x1000, 20) == 0 && t.Owners() == 1);

  // (d) static
  if (argc > 1) {
    const fs::path root = argv[1];
    // S115 SPLIT: the hooks live in src/logo_slots_paint.hooks.cpp (tools/compile/hook_units.py); the module's text is the header + its part
    const std::string h = ReadAll(root / "src" / "logo_slots_paint.h") + ReadAll(root / "src" / "logo_slots_paint.hooks.cpp");
    const std::string toml = ReadAll(root / "config" / "logo_slots_hooks.toml");
    CHECK(!h.empty() && !toml.empty());
    std::vector<std::string> hooks;
    const std::regex hook_re(R"(REX_HOOK_RAW\((sub_[0-9A-F]{8})\))");
    for (std::sregex_iterator it(h.begin(), h.end(), hook_re), end; it != end; ++it) hooks.push_back((*it)[1]);
    CHECK(hooks.size() == 16);
    // Every game function that writes or reads the save object's thumbnail words (+112 + 4 slot) by slot is hooked (S113 review:
    // `q field 112 --vtable 0x821BA4F0` names sub_833B01C0, the one-slot rebuild of state 35 after a copy, which the first landing
    // missed: a copy into slot 20+ wrote the in-object table past its 20 words and freed a word of the working slot copy).
    for (const char* f : {"sub_833B01C0", "sub_833B02D8", "sub_833B0420", "sub_833AF478", "sub_833AF560", "sub_833AFA08"}) {
      const bool hooked = Count(h, std::string("REX_HOOK_RAW(") + f + ")") == 1;
      if (!hooked) std::printf("FAIL: the thumbnail-word user %s is not hooked\n", f);
      CHECK(hooked);
    }
    for (const auto& name : hooks) {
      CHECK(Count(h, "REX_HOOK_RAW(" + name + ")") == 1);
      CHECK(Count(h, "__imp__" + name + "(ctx, base)") >= 1);  // the original runs on the 20-slot path
      for (const auto& e : fs::recursive_directory_iterator(root / "src")) {
        if (!e.is_regular_file() || e.path().filename() == "logo_slots_paint.h" || e.path().filename() == "logo_slots_paint.hooks.cpp") continue;
        const std::string ext = e.path().extension().string();
        if (ext != ".h" && ext != ".cpp" && ext != ".inc") continue;
        if (Count(ReadAll(e.path()), "REX_HOOK_RAW(" + name + ")") != 0) {
          std::printf("FAIL: %s is hooked again in %s\n", name.c_str(), e.path().string().c_str());
          ++fails;
        }
      }
    }
    // each toml hook: defined once, one parameter per register, bool exactly with jump_address_on_true
    std::istringstream ts(toml);
    std::string line, name;
    std::map<std::string, std::pair<int, bool>> want;  // name -> (registers, jumps)
    while (std::getline(ts, line)) {
      std::smatch m;
      if (std::regex_search(line, m, std::regex(R"(^name = \"(\w+)\")"))) name = m[1], want[name] = {0, false};
      if (std::regex_search(line, m, std::regex(R"(^registers = \[(.*)\])"))) want[name].first = int(Count(m[1].str(), "\""))/ 2;
      if (line.rfind("jump_address_on_true", 0) == 0) want[name].second = true;
    }
    // this module's four mid-asm hooks; the toml holds other modules' blocks too (S112 LOGOPREVIEW2's wwe2k14_logo_preview_side, defined in
    // src/logo_store_side_preview.hooks.cpp), so the test names its own rather than counting the file (S115 SPLIT-2 review: `want.size() == 4`
    // had been red since that block landed)
    for (const std::string n : {"wwe2k14_logo_marks_a", "wwe2k14_logo_marks_b", "wwe2k14_logo_dirty_rest", "wwe2k14_logo_thumbs_busy"}) {
      const auto it = want.find(n);
      if (it == want.end()) std::printf("FAIL: %s is not a hook of config/logo_slots_hooks.toml\n", n.c_str());
      CHECK(it != want.end());
      if (it == want.end()) continue;
      const auto& w = it->second;
      std::smatch m;
      const std::regex def_re(R"((bool|void) )" + n + R"(\(([^)]*)\))");
      const bool found = std::regex_search(h, m, def_re);
      CHECK(found);
      if (!found) continue;
      CHECK((m[1] == "bool") == w.second);
      CHECK(int(Count(m[2].str(), "PPCRegister&")) == w.first);
      CHECK(Count(h, " " + n + "(") == 1);
    }
    CHECK(Count(ReadAll(root / "wwe2k14_manifest.toml"), "\"config/logo_slots_hooks.toml\"") == 1);
    CHECK(Count(ReadAll(root / "CMakeLists.txt"), "src/logo_slots_paint.hooks.cpp") == 1);  // S115 S3: its part is a unit of the game
  } else {
    std::printf("(static checks skipped: no repo root given)\n");
  }

  std::printf("%s (%d failed)\n", fails ? "FAILED" : "PASSED", fails);
  return fails ? 1 : 0;
}
