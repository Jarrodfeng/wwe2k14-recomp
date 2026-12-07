// superstars_save.hooks.cpp: the strong definitions of superstars_save.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of superstars_save.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "superstars_save.h"

//@ hook_units: mark replaces=1 wrap=0 lines=19
REX_EXTERN(__imp__sub_82818798);
REX_HOOK_RAW(sub_82818798) {
  __imp__sub_82818798(ctx, base);
  wwe2k14::slot_handover::BeforeSeating(ctx, base);  // S110 SEAT2: inside a save load only, a seat that changed hands is exported + purged + re-seated
  wwe2k14::seats::AfterRowPass(ctx, base);
  // S110 BANKID: MIGRATION BAND-AID for saves made before an import's entrance bank got its own number (src\superstars_migrate.h; removable
  // once old packs are gone). Only for the pack the game was offered; does nothing for a save that is already current. Its "pack row" is the
  // resident's profile from his card (converted by the game's own functions, src\seats.h PackProfile).
  if (wwe2k14::superstars::g_active && !wwe2k14::seats::g_roster.res.empty()) {
    std::vector<int> slots;
    std::map<int, std::vector<int>> was;
    for (const auto& r : wwe2k14::seats::g_roster.res) {
      slots.push_back(r.seat);
      if (!r.was.empty()) was[r.seat] = r.was;
    }
    wwe2k14::superstars_migrate::MigrateEntranceWords(base, [](int seat) { return wwe2k14::seats::PackProfile(seat); }, slots,
                                                      [](const std::string& l) { REXLOG_INFO("{}", l); }, was);  // (S110 TRONSLOT: + the movie words equal to the slot)
  }
}
