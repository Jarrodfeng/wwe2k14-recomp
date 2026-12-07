// scene_crowd.hooks.cpp: the strong definitions of scene_crowd.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of scene_crowd.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "scene_crowd.h"
#include "draw_origin.h"  // S101 names: RecordTag in the op-15 recorder hook; S115 S3h: only the hook body names it

//@ hook_units: mark replaces=1 wrap=0 lines=119
// The op-21 recorder: the crowd's member constants.
// SKIP-ORIGINAL: the card / member cuts skip op-21 records they drop with their op 15 (KnockOut, SkipCardOp21, SkipMemberOp21), and an open scene_crowd run in mode 1 records the member without calling the recorder; every other call runs the original
REX_HOOK_RAW(sub_82BB27D8) {
  using namespace wwe2k14::scene_crowd;
  wwe2k14::q2d_tap::OnOp21(ctx, base);   // S103 I1: read only (the 2D layer's constants c0 / c1 / c28 while a T_Rect / movie scope is open: a thread_local flag test otherwise); before every skip below. (S103 I3 review: the thread's register shadow is NOT updated here: OnOp21Regs runs only before each call of the original recorder below)
  // S101 lane27: observe the member (read only), then the hook goes on as before. This recorder is game-wide: the return address is tested first.
  if (wwe2k14::crowd_live::IsCrowdOp21(uint32_t(ctx.lr)) && wwe2k14::crowd_live::Active()) wwe2k14::crowd_live::OnOp21(ctx, base);
  // S102 UQ1 (R22 cut 6; wwe2k14_rdr_record_skip bit 1): the observer above has read the card's world, so ours has everything it will ever read from this op-21; the recorder itself is not called for a far card the card cut
  // drops (its op-15 is dropped with it: card_thin_core.h Decider::SkipCardOp21 / PairOp15). Only the card loop's site; the legacy runs path (r.first_valid) never skips; MUST stay after the observer (lint: tools/crowd/record_skip_check.py).
  if (wwe2k14::card_thin::KnockOut(uint32_t(ctx.lr), true)) return;   // S102 UQ1 TEST ONLY (wwe2k14_rdr_record_skip bit 0x80): after the observer, before everything else
  if (uint32_t(ctx.lr) == wwe2k14::card_thin::kCardOp21Return && !t_run.first_valid &&
      wwe2k14::card_thin::SkipCardOp21(uint32_t(ctx.lr), ctx.r5.u32, [] { rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp(); return cp && cp->scene_crowd_blocked(); },
                                       [base](uint32_t a) { return wwe2k14::crowd_live::Be32(base, a); }, ctx.r4.u32, ctx.r6.u32))
    return;
  if (!t_run.first_valid && wwe2k14::member_thin::SiteOfOp21(uint32_t(ctx.lr)) >= 0 &&   // S102 UQ2 (bits 2 / 4): a stands / floor member the member cut drops: its op 21 goes with its op 15 (same rules as the cards)
      wwe2k14::member_thin::SkipMemberOp21(uint32_t(ctx.lr), wwe2k14::crowd_live::g_floor_observe.load(std::memory_order_relaxed),
                                           [] { rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp(); return cp && cp->scene_crowd_blocked(); },
                                           ctx.r5.u32, [base](uint32_t a) { return wwe2k14::crowd_live::Be32(base, a); }, ctx.r4.u32, ctx.r6.u32))
    return;
  if (wwe2k14::plane::Active()) wwe2k14::plane::OnOp21(ctx);  // lane 139: the plane shadow chain's constants (sub_82BF22C8 / sub_827ECD10); read only, tests the return address first
  if (rdr_scene::live::circles::Tracker::IsOurs(uint32_t(ctx.lr)) && wwe2k14::circles::Active()) wwe2k14::circles::OnOp21(ctx);  // lane 136: the circle blob shadows' constants (T_CircleShadow, sub_82812E90); read only, tests the return address first
  // S102 U2 (R22 cut 5; wwe2k14_rdr_upd_lean bit 8): this recorder is game-wide and only two return addresses (the block draw's and the card loop's) can ever continue past the test below. A call from
  // anywhere else always ends in the original, whatever the cvar, the open run or the command processor say, so it goes there before the cvar read and the Cp() / blocked query it would make first
  // (pure reads). Same behaviour by construction (tools\upd_lean lints that the branch below keeps both sites).
  if (wwe2k14::upd_lean::On(wwe2k14::upd_lean::kCrowdHooks) && uint32_t(ctx.lr) != kOp21Return && uint32_t(ctx.lr) != kCardOp21Return) {
    wwe2k14::q2d_tap::OnOp21Regs(ctx, base);   // S103 I3 review: the register shadow, only where the original recorder runs
    __imp__sub_82BB27D8(ctx, base);
    return;
  }
  int mode = REXCVAR_GET(wwe2k14_scene_crowd);
  Run& r = t_run;
  // (Review: with MSAA - predicated tiling - the command processor cannot use the runs: every member recorded.)
  if (mode && !r.first_valid) {
    if (rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp(); !cp || cp->scene_crowd_blocked()) mode = 0;
  }
  // (Session 87: the card loop's site too, with its own switch; an open run continues only at its own site.)
  const uint32_t lr = uint32_t(ctx.lr);
  const bool card = lr == kCardOp21Return && (r.first_valid ? r.op15_return == kCardOp15Return
                                                             : REXCVAR_GET(wwe2k14_scene_crowd_cards));
  const bool block = lr == kOp21Return && (!r.first_valid || r.op15_return == kOp15Return);
  if ((!mode && !r.first_valid) || !(block || card) || ctx.r4.u32 != 76 || ctx.r6.u32 != 3) {
    wwe2k14::q2d_tap::OnOp21Regs(ctx, base);   // S103 I3 review
    __imp__sub_82BB27D8(ctx, base);
    return;
  }
  if (!r.first_valid) {
    r.mode = mode;
    r.op15_return = card ? kCardOp15Return : kOp15Return;
    r.scratch = card ? kCardScratch : kScratch;
    r.matrix = card ? kCardMatrix : kMatrix;
    ReadMatrix(base, ctx.r5.u32, r.first);
    r.first_valid = true;
    wwe2k14::q2d_tap::OnOp21Regs(ctx, base);   // S103 I3 review
    __imp__sub_82BB27D8(ctx, base);
    return;
  }
  if (!r.open) {  // (a second constant record before the first draw: not the pattern - recorded, the run restarts)
    ReadMatrix(base, ctx.r5.u32, r.first);
    wwe2k14::q2d_tap::OnOp21Regs(ctx, base);   // S103 I3 review
    __imp__sub_82BB27D8(ctx, base);
    return;
  }
  ReadMatrix(base, ctx.r5.u32, r.cur);
  r.cur_valid = true;
  if (r.mode == 2) {
    wwe2k14::q2d_tap::OnOp21Regs(ctx, base);   // S103 I3 review: mode 1 never calls the recorder here, so it never reaches the shadow either
    __imp__sub_82BB27D8(ctx, base);
  }
}

