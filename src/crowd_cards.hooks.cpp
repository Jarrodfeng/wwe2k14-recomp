// crowd_cards.hooks.cpp: the strong definitions of crowd_cards.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of crowd_cards.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "crowd_cards.h"

//@ hook_units: mark replaces=1 wrap=0 lines=18
REX_EXTERN(__imp__sub_825132A8);
REX_HOOK_RAW(sub_825132A8) {
  using namespace wwe2k14::crowd_cards;
  __imp__sub_825132A8(ctx, base);
  const float n = LoadF32(base, kNearDistance), s = LoadF32(base, kStep);
  const double factor = REXCVAR_GET(wwe2k14_crowd_card_distance);
  if (g_logged.fetch_add(1) == 0) {
    REXLOG_INFO("[crowd] card distance: the game's near distance N {:.1f}, step S {:.1f} (cards from N + 3 S = {:.1f}); x {:.2f}", n, s,
                n + 3.0f * s, factor);
  }
  if (g_updates.fetch_add(1) % 600 == 599) {
    REXLOG_INFO("[crowd] distance updates {}; N {:.1f} S {:.1f}", g_updates.load(), n, s);
  }
  if (factor != 1.0 && factor > 0.0) {
    StoreF32(base, kNearDistance, float(n * factor));
    StoreF32(base, kStep, float(s * factor));
  }
}
