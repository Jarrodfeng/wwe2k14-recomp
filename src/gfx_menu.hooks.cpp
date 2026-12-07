// gfx_menu.hooks.cpp: the strong definitions of gfx_menu.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of gfx_menu.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "gfx_menu.h"

//@ hook_units: mark replaces=1 wrap=0 lines=314
// Text lookup (the text manager's GetString): our ids are answered here; while the GRAPHICS screen is open the ids
// of the stock screen's header and row labels are swapped; everything else is the game's own.
// SKIP-ORIGINAL: our text ids (new songs, custom trons, the user playlist hint, the graphics screen labels, the jukebox's CUSTOM MUSIC tab title, its legend's PREVIOUS TAB / NEXT TAB) are answered here with our string; every other id runs the original
REX_HOOK_RAW(sub_822563F8) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t id = ctx.r4.u32, lr = uint32_t(ctx.lr);
  if (const uint32_t s = wwe2k14::music_slots::NameFor(id)) {  // Session 75: the new songs' names (src/music_slots.h)
    ctx.r3.u64 = s;
    if (wwe2k14::screen_text::Enabled()) wwe2k14::screen_text::Note(id, GuestStr(base, s, 120));
    return;
  }
  if (const uint32_t s = wwe2k14::tron_slots::NameFor(id)) {  // S110 TRONSLOT: the custom trons' names in the MOVIE list (src/tron_slots.h)
    ctx.r3.u64 = s;
    return;
  }
  if (const uint32_t s = wwe2k14::jukebox_custom::TabTextFor(base, id)) {  // S112 JUKEBOX: "Music Tracks" reads CUSTOM MUSIC on that tab (src/jukebox_custom.h)
    ctx.r3.u64 = s;
    return;
  }
  if (const uint32_t s = wwe2k14::jukebox_legend::TextFor(id)) {  // S112 JUKELEGEND: the jukebox legend's PREVIOUS TAB / NEXT TAB (src/jukebox_legend.h)
    ctx.r3.u64 = s;
    return;
  }
  if (id == 50303 && wwe2k14::g_music_hint_on && wwe2k14::g_music_hint_on()) {  // lane 291: the USER PLAYLIST hint in our words
    if (const uint32_t s = TextFor(id)) {
      ctx.r3.u64 = s;
      return;
    }
  }
  if (REXCVAR_GET(wwe2k14_gfx_menu) || REXCVAR_GET(wwe2k14_quit_item) || g_photo_pause_item || g_ramp_pause_item) {
    uint32_t want = id;
    if (id >= kTextBase && id < kTextBase + 0x100) {
      want = id;
    } else if (id == 0xA04D || id == 0xA0A0 || id == 0xA100 || id == 0xA101 || id == 0x906 || id == 0xA102) {
      if (InGraphicsFlow(base)) {  // Session 33: 0xA102 (DISPLAY COUNTS, the stock row 3) -> TEXTURE FILTERING
        want = id == 0xA04D ? kTextGraphics : id == 0xA0A0 ? kTextPcSettings : id == 0xA100 ? kTextLabel[0]
               : id == 0xA101 ? kTextLabel[1] : id == 0xA102 ? kTextLabel[3] : kTextLabel[2];
      }
    }
    if (want != id || (id >= kTextBase && id < kTextBase + 0x100)) {
      if (const uint32_t s = TextFor(want)) {
        ctx.r3.u64 = s;
        if (wwe2k14::screen_text::Enabled()) wwe2k14::screen_text::Note(want, GuestStr(base, s, 120));
        return;
      }
    }
  }
  __imp__sub_822563F8(ctx, base);
  if (wwe2k14::g_text_fetch_observer) wwe2k14::g_text_fetch_observer(id, lr);  // Session 67: the button legend
  // Session 30: the screen text for scripts / live / bookmarks (src/screen_text.h; harness runs only).
  if (wwe2k14::screen_text::Enabled()) wwe2k14::screen_text::Note(id, GuestStr(base, ctx.r3.u32, 120));
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe) || !REXCVAR_GET(wwe2k14_gfxmenu_probe_text)) return;
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe_text_all)) {
    std::lock_guard<std::mutex> lock(g_text_mutex);
    if (!g_text_seen.insert(id).second) return;
  }
  REXLOG_INFO("[wwe2k14][gfxmenu] text id {} (0x{:X}) = '{}' lr={:08X} frame={}", id, id,
              GuestStr(base, ctx.r3.u32), lr, Frame());
}