// The op-15 recorder: the crowd's member draws.
// SKIP-ORIGINAL: the crowd draw records the cuts drop (KnockOut, DropDraw, DropCard, DropMember) are not made, and a run member in mode 1 is folded into the run without the original record; every other call runs the original
REX_HOOK_RAW(sub_82BB10C0) {
  if (wwe2k14::card_thin::KnockOut(uint32_t(ctx.lr), false)) return;   // S102 UQ1 TEST ONLY (bit 0x80): the draw record is not made
  wwe2k14::draw_origin::RecordTag origin_tag(ctx, base, 15);  // S101 names: the record carries its submitter (draw_origin.h)
  if (wwe2k14::plane::Active()) wwe2k14::plane::OnBlurDraw(ctx);  // lane 139: the plane blur's draw (LR 0x827EEC88): snapshot of its constants; read only
  using namespace wwe2k14::scene_crowd;
  Run& r = t_run;
  // S101 lane 50 (P2b): a crowd block / card draw ours replaces is not recorded (own switch; only outside an open scene_crowd run).
  if (!r.first_valid) {   // lane 175: DropCard = the far cards thin record (card_thin_hook.h; off unless --wwe2k14_rdr_card_cut)
    rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp();
    const bool tiled = cp && cp->scene_crowd_blocked();   // S102 T2: MSAA / predicated tiling: member_thin's guard (a tiled frame runs the crowd draw once per tile): every card stays
    if (wwe2k14::crowd_skip::DropDraw(uint32_t(ctx.lr)) || wwe2k14::card_thin::DropCard(uint32_t(ctx.lr), tiled)) return;
    if (wwe2k14::card_thin::TakeReplay()) wwe2k14::scene_crowd::ReplayOp21(ctx, base, wwe2k14::scene_crowd::kCardMatrix);   // S102 UQ1 review F1
  }
  if (!r.first_valid && wwe2k14::member_thin::IsMemberSite(uint32_t(ctx.lr)) && wwe2k14::member_thin::Observing()) {  // lane 272: the stands / floor members' thin record (member_thin_hook.h; inert as built). Tiled = MSAA / predicated tiling (the crowd draw runs once per tile); cp is NULL under guest_gpu_only (default): not tiled there, a doubled tally would be caught by CheckTally (hole, latch).
    rex::graphics::CommandProcessor* cp = wwe2k14::half2::Cp();
    if (wwe2k14::member_thin::DropMember(uint32_t(ctx.lr), cp && cp->scene_crowd_blocked(), wwe2k14::crowd_live::g_floor_observe.load(std::memory_order_relaxed))) return;
    if (wwe2k14::member_thin::TakeReplay())   // S102 UQ2 review F1: the cut kept a member whose op 21 was skipped: record it now
      wwe2k14::scene_crowd::ReplayOp21(ctx, base, uint32_t(ctx.lr) == wwe2k14::member_thin::kFloorOp15Return ? wwe2k14::scene_crowd::kFloorMatrix : wwe2k14::scene_crowd::kMatrix);
  }
  if (!r.first_valid || uint32_t(ctx.lr) != r.op15_return) {
    __imp__sub_82BB10C0(ctx, base);
    return;
  }
  if (!r.open) {
    __imp__sub_82BB10C0(ctx, base);
    r.open = true;
    return;
  }
  if (!r.cur_valid) {  // (a draw without its constants: not the pattern)
    __imp__sub_82BB10C0(ctx, base);
    return;
  }
  r.others.insert(r.others.end(), r.cur, r.cur + 12);
  r.cur_valid = false;
  if (r.mode == 2) __imp__sub_82BB10C0(ctx, base);
}

