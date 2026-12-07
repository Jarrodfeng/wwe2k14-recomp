// S113 LOGOSLOTS-E: host unit of src\logo_slots_loaders_core.h (the slot map, the arena strip's positions, the strip's index) against
// models of the game's own code, and static checks of the hooks in src\logo_slots_loaders.h and their include. 0 game runs.
// Build: tools\tests\logo_slots_loaders_test.ps1.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "logo_slots_loaders_core.h"

namespace ll = wwe2k14::logo_slots::loaders;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}

// sub_8337F788 / sub_833332F0 as the listing does it (20 slots): the used slots' numbers into a -1-filled 20-word list in order, then
// out[j] = list[r], r stepping 0, 1, .. and back to 0 when it reaches the number used; the answer out[k].
static uint32_t GameMap(uint32_t mask, uint32_t k) {
  int32_t list[20], out[20];
  for (int32_t& v : list) v = -1;
  uint32_t c = 0;
  for (uint32_t i = 0; i < 20; ++i)
    if (mask >> i & 1u) list[c++] = int32_t(i);
  uint32_t r = 0;
  for (uint32_t j = 0; j < 20; ++j) {
    out[j] = list[r];
    r = (r + 1 < c) ? r + 1 : 0;
  }
  return uint32_t(out[k]);
}