// The frame's constructor: a frame made for a GRAPHICS visit gets its rows set to ours at once.
REX_HOOK_RAW(sub_82B1B0C0) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82B1B0C0(ctx, base);
  Forget(self);
  if (REXCVAR_GET(wwe2k14_gfx_menu) && InGraphicsFlow(base)) {
    if (g_gfx_frames.empty()) LoadScreenValues();
    g_gfx_frames.push_back(self);
    ApplyRows(base, self);
  }
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP ctor this={:08X} node={:08X} {} graphics={} frame={}", self, ctx.r4.u32,
              SmartMenuSummary(base), IsGfx(self), Frame());
  DumpObject(base, "VP", self, 168);
}

// The destructor (slot 0).
REX_HOOK_RAW(sub_82B1B138) {
  const uint32_t self = ctx.r3.u32;
  wwe2k14::gfx_menu::Forget(self);
  __imp__sub_82B1B138(ctx, base);
}

// Rows loaded from the settings (ctor with build 0, enter with build 1): ours instead of the game's.
REX_HOOK_RAW(sub_82B1AF78) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32, build = ctx.r4.u32;
  __imp__sub_82B1AF78(ctx, base);
  if (IsGfx(self)) {
    ApplyRows(base, self);
    if (build)
      for (uint32_t r = 0; r < uint32_t(kRows); ++r) CallGuest(ctx, base, sub_82B1ADF8, self, r, 2);
    HideUnusedRows(ctx, base, self);
  }
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP load rows this={:08X} build={} graphics={} frame={}", self, int32_t(build),
              IsGfx(self), Frame());
  DumpObject(base, "VP", self, 168);
}

// Enter (slot 5).
REX_HOOK_RAW(sub_82B1B1A8) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82B1B1A8(ctx, base);
  if (IsGfx(self)) HideUnusedRows(ctx, base, self);
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP enter this={:08X} {} graphics={} frame={}", self, SmartMenuSummary(base),
              IsGfx(self), Frame());
}

// Refresh one row (value text, arrows): the value tables hold our text ids for the length of the call.
REX_HOOK_RAW(sub_82B1ADF8) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32, row = ctx.r4.u32, mode = ctx.r5.u32;
  if (IsGfx(self)) {
    {
      if (row == 1) {
        TableGuard guard(base, kRow1TextTable, 3);
        for (uint32_t i = 0; i < 3; ++i) Put32(kRow1TextTable + 4 * i, kTextVal1 + i);
        __imp__sub_82B1ADF8(ctx, base);
      } else if (row == 0) {  // Session 33: up to 8 values (the words after the table are put back after the call)
        TableGuard guard(base, kValueTextTable, 8);
        for (int i = 0; i < g_up_count; ++i) Put32(kValueTextTable + 4 * i, kTextVal0 + uint32_t(g_up_order[i]));
        __imp__sub_82B1ADF8(ctx, base);
      } else if (row == 2) {  // Session 54: up to 8 sizes (as row 0; S102 G13: 576 / 600 / 648 only when the file holds one)
        TableGuard guard(base, kValueTextTable, 8);
        for (int i = 0; i < g_res_count; ++i) Put32(kValueTextTable + 4 * i, kTextVal2 + uint32_t(g_res_order[i]));
        __imp__sub_82B1ADF8(ctx, base);
      } else {
        TableGuard guard(base, kValueTextTable, 5);
        const uint32_t tb = RowValueTextBase(int(row));
        for (uint32_t i = 0; i < 5; ++i) Put32(kValueTextTable + 4 * i, tb + i);
        __imp__sub_82B1ADF8(ctx, base);
      }
    }
    HideUnusedRows(ctx, base, self);
  } else {
    __imp__sub_82B1ADF8(ctx, base);
  }
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP update row this={:08X} row={} mode={} graphics={} frame={}", self, int32_t(row),
              int32_t(mode), IsGfx(self), Frame());
}

// LEFT / RIGHT on a row (r4 = 0: right): the game's own handler, with our value counts in its table.
REX_HOOK_RAW(sub_82B1B460) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32, dir = ctx.r4.u32;
  const bool probe = REXCVAR_GET(wwe2k14_gfxmenu_probe);
  uint32_t before[7] = {};
  if (probe)
    for (uint32_t i = 0; i < 7; ++i) before[i] = W(base, self + 48 + 16 * i);
  if (IsGfx(self)) {
    TableGuard guard(base, kCountsTable, 7);
    for (int r = 0; r < kRows; ++r) Put32(kCountsTable + 4 * r, uint32_t(g_counts[r]));
    __imp__sub_82B1B460(ctx, base);
    for (int r = 0; r < kRows; ++r) g_vals[r] = int(W(base, self + 48 + 16 * r));
  } else {
    __imp__sub_82B1B460(ctx, base);
  }
  if (!probe) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP change this={:08X} dir={} values {},{},{},{},{},{},{} -> {},{},{},{},{},{},{} "
              "graphics={} frame={}",
              self, int32_t(dir), before[0], before[1], before[2], before[3], before[4], before[5], before[6],
              W(base, self + 48), W(base, self + 64), W(base, self + 80), W(base, self + 96), W(base, self + 112),
              W(base, self + 128), W(base, self + 144), IsGfx(self), Frame());
}