// The next group's op 14 (SetStreamSource): the previous group's run ends before it.
REX_HOOK_RAW(sub_82BB0F30) {
  using namespace wwe2k14::scene_crowd;
  wwe2k14::member_thin::OnOp14(uint32_t(ctx.lr));  // lane 272: a stands group / floor object mesh begins a member run
  if (t_run.first_valid && t_run.op15_return == kOp15Return && uint32_t(ctx.lr) == kGroupReturn) {
    Flush(ctx, base, ctx.r1.u32);
  }
  __imp__sub_82BB0F30(ctx, base);
}


//@ hook_units: after=da39a3ee5e6b#17 replaces=0 wrap=0 lines=43
// The block's end: the last group's run ends.
REX_HOOK_RAW(sub_82518340) {
  using namespace wwe2k14::scene_crowd;
  const uint32_t entry_r1 = ctx.r1.u32;
  wwe2k14::crowd_skip::t_draws.BeginRun();  // S101 lane 50: the block draw is also a run boundary of the (refused) P2b trigger rule
  wwe2k14::member_thin::OnMemberLoopEntry(wwe2k14::member_thin::kStands);   // S102 UQ2
  wwe2k14::cost::CrowdSpan cost_span;  // S101 lane 83: the crowd block's recording (to the end of the call)
  __imp__sub_82518340(ctx, base);
  {   // S102 UQ2: the last stands member of the call had its op 21 skipped: record ONE op 21 with its world
    uint32_t tail[12];
    if (wwe2k14::member_thin::TakeMemberTail(wwe2k14::member_thin::kStands, tail)) RecordTailOp21(ctx, base, entry_r1 - kFrameSize, kScratch, kMatrix, tail);
  }
  if (t_run.first_valid && t_run.op15_return == kOp15Return) Flush(ctx, base, entry_r1 - kFrameSize);
}

