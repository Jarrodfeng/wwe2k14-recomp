// S112 TILELINEAR: unit for src\renderer_game\pack_skip_core.h (no game, no GPU, 0 game runs). Built and run by tools\renderer\pack_skip_unit.py.
#include <cstdio>

#include "../../src/renderer_game/pack_skip_core.h"

using namespace wwe2k14::pack_skip;

static int g_fail = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_fail;
}

int main() {
  check("R4 untile 0x83418048 skipped", UntileSite(0x83418048) == Site::R4);
  check("R5 untile 0x83327B44 skipped", UntileSite(0x83327B44) == Site::R5);
  check("R6 untile 0x833A1B7C skipped", UntileSite(0x833A1B7C) == Site::R6);
  check("R4 encodes 0x8341815C / 0x83418194 skipped", EncodeSite(0x8341815C) == Site::R4 && EncodeSite(0x83418194) == Site::R4);
  check("R5 encode 0x83327BC8 skipped", EncodeSite(0x83327BC8) == Site::R5);
  check("R6 encode 0x833A1C00 skipped", EncodeSite(0x833A1C00) == Site::R6);
  // The other callers of sub_82CFA318 (q callers: return = call + 4): their untiled bytes are read by game code (saves, encodes) or served by G3.
  const unsigned keep_untile[] = {0x8228F420, 0x82295A6C, 0x822A6380, 0x82CCBAA8, 0x82CCBB2C, 0x833439B0, 0x8341B780};
  bool ok = true;
  for (unsigned lr : keep_untile) ok = ok && UntileSite(lr) == Site::None;
  check("every other untile caller (R2 / R3 / R7 / R8 / R9, the file fill) runs the original", ok);
  // The other callers of sub_82CFD8F0: the logo / title-piece / thumbnail encoders, whose output the game saves or draws.
  const unsigned keep_encode[] = {0x822B59AC, 0x822DAADC, 0x822F85D0, 0x82CFD21C};
  ok = true;
  for (unsigned lr : keep_encode) ok = ok && EncodeSite(lr) == Site::None;
  check("every other encode caller runs the original", ok);
  check("an encode return address is no untile site", UntileSite(0x8341815C) == Site::None && EncodeSite(0x83418048) == Site::None);
  std::printf("pack_skip_unit: %s\n", g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
