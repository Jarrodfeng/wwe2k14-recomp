// S113 LOGOSCALE: the unit of src/logo_scale_core.h, built and run by tools/tests/logo_scale_test.ps1 (which passes the repo root as
// argv[1] for the static checks of src/logo_scale.h and its include in src/wwe2k14_app.h). 0 game runs.
//   (a) the rule against a model of the game's size clamp (row 8: lo 0, hi 210): equal for every value up to 210, kept up to 255 above,
//       255 for anything larger (never a value that wraps the byte);
//   (b) the unit is kept: the drawn scale of a stored size (the game's remap, value / 210 x 3.0) is unchanged for 0..210, and a planted
//       twin that raises the table's 210 instead re-sizes a stored 210 (why the table is not touched);
//   (c) static: each hook once, the original called once and BEFORE the store, no switch read, the remap and the table not touched, the
//       include once.
//   (d) S113 LOGOEDIT: Create a Logo's transform step bound (a model of sub_833CDF50's compare: below 0.05 -> 0.05, above hi -> hi) with
//       the game's hi 3.0 and with ours (+infinity): equal up to 3.0, kept above, the floor unchanged.
//   (e) S113 LOGOMAP: Create an Arena's scale step (a model of sub_83382A18 with the cap of sub_822AAF90) with the game's cap and with ours
//       (65535): equal wherever the game's cap allows the value, kept above it, the 25 floor kept, never a value that wraps the u16; a
//       planted twin with a bound one past the u16 wraps to 0.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "logo_scale_core.h"

namespace {
int fails = 0;
#define CHECK(x)                                                    \
  do {                                                              \
    if (!(x)) {                                                     \
      std::printf("FAIL line %d: %s\n", __LINE__, #x);              \
      ++fails;                                                      \
    }                                                               \
  } while (0)

// The game's size clamp (row 8 of its range table): the setters and the placement step all clamp to [0, 210].
int GameClamp(int v) { return v < 0 ? 0 : (v > 210 ? 210 : v); }
// The game's drawn scale of a stored size: (v - lo) / (hi - lo) x (3.0 - 0.0), no clamp.
float Drawn(int v, int hi) { return float(v) / float(hi) * 3.0f; }
// Create a Logo's transform step (sub_833CDF50): a stepped scale below the 0.05 constant becomes 0.05, above row 8's float hi becomes hi.
float StepBound(float v, float hi) { return v < 0.05f ? 0.05f : (v > hi ? hi : v); }
// Create an Arena's per-logo scale cap (sub_822AAF90: r3 category, r4 kind).
int GameArenaMax(int cat, int kind) {
  if (cat >= 28 || kind < 17 || kind > 26) return 200;
  return (kind == 20 || cat == 2 || cat == 21) ? 200 : 100;
}
// Create an Arena's scale step for one axis (sub_83382A18): v + d raised to 25, then lowered to the axis bound, stored as a u16 (sth).
int ArenaStep(int v, int d, int bound) {
  int r = v + d;
  if (r < 25) r = 25;
  if (bound < r) r = bound;
  return int(uint16_t(r));
}

std::string Slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
int Count(const std::string& s, const std::string& w) {
  int n = 0;
  for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + w.size())) ++n;
  return n;
}
}  // namespace

