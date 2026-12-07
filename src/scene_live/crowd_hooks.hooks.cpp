// crowd_hooks.hooks.cpp: the strong definitions of crowd_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of crowd_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "crowd_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=53
REX_HOOK_RAW(sub_82509CB8) {
  const uint32_t manager = ctx.r3.u32;
  wwe2k14::crowd_skip::InvalidateMap();  // S101 lane 50: a new manager update (this runs once per sub_8250BAF0 call, before the skin loops): the buffer -> group map is rebuilt once
  __imp__sub_82509CB8(ctx, base);
  if (wwe2k14::crowd_live::Active()) wwe2k14::crowd_live::OnPalettes(base, manager);
}

// S103 C1 review fix 2: the game's own verdict of the singles' screen test, for the walked-frame cross-check with the reader's port (crowd_contrib.cpp CompareScreenLocked). Observes only: the original runs
// unchanged and its r3 is passed back. Called only from sub_8276E7B0 at 0x8276E9A0 (q callers); r27 there = the node-list object (mr r27,r3 at 0x8276E7C4; sub_8276E2C0 saves only r31).
REX_HOOK_RAW(sub_8276E2C0) {
  const uint32_t lr = uint32_t(ctx.lr), object = ctx.r27.u32;
  __imp__sub_8276E2C0(ctx, base);
  if (lr == 0x8276E9A4u && wwe2k14::crowd_live::Active()) rdr_scene::live::crowd::The().NoteScreenVerdict(object, ctx.r3.u32 != 0);
}

// SKIP-ORIGINAL: on an OURS frame the crowd draw is skipped after the walk's snapshots (S103 H, SCENE_SKIPS.md row 3), keeping the manager's callback registration; otherwise the original runs
REX_HOOK_RAW(sub_82519508) {
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::Crowd)) {
    // S103 H: the frame is OURS: no crowd draw, no member / palette snapshot of the walk (lane D's inputs move to the manager); the manager's callback registration stays. SCENE_SKIPS.md row 3
    const uint32_t node = ctx.r3.u32;
    bool classify_done = false;
    if (wwe2k14::scene_skip_nodes::CrowdKeepRegistration(ctx, base, &classify_done)) {
      if (wwe2k14::crowd_live::Active()) rdr_scene::live::crowd::The().NoteEntryRing(wwe2k14::crowd_live::Be32(base, rdr_scene::live::crowd::mgr::kRingIndex)), rdr_scene::live::crowd::The().NoteOursSkip(node, classify_done);   // (S103 D8: the table ring as the entry saw it)   // S103 D3b: the entry passed its own gates and was skipped; the latch reads the manager's lists for this frame (crowd_latch_reader.h)
      if (wwe2k14::crowd_live::Active()) rdr_scene::live::crowd::The().NoteEntryCamera(wwe2k14::crowd_live::EntryCamera(ctx, base)), rdr_scene::live::crowd::The().EntryRead();   // S103 D9: the snapshot as the entry sees it (the update side runs on before the latch)   // S103 C1: the singles' screen test camera
      wwe2k14::bake_skip::OnCrowdDraw();  // the ledger observer that marks "a crowd draw began" keeps counting
      return;
    }
    ::scene_skip::NotSkipped(::scene_skip::Hook::Crowd);   // the entry's own early out held: the original does nothing either; counted as walked
  }
  if (wwe2k14::crowd_live::Active()) rdr_scene::live::crowd::The().NoteCrowdNode(ctx.r3.u32), rdr_scene::live::crowd::The().NoteEntryRing(wwe2k14::crowd_live::Be32(base, rdr_scene::live::crowd::mgr::kRingIndex));   // (S103 D8: the table ring as the entry saw it)   // S103 D3b: the node object, for the latch reader's gate [node+556]
  if (wwe2k14::crowd_live::Active()) rdr_scene::live::crowd::The().NoteEntryCamera(wwe2k14::crowd_live::EntryCamera(ctx, base)), rdr_scene::live::crowd::The().EntryRead();   // S103 D9   // S103 C1: the singles' screen test camera
  wwe2k14::bake_skip::OnCrowdDraw();  // lane 155
  wwe2k14::card_thin::OnCrowdDraw();  // lane 175
  if (wwe2k14::member_thin::OnCrowdDrawBegin() != wwe2k14::member_thin::Mode::Off) {  // lane 272 (S102 T13: the per-frame switch is read in Begin, once per run; the guest manager only when observed): a new crowd draw run (the stands / floor members); the ring the draw reads is the palette set the eligibility test uses
    const uint32_t mgr = wwe2k14::crowd_live::Be32(base, wwe2k14::crowd_live::kManagerGlobal);
    wwe2k14::member_thin::OnCrowdDrawRun(mgr ? wwe2k14::crowd_live::Be32(base, mgr + wwe2k14::crowd_live::kReadRingOffset) : 0);
  }
  wwe2k14::crowd_skip::t_draws.BeginRun();  // S101 lane 50: a new run of the crowd draw entry (P2b keeps its first block draw)
  if (!wwe2k14::crowd_live::Active()) {
    __imp__sub_82519508(ctx, base);
    return;
  }
  const uint32_t manager = wwe2k14::crowd_live::Be32(base, wwe2k14::crowd_live::kManagerGlobal);
  rdr_scene::live::crowd::The().BeginDraw(manager ? wwe2k14::crowd_live::Be32(base, manager + wwe2k14::crowd_live::kReadRingOffset) : 0);
  __imp__sub_82519508(ctx, base);
  rdr_scene::live::crowd::The().EndDraw();
  if (wwe2k14::crowd_live::g_floor_observe.load(std::memory_order_relaxed)) {  // S101 lane 82: the floor observer's register reads, the live check's line (every 600th crowd draw)
    static uint32_t n = 0;
    const auto& s = wwe2k14::crowd_live::g_floor_stats;
    if (++n % 600 == 1)
      REXLOG_INFO("[scene][crowd] floor op 21: seen {}, taken {}, rejected: regs {}, type {}, group {}, lod {}, index {}, element {}", s.seen, s.taken, s.rejected[1], s.rejected[2], s.rejected[3], s.rejected[4], s.rejected[5], s.rejected[6]);
  }
}
