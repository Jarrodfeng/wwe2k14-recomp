// scene_skip_nodes.hooks.cpp: the strong definitions of scene_skip_nodes.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_skip_nodes.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_skip_nodes.h"

//@ hook_units: mark replaces=1 wrap=0 lines=107
// sub_82C13A80: slot 19 of the skinned-model vtable: loops over [model+552] passes and records the model's own command buffer ([model+520]) around sub_82C04DF0 (begin / end recording:
// sub_82C27548 / sub_82C274C0). A skipped sub_82C04DF0 inside it would seal an EMPTY buffer, so the whole builder is skipped (db: model_submit_vtable_slot19_pass_loop; draw_origin.h's hook is on sub_82C04DF0).
// SKIP-ORIGINAL: on an OURS frame the whole model command-buffer builder is skipped (the comment above: a skipped inner draw would seal an empty buffer)
REX_HOOK_RAW(sub_82C13A80) {
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::ModelRecord)) return;   // it writes [model+624/628] and puts them back at its end: nothing to keep
  __imp__sub_82C13A80(ctx, base);
}

// The ring task's two colour draw callbacks (sub_825D0438: posts, turnbuckles, covers, ropes, the ropes' plane proxy; sub_825D01F0: ropes for the other pass). Each saves per-thread render
// context words, sets pass state and puts both back: nothing to keep from the state. What they WRITE (turnbuckle / cover placement from the rope grid) is lane A's input to move (SCENE_SKIPS.md).
// SKIP-ORIGINAL: on an OURS frame the ring task's colour callback is skipped (the comment above), the ring pieces' own pose kept (PoseRidsRing)
REX_HOOK_RAW(sub_825D0438) {
  rdr_scene::live::ringrecompute::RopeView view;   // S103 RLB: the draw thread's camera as the game's classifier (sub_827405F8) asks for it, read before the skip test (RLV.md rows 2, 14)
  if (rdr_scene::live::ringrecompute::RingViewWanted()) wwe2k14::scene_skip_nodes::ReadRingView(ctx, base, view);
  rdr_scene::live::ringrecompute::NoteRing(ctx.r3.u32 - 24, wwe2k14::scene_skip::HookFrame(), &view);   // S103 C3: the ring object X (ring.md section 4: r3 - 24), in every mode, before the skip test
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::RingColour)) {
    rdr_scene::live::ringrids::PoseRidsRing(ctx, base, wwe2k14::scene_skip::HookFrame());   // S110 RINGBREAK: the game's own per-slot pose of the ring pieces while the ring is broken (bit 0 of 0x837632FA); a byte read otherwise
    return;
  }
  __imp__sub_825D0438(ctx, base);
}
// SKIP-ORIGINAL: on an OURS frame the ring task's second colour callback (the ropes for the other pass) is skipped (the comment above)
REX_HOOK_RAW(sub_825D01F0) {
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::RingColour2)) return;
  __imp__sub_825D01F0(ctx, base);
}

// SKIP-ORIGINAL: on an OURS frame the plane node is skipped after its proxy list is noted and zeroed
REX_HOOK_RAW(sub_827EF070) {
  wwe2k14::scene_skip_nodes::NotePlaneProxies(base, ctx.r3.u32);   // S103 A3 (S8): the list as it stands at the node's entry, before any path zeroes it
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::Plane)) {
    wwe2k14::scene_skip_nodes::PlaneZeroProxies(base, ctx.r3.u32);
    return;
  }
  __imp__sub_827EF070(ctx, base);
}

// The pre-light light-cube manager's per-frame entry: slot choice + sub_827EBA00 (re-bake only when the five light rows changed: the rows it stores are what it compares with next time, so a skipped
// call just makes the next walked frame re-bake). Nothing else is known to read what it writes [U: SCENE_SKIPS.md row 9].
// SKIP-ORIGINAL: on an OURS frame the light-cube manager entry is skipped (the comment above: the next walked frame re-bakes)
REX_HOOK_RAW(sub_827EBE78) {
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::PreLight)) return;
  __imp__sub_827EBE78(ctx, base);
}