// Session 87: the card loop's end (one block's cards = one run).
REX_HOOK_RAW(sub_82512F70) {
  using namespace wwe2k14::scene_crowd;
  const uint32_t entry_r1 = ctx.r1.u32;
  wwe2k14::bake_skip::OnCardLoop(ctx.r3.u32);  // lane 155: the type's cards are asked for (the bake skip's ledger)
  wwe2k14::card_thin::OnCardLoop();  // lane 175: a type loop begins (the first card draw of it is kept)
  wwe2k14::crowd_live::t_card_block = ctx.r3.u32;  // S101 lane27: the card loop's block i (r3 at entry), for the op-21 observer
  wwe2k14::cost::CrowdSpan cost_span;  // S101 lane 83: the card loop's recording
  __imp__sub_82512F70(ctx, base);
  {   // S102 UQ1 review F1: the loop skipped its last card's op-21: record ONE op-21 with that card's world (the game's constant shadow then ends the loop as it would have), the way Flush does
    uint32_t tail[12];
    if (wwe2k14::card_thin::TakeTail(tail)) RecordTailOp21(ctx, base, entry_r1 - kCardFrameSize, kCardScratch, kCardMatrix, tail);
  }
  if (t_run.first_valid && t_run.op15_return == kCardOp15Return) Flush(ctx, base, entry_r1 - kCardFrameSize);
}

// S102 UQ2 (bit 4): the floor object's draw (sub_8276EAA0; frame 480, scratch r1+272 = addi r3,r1,272 at 0x8276ECF8, matrix r1+112 = addi r5,r1,112 at 0x8276ECD8). A hook only for the loop-exit op 21 of a skipped tail.
REX_EXTERN(__imp__sub_8276EAA0);
// SKIP-ORIGINAL: on an OURS frame the floor-seat group's draw is skipped (the comment inside: S103 H); otherwise the original runs
REX_HOOK_RAW(sub_8276EAA0) {
  // S103 H: the frame is OURS: the floor-seat group's draw (the seated ringside people, a task beside the crowd entry: scene_skip_cut.py REACH, review F5) is skipped; the floor members' op-21 reader inside it is lane A / D's to move
  if (wwe2k14::scene_skip::Ours(::scene_skip::Hook::FloorSeats)) return;
  const uint32_t entry_r1 = ctx.r1.u32;
  wwe2k14::member_thin::OnMemberLoopEntry(wwe2k14::member_thin::kFloor);
  __imp__sub_8276EAA0(ctx, base);
  uint32_t tail[12];
  if (wwe2k14::member_thin::TakeMemberTail(wwe2k14::member_thin::kFloor, tail)) RecordTailOp21(ctx, base, entry_r1 - wwe2k14::scene_crowd::kFloorFrameSize, wwe2k14::scene_crowd::kFloorScratch, wwe2k14::scene_crowd::kFloorMatrix, tail);
}