int main(int argc, char** argv) {
  namespace ls = wwe2k14::logo_scale;
  // (a)
  int equal = 0, kept = 0, capped = 0;
  for (int v = -100000; v <= 100000; ++v) {
    const int ours = ls::Clamp(v, 0);
    if (v <= 210) {
      CHECK(ours == GameClamp(v));
      equal += ours == GameClamp(v);
    } else if (v <= 255) {
      CHECK(ours == v);
      ++kept;
    } else {
      CHECK(ours == 255);
      ++capped;
    }
    CHECK(ours >= 0 && ours <= 255 && uint8_t(ours) == ours);
  }
  CHECK(ls::Clamp(-1, 0) == 0 && ls::Clamp(210, 0) == 210 && ls::Clamp(211, 0) == 211 && ls::Clamp(256, 0) == 255);
  CHECK(ls::kScaleRowLo == 0x835DE9D8u && ls::kOffWidth == 17 && ls::kOffHeight == 18 && ls::kFieldMax == 255);
  std::printf("(a) %d values equal to the game's clamp, %d kept above 210, %d capped at 255\n", equal, kept, capped);
  // (b) the unit: our rule stores the same byte as the game for 0..210, and the remap is the game's, so those draw the same; 255 draws
  // at 3.64x. The planted twin raises the table's hi to 255 instead: a stored 210 would then draw at 2.47x, not 3.0x.
  for (int v = 0; v <= 210; ++v) CHECK(Drawn(ls::Clamp(v, 0), 210) == Drawn(GameClamp(v), 210));
  CHECK(Drawn(255, 210) > 3.6f && Drawn(255, 210) < 3.7f);
  CHECK(Drawn(210, 255) != Drawn(210, 210));
  // (d) LOGOEDIT: the hi our hook hands the step.
  float ours_hi = 0.0f;
  std::memcpy(&ours_hi, &ls::kEditorScaleHiBits, sizeof ours_hi);
  CHECK(std::isinf(ours_hi) && ours_hi > 0.0f);
  int same = 0, lifted = 0;
  for (int c = -100; c <= 100000; ++c) {
    const float v = float(c) * 0.01f;
    const float game = StepBound(v, 3.0f), ours = StepBound(v, ours_hi);
    if (v <= 3.0f) {
      CHECK(ours == game);
      ++same;
    } else {
      CHECK(game == 3.0f && ours == v && std::isfinite(ours));
      ++lifted;
    }
    CHECK(ours >= 0.05f);
  }
  std::printf("(d) %d scales bounded as the game, %d kept above 3.0, floor 0.05 kept\n", same, lifted);
  // (e) LOGOMAP: the arena step with the game's cap and with ours; category 21's height is bounded by half the cap (srawi + addze:
  // rounds toward zero, as C++ division does).
  {
    int a_same = 0, a_lifted = 0;
    for (int cat = 0; cat < 30; ++cat) {
      for (int kind = 0; kind <= 40; ++kind) {
        for (int axis = 0; axis < 2; ++axis) {  // 0 the width (+12), 1 the height (+14)
          const bool half = axis == 1 && cat == 21;
          const int game_b = half ? GameArenaMax(cat, kind) / 2 : GameArenaMax(cat, kind);
          const int ours_b = half ? ls::kArenaScaleMax / 2 : ls::kArenaScaleMax;
          for (int v = 25; v <= 65535; v = (v == 400 ? 65530 : v + 1)) {
            for (int d = -1; d <= 1; ++d) {
              const int r = v + d < 25 ? 25 : v + d;
              const int g = ArenaStep(v, d, game_b), o = ArenaStep(v, d, ours_b);
              if (r <= game_b) {
                CHECK(o == g);
                ++a_same;
              } else {
                CHECK(g == game_b && o == (r < ours_b ? r : ours_b));
                ++a_lifted;
              }
              CHECK(o >= 25 && o <= 65535);
            }
          }
        }
      }
    }
    CHECK(GameArenaMax(2, 26) == 200 && GameArenaMax(5, 26) == 100 && GameArenaMax(5, 20) == 200 && GameArenaMax(28, 26) == 200);
    // The planted twin: a bound one past the u16 (65536) stores 0 at the top (the logo vanishes); ours holds 65535.
    CHECK(ArenaStep(65535, 1, 65536) == 0 && ArenaStep(65535, 1, ls::kArenaScaleMax) == 65535);
    std::printf("(e) %d arena steps equal to the game's, %d kept above its cap, floor 25 kept\n", a_same, a_lifted);
  }
  // (c) static checks of the hooks
  if (argc > 1) {
    const std::string root = argv[1];
    // S115 SPLIT: the hooks live in src/logo_scale.hooks.cpp (tools/compile/hook_units.py); the module's text is the header + its part
    const std::string hk = Slurp(root + "/src/logo_scale.h") + Slurp(root + "/src/logo_scale.hooks.cpp"), app = Slurp(root + "/CMakeLists.txt");  // S115 S3: the part is a unit of the game
    CHECK(!hk.empty() && !app.empty());
    // sub_822D8A30: the placement copy with its own inline row-8 clamp (a lettering group's siblings, a new layer from the previous one;
    // S113 LOGOSCALE review): without its hook a stretched letter's siblings are cut back to 210.
    const char* subs[] = {"sub_822D7EB8", "sub_822D7EF0", "sub_822D5810", "sub_822D8A30", "sub_822D57B0"};
    for (const char* s : subs) {
      const std::string hook = std::string("REX_HOOK_RAW(") + s + ")", orig = std::string("__imp__") + s + "(ctx, base);";
      CHECK(Count(hk, hook) == 1);
      const size_t at = hk.find(hook);
      const std::string body = at == std::string::npos ? std::string() : hk.substr(at, hk.find("\n}", at) - at);
      CHECK(Count(body, orig) == 1);
      const size_t o = body.find(orig), st = body.find("ls::StWord(") != std::string::npos ? body.find("ls::StWord(") : body.find("StoreSize(");
      CHECK(o != std::string::npos && st != std::string::npos && o < st);
      CHECK(body.find("return") == std::string::npos);
    }
    // sub_822D57B0 (LOGOEDIT review): the +infinity goes to the HI slot (r5: the step reads sp+84 / sp+80, its two r5s), for row 8 only;
    // a hook that wrote through r4 (the lo slot, never read by the step) would leave the 3.0 cap and pass every check above.
    {
      const std::string hook = "REX_HOOK_RAW(sub_822D57B0)";
      const size_t at = hk.find(hook);
      const std::string body = at == std::string::npos ? std::string() : hk.substr(at, hk.find("\n}", at) - at);
      CHECK(Count(body, "hi_at = ctx.r5.u32") == 1 && Count(body, "ctx.r4") == 0);
      CHECK(Count(body, "row = ctx.r3.u32") == 1 && Count(body, "row == ls::kScaleRow") == 1);
      CHECK(Count(body, "ls::StWord(base, hi_at, ls::kEditorScaleHiBits)") == 1);
    }
    // sub_822AAF90 (LOGOMAP): the original first, then r3 = our bound; no store into guest memory, no early return.
    {
      const std::string hook = "REX_HOOK_RAW(sub_822AAF90)", orig = "__imp__sub_822AAF90(ctx, base);";
      const std::string ret = "ctx.r3.u64 = uint64_t(ls::kArenaScaleMax);";
      const size_t at = hk.find(hook);
      const std::string body = at == std::string::npos ? std::string() : hk.substr(at, hk.find("\n}", at) - at);
      CHECK(Count(hk, hook) == 1 && Count(body, orig) == 1 && Count(body, ret) == 1);
      CHECK(body.find(orig) != std::string::npos && body.find(ret) != std::string::npos && body.find(orig) < body.find(ret));
      CHECK(body.find("return") == std::string::npos && body.find("StWord(") == std::string::npos);
    }
    CHECK(Count(hk, "REXCVAR_GET(") == 0);
    CHECK(Count(hk, "sub_822D5880") == 0 && Count(hk, "kRangeTable") == 0);
    CHECK(Count(app, "src/logo_scale.hooks.cpp") == 1);
  } else {
    std::printf("hook check SKIPPED: no repo root (tools\\tests\\logo_scale_test.ps1 passes it)\n");
  }
  if (fails) {
    std::printf("logo_scale_test: %d FAILED\n", fails);
    return 1;
  }
  std::printf("logo_scale_test: all checks passed\n");
  return 0;
}