// The sweat node: under Ours it returns and does NOT consume its two request flags (+136 init packets, +200 map clear): they stay pending for the game's next WALKED frame, so a fallback frame
// after Ours frames finds the requests the game would have served and builds / clears its own map (review F1). Lane A reads both flags at their writers; ours must treat them as levels, not edges.
// S103 SWF (docs\systems\liquid_map.md): the entry is where the liquid map's live items are final (SWB section 1), so the hook records them first (liquid_glue.h: read only, one relaxed load when no sink wants them). Under Ours our own
// map replaces the game's, so the node's request flag +136 (the clear: create, blood level 0, the Swet reset) must be an EDGE for it: the recorded row carries it and the hook then writes 0, as the game's node does at 0x8279AE00
// after its clear packets (a level would clear our persistent map every frame, a flag nobody consumes). A walked frame leaves the flag to the node.
// S108 BLD2 (docs\research\s108\BLD_plan.md section 10): the rebuild request +200 IS set (sub_82727F30, with +136, at the post-match scene and other instant level changes). Its only clearers are inside the node's ALT draw
// (sub_8279A328: item bit 27, entry +12; sub_8279AC78: +200), which our skip never runs: left alone every later row would be a rebuild. So, like +136, the hook's recorded row carries it and the glue performs exactly
// those three writes (liquid_hook.h ApplyAltConsume), only for a recorded rebuild row.
// SKIP-ORIGINAL: on an OURS frame the sweat node is skipped and its request flags stay pending for the next walked frame (the comment above); otherwise the original runs
REX_HOOK_RAW(sub_8279ACD8) {
  rdr_scene::live::liquid::AltConsume alt;
  const uint32_t recorded = wwe2k14::liquid_glue::OnNode(ctx.r3.u32, wwe2k14::scene_skip::HookFrame(), &alt);
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::Sweat)) {
    if ((recorded & 2u) && wwe2k14::scene_skip_nodes::Rd(base, ctx.r3.u32 + rdr_scene::live::liquid::kMapClear) != 0) wwe2k14::scene_skip_nodes::Wr(base, ctx.r3.u32 + rdr_scene::live::liquid::kMapClear, 0);   // only when the recorded row carried the request
    if (recorded & 4u)
      rdr_scene::live::liquid::ApplyAltConsume(alt, [&](uint32_t a, uint32_t& v) { v = wwe2k14::scene_skip_nodes::Rd(base, a); return true; }, [&](uint32_t a, uint32_t v) { wwe2k14::scene_skip_nodes::Wr(base, a, v); });
    return;
  }
  __imp__sub_8279ACD8(ctx, base);
}

// SKIP-ORIGINAL: on an OURS frame the particle node retires its particles only and returns (ParticlesRetireOnly); otherwise the original runs
REX_HOOK_RAW(sub_82254E30) {
  const bool asks_scene = wwe2k14::scene_particle_glue::NoteNode(ctx.r3.u32, ctx.r13.u32, wwe2k14::q2d_tap::RowsThisFrame(), wwe2k14::q2d_tap::SeqNow());   // S103 F2: the pass object, for the particle source (mode 0: one relaxed load); S103 MP: + the thread block (the node's camera) and the 2D row count; S111 FLATSEQ: + the 2D store's last ticket (the flat drawer's position)
  // S103 FLAT (scene_stamp_rule.h): stream-free, a menu backdrop call (screen camera) or a call that draws nothing must not take the Scene3D decision: it would stamp the frame as 3D and no menu / load / results
  // frame could ever be flat. Such a call just walks (the original), as a not-READY menu frame always did. The stream build asks as before.
  const bool ask = asks_scene;
  if (ask && wwe2k14::scene_skip::Ours(::scene_skip::Hook::Particles)) {
    if (wwe2k14::scene_skip_nodes::ParticlesRetireOnly(ctx, base, ctx.r3.u32)) return;
    ::scene_skip::NotSkipped(::scene_skip::Hook::Particles);   // an early out: the original does nothing either
  }
  __imp__sub_82254E30(ctx, base);
}

// sub_82BF8118: the cached-command-buffer replay (op 20), never seen in coverage. NOT skipped (its return value is unknown); this hook only says so the first time it runs under mode 2, because an OURS frame
// would then hold an op-20 replay the contract counts as a double (review F2). The dispatcher sub_82C13C88 picks it when [model+560] is non-zero.
REX_HOOK_RAW(sub_82BF8118) {
  static std::atomic<bool> said{false};
  if (!said.exchange(true))
    REXLOG_WARN("[scene][skips] sub_82BF8118 (cached command buffer replay, [model+560] != 0) ran under --wwe2k14_rdr_scene=2: its op-20 draws are NOT skipped (a double on an OURS frame); needs its own skip");
  __imp__sub_82BF8118(ctx, base);
}

// The post module's draw node (slot 1): the state save / set / restore it brackets the effects with is balanced, so a skipped walk leaves the device state as it found it (OWN_THE_PASS.md 11).
// The post module's UPDATE task (sub_82C1E7B8, group 20) is a different function and keeps running. The census line is logged from here (once per frame).
// S103 T (SCENE_SKIPS.md 4a): T_FillColorDepth is the RESTORE of the scene colour / depth (images 2 / 5, which the skipped walks never wrote) into the frame pair (8 / 9) [L: POST_PROMOTION_MAP.md row R;
// post_effects.md: sub_827FC798 "restores colour and depth"]. Under OURS the frame image is our picture: the restore would paint the empty scene colour over it (run 7262: black). Its three callers
// (sub_827F10C8, sub_827F0F20, sub_827FC798) are scene draw nodes; the function keeps no state (an op-68 quad with the device states saved and restored around it), so a skipped call leaves nothing
// behind. Menus and every walked frame: Ours() is false and the original runs.
// SKIP-ORIGINAL: on an OURS frame the scene colour / depth restore is skipped (the comment above: it would paint the empty scene colour over our picture)
REX_HOOK_RAW(sub_82C1F728) {
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::FillColorDepth)) return;
  __imp__sub_82C1F728(ctx, base);
}

// SKIP-ORIGINAL: on an OURS frame the post module's draw node is skipped (the comment above: its device-state bracket is balanced)
REX_HOOK_RAW(sub_82C1E840) {
  scene_inputs::period::g_post_node_clock.Note(wwe2k14::scene_skip::HookFrame());   // S111 CUTREACH review: the clock this node runs on (log only), noted before the skip test
  wwe2k14::scene_skip::MaybeLog(::scene_skip::Hook::Post);
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::Post)) return;
  __imp__sub_82C1E840(ctx, base);
}