// ACCEPT (slot 12): for our screen the settings file, not the game's save.
// SKIP-ORIGINAL: ACCEPT on our graphics screen commits the settings file instead of the game save (the comment above); every other screen runs the original
REX_HOOK_RAW(sub_82B1B2B8) {
  using namespace wwe2k14::gfx_menu;
  const uint32_t self = ctx.r3.u32;
  if (IsGfx(self)) {
    for (int r = 0; r < kRows; ++r) g_vals[r] = int(W(base, self + 48 + 16 * r));
    const bool restart = CommitScreenValues();
    for (int r = 0; r < kRows; ++r) Put32(self + 52 + 16 * r, uint32_t(g_vals[r]));  // saved: nothing left to confirm
    if (restart) g_restart_message_pending = true;  // shown when the screen has closed (manager hook)
    ctx.r3.u64 = 1;
    if (REXCVAR_GET(wwe2k14_gfxmenu_probe))
      REXLOG_INFO("[wwe2k14][gfxmenu] VP commit (graphics) this={:08X} restart={} frame={}", self, restart, Frame());
    return;
  }
  __imp__sub_82B1B2B8(ctx, base);
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP commit this={:08X} -> {} frame={}", self, int32_t(ctx.r3.u32), Frame());
}

// Leave (slot 13): the game's own check and "keep these settings?" question.
REX_HOOK_RAW(sub_82B1B378) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_82B1B378(ctx, base);
  if (!REXCVAR_GET(wwe2k14_gfxmenu_probe)) return;
  using namespace wwe2k14::gfx_menu;
  REXLOG_INFO("[wwe2k14][gfxmenu] VP can-exit this={:08X} -> {} flag44={} frame={}", self, int32_t(ctx.r3.u32),
              int32_t(W(base, self + 44)), Frame());
}

// Flow table lookup (menu id, item index -> record): the first call with a table that matches the OPTIONS list
// builds the longer table (see PatchFlowTable); every later call is one comparison.
REX_HOOK_RAW(sub_83424808) {
  if (REXCVAR_GET(wwe2k14_gfx_menu) || REXCVAR_GET(wwe2k14_quit_item))
    wwe2k14::gfx_menu::EnsureFlowPatched(base, ctx.r3.u32);
  __imp__sub_83424808(ctx, base);
}

// A flow table's destructor (r3 = the table's data object, T = r3 + 4): the game frees [T+4] and [T+88] with its own
// allocator, so a table we patched gets the game's own arrays back first (see FlowPatch). Reached from the holder's
// destructor and from sub_83425FC8 whenever a match, Create-a-Wrestler or the story takes the menus down.
REX_HOOK_RAW(sub_83425C68) {
  wwe2k14::gfx_menu::ReleaseFlowPatch(base, ctx.r3.u32 + 4);
  __imp__sub_83425C68(ctx, base);
}

