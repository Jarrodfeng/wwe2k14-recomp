// scene_director.hooks.cpp: the strong definitions of scene_director.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_director.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_director.h"

//@ hook_units: mark replaces=1 wrap=0 lines=75
// Verb 1: main-menu exit action 5 builds its program with (0, -1); with a scene armed it is (1, ID).
REX_HOOK_RAW(sub_82A19A18) {
  using namespace wwe2k14::scene_director;
  const int32_t id = g_menu_id.load(std::memory_order_relaxed);
  if (id >= 0 && uint32_t(ctx.lr) == kMenuExitRet) {
    g_menu_id.store(-1);  // one use
    g_menu_swapped.store(true);
    g_menu_watch.store(true);
    REXLOG_INFO("[wwe2k14][scene][director] menu: playing scene {} instead of the default (r3 {} r4 {}), frame={}", id, ctx.r3.u32,
                int32_t(ctx.r4.u32), wwe2k14::scenario::Frame());
    ctx.r3.u64 = 1;
    ctx.r4.u64 = uint64_t(uint32_t(id));
    wwe2k14::scene_forced::Set(wwe2k14::scene_forced::kMenu, id, wwe2k14::scenario::Frame());
    REXLOG_INFO("[wwe2k14][scene][director] forced: menu scene {} at frame {} (the case zip manifest says where.forced until the main menu is back)", id,
                wwe2k14::scenario::Frame());
  }
  __imp__sub_82A19A18(ctx, base);
}

// Verb 1, mode: sub_8225E620 stores 0 in the program's mode word and starts the startup sequence; the object the sequence builds later reads the
// word (sub_82A19890 -> sub_82A3EAF8(mode): 0 = the Create a Story editor object with its calendar UI, 1, 2 = the object without it). After the
// original returns, leave the requested mode behind. Only for the call sub_827DD240 makes (exit action 5) while a menu scene is armed.
REX_HOOK_RAW(sub_8225E620) {
  using namespace wwe2k14::scene_director;
  const int32_t mode = g_menu_mode.load(std::memory_order_relaxed);
  const bool ours = mode >= 0 && uint32_t(ctx.lr) == kMenuStartRet && g_menu_swapped.exchange(false);  // only in the exit whose sub_82A19A18 call we swapped
  __imp__sub_8225E620(ctx, base);
  if (ours) {
    g_menu_mode.store(-1);
    rex::memory::store_and_swap<uint32_t>(wwe2k14::scenario::Guest(kProgramMode), uint32_t(mode));
    REXLOG_INFO("[wwe2k14][scene][director] menu: program mode word set to {} after sub_8225E620, frame={}", mode, wwe2k14::scenario::Frame());
  }
}

// Verb 2b, after: the match-end step chooser. Its first act is the G+468 test (0x827C18F0) that selects flow step 25; the byte is written here, at its
// entry, so every in-match reader of G+468 (results recording at sub_827C2AB8 0x827C2B18, finish code 6, ...) saw 0 until the match was decided.
REX_HOOK_RAW(sub_827C18E0) {
  using namespace wwe2k14::scene_director;
  if (g_after_hook.load(std::memory_order_relaxed)) {
    g_after_hook.store(false);
    const uint32_t step = ctx.r3.u32;
    *wwe2k14::scenario::Guest(kG + 468) = 1;
    REXLOG_INFO("[wwe2k14][scene][director] after: match-end step chooser reached (G+472={}); G+468 := 1, frame={}", wwe2k14::scenario::U32(kG + 472),
                wwe2k14::scenario::Frame());
    __imp__sub_827C18E0(ctx, base);
    REXLOG_INFO("[wwe2k14][scene][director] after: the chooser picked flow step {} (25 = the queued scenes), frame={}", wwe2k14::scenario::U32(step + 8),
                wwe2k14::scenario::Frame());
    return;
  }
  __imp__sub_827C18E0(ctx, base);
}

// Verb 3: the victory chooser's final existence test. r18 = the id it will write to the record, r19 = the performer layout.
REX_HOOK_RAW(sub_8231BEC8) {
  using namespace wwe2k14::scene_director;
  const int32_t id = g_victory_id.load(std::memory_order_relaxed);
  if (id >= 0 && uint32_t(ctx.lr) == kVictoryTestRet) {
    g_victory_id.store(-1);  // one use
    const int32_t layout = g_victory_layout.exchange(-1);
    const uint32_t natural_id = ctx.r18.u32, natural_layout = ctx.r19.u32;
    ctx.r18.u64 = uint64_t(uint32_t(id));
    ctx.r3.u64 = uint64_t(uint32_t(id));  // the test's argument
    if (layout >= 0) ctx.r19.u64 = uint64_t(uint32_t(layout));  // review F5: only a layout the user gave; otherwise the ladder's own stays
    // Review F3: the chooser's local byte [r1+80] is stored to the record's +18 after this test. Two ladder paths set it to 1 (0x827C4C68, the
    // per-wrestler 6xxx path, and 0x827C4D34); a forced id writes it explicitly (1 for a 6xxx id whose effective layout is 4, else 0) instead of
    // inheriting whatever the ladder's own path left. What record +18 means is [U] (docs/systems/goto.md).
    *wwe2k14::scenario::Guest(ctx.r1.u32 + 80) = (id >= 6000 && id <= 6999 && ctx.r19.u32 == 4) ? 1 : 0;
    wwe2k14::scene_forced::Set(wwe2k14::scene_forced::kVictory, id, wwe2k14::scenario::Frame());
    __imp__sub_8231BEC8(ctx, base);
    REXLOG_INFO("[wwe2k14][scene][director] victory: forced scene {} (the ladder chose {}), layout {} ({}; the ladder chose {}); /EVP test -> {}, frame={}",
                id, natural_id, ctx.r19.u32, layout >= 0 ? "given" : "the ladder's own kept", natural_layout, ctx.r3.u32, wwe2k14::scenario::Frame());
    return;
  }
  __imp__sub_8231BEC8(ctx, base);
}