static std::string Read(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main(int argc, char** argv) {
  const std::string root = argc > 1 ? argv[1] : ".";

  // 1. The map: the core's rule equals the game's on 20 slots, and holds its shape at 100.
  {
    std::mt19937 rng(14);
    bool same = true;
    for (int t = 0; t < 4000 && same; ++t) {
      const uint32_t mask = t < 3 ? (t == 0 ? 0u : t == 1 ? 0xFFFFFu : 1u << 19) : rng() & 0xFFFFFu;
      for (uint32_t k = 0; k < 20; ++k)
        same = same && ll::UsedAt(20, [&](uint32_t i) { return (mask >> i & 1u) != 0; }, k) == GameMap(mask, k);
    }
    Check(same, "UsedAt(20) = the game's map on 4000 slot patterns, every position (none used -> -1)");
    std::vector<bool> used(100, false);
    used[3] = used[57] = used[99] = true;
    auto u = [&](uint32_t i) { return bool(used[i]); };
    Check(ll::UsedAt(100, u, 0) == 3 && ll::UsedAt(100, u, 1) == 57 && ll::UsedAt(100, u, 2) == 99 && ll::UsedAt(100, u, 3) == 3 &&
              ll::UsedAt(100, u, 97) == 57,
          "UsedAt(100): slots 3, 57, 99 used -> positions 0, 1, 2 then wrapping");
    Check(ll::UsedAt(100, [](uint32_t) { return false; }, 5) == ll::kNone, "UsedAt(100): none used -> kNone");
  }

  // 2. The strip's positions (sub_833806D0 +0x64..+0x1C0).
  {
    auto never = [](int32_t) { return false; };
    int32_t v[5];
    ll::StripPositions(50, 60, false, true, never, v);
    Check(v[0] == 48 && v[1] == 49 && v[2] == 50 && v[3] == 51 && v[4] == 52, "cursor 50 of 60: 48..52");
    ll::StripPositions(0, 60, false, true, never, v);
    Check(v[0] == 58 && v[1] == 59 && v[2] == 0 && v[3] == 1 && v[4] == 2, "cursor 0 of 60 wraps below to 58, 59");
    ll::StripPositions(59, 60, false, true, never, v);
    Check(v[3] == 0 && v[4] == 1, "cursor 59 of 60 wraps above to 0, 1");
    ll::StripPositions(59, 60, true, true, never, v);
    Check(v[2] == 1 && v[3] == 2, "first-is-one: non-negative positions +1, and wrap to +1");
    ll::StripPositions(7, 1, false, true, never, v);
    Check(v[0] == 0 && v[4] == 0, "a list of one: every position 0");
    ll::StripPositions(30, 60, false, true, [](int32_t k) { return k == 29 || k == 28 || k == 31; }, v);
    Check(v[1] == 27 && v[3] == 32, "skipped positions: the second walks down past 29, 28; the fourth up past 31");
    ll::StripPositions(30, 60, false, false, [](int32_t) { return true; }, v);
    Check(v[1] == 29 && v[3] == 31, "no skip test when the page's +2772 is set");
    Check(!ll::StripNeedsUs(19, 60, 20) && ll::StripNeedsUs(20, 60, 20) && ll::StripNeedsUs(59, 60, 20) &&
              !ll::StripNeedsUs(60, 60, 20) && !ll::StripNeedsUs(-1, 60, 20),
          "the hook sets exactly the positions 20 .. count-1 (the game sets those below 20)");
  }

  // 3. The strip's index: the game's read [page + 4 (index + 672)] (32-bit) lands on the side block's texture word.
  {
    bool ok = true;
    const uint32_t pages[] = {0x40001000u, 0x7FFFFFF0u, 0x8F000010u};
    const uint32_t sides[] = {0x40000100u, 0x9A000000u, 0x30000000u};
    for (uint32_t page : pages)
      for (uint32_t side : sides)
        for (uint32_t s : {0u, 19u, 20u, 99u}) {
          const uint32_t idx = ll::StripIndexFor(page, side, 100, s);
          const uint32_t read = uint32_t(((idx + ll::kArenaInObjectTexIndex) << 2) + page);
          ok = ok && read == side + 400u + 4u * s;
        }
    Check(ok, "StripIndexFor: the game's own address arithmetic reaches side + 4N + 4s for pages / blocks on either side");
  }

  // 4. Sizes.
  Check(ll::Units(12) == 1 && ll::Units(0x64582C) == 0x64583 && ll::Units(34632) == 2165,
        "Units = the game's units for 12, 0x64582C, 34632 (sub_83415720 +0x84 / +0xC8 / +0x110)");

  // 4b. The list class's slot readers (sub_8289B158 / sub_8289B130 / sub_8289C358): the core's choice at 20 = the game's on every k,
  //     list state and texture word; at 100 a slot past 20 is shown from its texture word.
  {
    auto game_b158 = [](uint32_t k, uint32_t state, uint32_t tex) {  // sub_8289B158 +0x1C..+0x60
      return k < 20u && (state == 7 || state == 0) && tex != 0;
    };
    bool same = true;
    for (uint32_t k : {0u, 1u, 19u, 20u, 21u, 99u, 100u, 0xFFFFFFFFu})
      for (uint32_t state = 0; state < 9; ++state)
        for (uint32_t tex : {0u, 0x40001000u}) same = same && ll::ListSlotShown(k, 20, state, tex) == game_b158(k, state, tex);
    Check(same, "ListSlotShown(n = 20) = sub_8289B158's choice on every k, list state and texture word");
    Check(ll::ListSlotShown(57, 100, 7, 0x40001000u) && ll::ListSlotShown(99, 100, 0, 0x40001000u) &&
              !ll::ListSlotShown(100, 100, 7, 0x40001000u) && !ll::ListSlotShown(57, 100, 3, 0x40001000u),
          "ListSlotShown(n = 100): slots 20..99 shown when the list is idle or done; 100 and a loading list are not");
  }

  // 5. Static: every hook present, each runs the game's original at 20, and the header is included right after logo_slots.h.
  {
    // S115 SPLIT: the hooks live in src/logo_slots_loaders.hooks.cpp (tools/compile/hook_units.py); the module's text is the header + its part
    const std::string h = Read(root + "/src/logo_slots_loaders.h") + Read(root + "/src/logo_slots_loaders.hooks.cpp");
    const char* hooks[] = {"sub_83333558", "sub_83333420", "sub_833333C8", "sub_83333B48", "sub_83380F60", "sub_833802B0",
                           "sub_8337F788", "sub_83380088", "sub_83380130", "sub_833801A8", "sub_83380248", "sub_833806D0",
                           "sub_8289D1A0", "sub_8289B0C8", "sub_8289BED8", "sub_8289CC90", "sub_83415720", "sub_83416CB0",
                           "sub_8289C358", "sub_8289B130", "sub_8289B158"};
    bool all = !h.empty();
    for (const char* f : hooks) {
      const std::string head = std::string("REX_HOOK_RAW(") + f + ") {";
      const size_t at = h.find(head);
      const size_t next = h.find("REX_HOOK_RAW(", at + 1);
      const std::string body = at == std::string::npos ? "" : h.substr(at, next == std::string::npos ? std::string::npos : next - at);
      const bool ok = !body.empty() && body.find("Wide()") != std::string::npos &&
                      body.find(std::string("__imp__") + f + "(ctx, base)") != std::string::npos;
      if (!ok) std::printf("     hook %s: missing, or no Count() test / no original call\n", f);
      all = all && ok;
    }
    Check(all, "21 hooks, each with the Count() test and the game's original");
    Check(h.find("REX_HOOK_RAW(sub_822DF628)") == std::string::npos, "sub_822DF628 is not hooked here (family D owns it)");
    const std::string app = Read(root + "/CMakeLists.txt");
    Check(app.find("src/logo_slots_loaders.hooks.cpp") != std::string::npos, "its part (src/logo_slots_loaders.hooks.cpp) is a unit of the game (S115 S3)");
  }

  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