// The options manager's per-frame state machine (vtable method, r3 = manager + 8).
REX_HOOK_RAW(sub_82B14FC0) {
  const uint32_t self = ctx.r3.u32;
  using namespace wwe2k14::gfx_menu;
  const bool probe = REXCVAR_GET(wwe2k14_gfxmenu_probe);
  const bool on = REXCVAR_GET(wwe2k14_gfx_menu);
  if (REXCVAR_GET(wwe2k14_quit_item)) QuitPoll(base);
  static uint64_t last_key = ~0ull;
  uint32_t st = 0, lay = 0, p88 = 0, p136 = 0, menu = 0, ctl = 0;
  if (probe || on) {
    const uint32_t m = self - 8;
    st = W(base, self + 16);
    lay = W(base, m + 4);
    p88 = lay ? W(base, lay + 88) : 0xFFFFFFFFu;
    p136 = lay ? W(base, lay + 136) : 0xFFFFFFFFu;
    const uint32_t sm = W(base, kSmartMenuPtr);
    menu = sm ? W(base, sm + 364) : 0xFFFFFFFFu;
    ctl = sm ? W(base, W(base, sm + 11412) + 32) : 0xFFFFFFFFu;
    if (on) {
      if (g_restart_message_pending && menu == kOptionsMenu && st == 1) {
        // back on the OPTIONS list: say it once (when another box is up it is tried again on the next frame)
        const bool ok = PostMessageBox(ctx, base, uint32_t(REXCVAR_GET(wwe2k14_gfxmenu_msg_type)), kTextRestart,
                                     uint32_t(REXCVAR_GET(wwe2k14_gfxmenu_msg_arg)));
        if (ok) {
          g_restart_message_pending = false;
          REXLOG_INFO("[wwe2k14][gfxmenu] restart message posted (type {}) frame={}",
                      REXCVAR_GET(wwe2k14_gfxmenu_msg_type), Frame());
        }
      }
      if (menu != kScreenCodeVP) {
        g_advanced = false;
      } else if (!g_advanced && st == 2 && lay && p136 != kPageOptionsList && p136 != kPageVisualPresentation &&
                 int32_t(p136) >= 0 && W(base, lay + 132) == 0 && InGraphicsFlow(base)) {
        // the layout's own link from the OPTIONS list page has landed on a page of its choosing (41 on the first
        // visit, 63 = SAVE MANAGER's on the next: it follows its remembered selection); take the screen's page
        const uint32_t pages = W(base, lay + 120), count = W(base, lay + 40);
        if (pages && count > kPageVisualPresentation) {
          g_advanced = true;
          // request page 72 (the screen) as the click on a GAMEPLAY list item would: (layout, page, element, 1,
          // return page, return item), sub_82B43BD0; the return page is the OPTIONS list (24), item GRAPHICS (3)
          CallGuest(ctx, base, __imp__sub_82B43BD0, lay, kPageVisualPresentation, 0, 1, kPageOptionsList, 3);
          if (probe)
            REXLOG_INFO("[wwe2k14][gfxmenu] GRAPHICS: requested page {} (the layout had gone to page {}; layout {:08X}) "
                        "frame={}",
                        kPageVisualPresentation, int32_t(p136), lay, Frame());
        }
      }
    }
  }
  if (REXCVAR_GET(wwe2k14_gfxmenu_probe_mgr)) {
    static std::vector<uint32_t> prev;
    const uint32_t mgr = W(base, kMessageManagerPtr);
    if (mgr) {
      const uint32_t n = 520;  // words (2080 bytes)
      if (prev.size() != n) prev.assign(n, 0xDEADBEEFu);
      std::string changes;
      for (uint32_t i = 0; i < n; ++i) {
        const uint32_t v = W(base, mgr + 4 * i);
        if (v != prev[i]) {
          if (prev[i] != 0xDEADBEEFu && changes.size() < 600)
            changes += fmt::format(" +{}:{:X}->{:X}", 4 * i, prev[i], v);
          prev[i] = v;
        }
      }
      if (!changes.empty()) REXLOG_INFO("[wwe2k14][gfxmenu] message manager {:08X} changed:{} frame={}", mgr, changes, Frame());
    }
  }
  __imp__sub_82B14FC0(ctx, base);
  if (!probe) return;
  const uint32_t st2 = W(base, self + 16);
  const uint64_t key = (uint64_t(st2) << 48) ^ (uint64_t(p88 & 0xFFFF) << 32) ^ (uint64_t(p136 & 0xFFFF) << 16) ^
                       uint64_t(menu & 0xFFFF) ^ (uint64_t(ctl & 0xFF) << 40);
  if (key == last_key) return;
  last_key = key;
  REXLOG_INFO("[wwe2k14][gfxmenu] manager state {}->{} layout={:08X} page={} target_page={} menu={} ctrl_state={} frame={}",
              st, st2, lay, int32_t(p88), int32_t(p136), int32_t(menu), int32_t(ctl), Frame());
}

// The SmartMenu's "enter the highlighted item" (A on a list item): QUIT TO DESKTOP is ours (item 3).
// SKIP-ORIGINAL: A on the QUIT TO DESKTOP item is ours (posts the question; the comment above); every other item runs the original
REX_HOOK_RAW(sub_82841648) {
  using namespace wwe2k14::gfx_menu;
  // Only while our patch of the main menu's list is live: a list that was left stock (another game version, a list
  // that did not match) has a real item 8, which the game answers itself.
  if (REXCVAR_GET(wwe2k14_quit_item) && QuitPatchLive()) {
    const uint32_t sm = ctx.r3.u32;
    if (sm && int32_t(W(base, sm + 364)) == int32_t(kMainMenu) && W(base, sm + 352) == kQuitItem) {
      if (!g_quit_pending && !g_quit_go) {
        const bool ok = PostMessageBox(ctx, base, 2, kTextQuitAsk);  // type 2: YES / NO, default NO
        g_quit_pending = ok, g_quit_seen_open = false, g_quit_sel = 1, g_quit_frame = Frame();
        REXLOG_INFO("[wwe2k14][gfxmenu] QUIT TO DESKTOP: question {} frame={}",
                    ok ? "posted" : "NOT posted (another box is up: press A again)", Frame());
      }
      return;
    }
  }
  __imp__sub_82841648(ctx, base);
}
