// ramp_menu.hooks.cpp: the strong definitions of ramp_menu.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of ramp_menu.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "ramp_menu.h"

//@ hook_units: mark replaces=1 wrap=0 lines=65
// The VISUAL PRESENTATION page's handler (r3 = the pause flow, r4 = the action of the row picked). Every CAMERA CUTS question is made
// here (sub_8238B5F0's only callers), so the last question made is the one flow state 4 answers.
REX_HOOK_RAW(sub_8235C218) {
  using namespace wwe2k14::ramp_menu;
  g_question = 0;
  if (ctx.r4.u32 != kRampAction || !RowOn()) {
    __imp__sub_8235C218(ctx, base);
    return;
  }
  uint8_t* cuts = wwe2k14::gfx_menu::HostPtr(kCameraCutsByte);
  const uint8_t saved = *cuts;
  *cuts = QuestionByte(RampOn());  // the question opens on our value (the game's own rule: 1 -> row 0, ON)
  ctx.r4.u64 = 0;                  // CAMERA CUTS' branch: the game's ON / OFF question
  __imp__sub_8235C218(ctx, base);
  *cuts = saved;
  const uint32_t q = ctx.r3.u32;
  if (!q) {
    REXLOG_WARN("[wwe2k14][ramp] RAMP CAMERA: the game made no question (no memory?)");
    return;
  }
  wwe2k14::gfx_menu::CallGuest(ctx, base, sub_823A1E48, q, kVpHeaderText, wwe2k14::gfx_menu::kTextRamp);
  g_question = q;
  REXLOG_INFO("[wwe2k14][ramp] RAMP CAMERA picked: the ON / OFF question {:08X} (now {})", q, RampOn() ? "ON" : "OFF");
}

// Flow state 4 (r3 = the pause flow, its current menu at +104 = the question; r4 = the row picked). Ours: the game is handed its own
// no-write answer (it destroys the question and rebuilds page 3, CAMERA CUTS untouched), and the answer is ours.
REX_HOOK_RAW(sub_8235CBE0) {
  using namespace wwe2k14::ramp_menu;
  const bool ours = g_question && wwe2k14::gfx_menu::W(base, ctx.r3.u32 + 104) == g_question;
  g_question = 0;
  if (!ours) {
    __imp__sub_8235CBE0(ctx, base);
    return;
  }
  const uint32_t answer = ctx.r4.u32;
  ctx.r4.u64 = kAnswerNoWrite;
  __imp__sub_8235CBE0(ctx, base);
  const bool before = RampOn(), now = AnswerToValue(answer, before);
  REXLOG_INFO("[wwe2k14][ramp] RAMP CAMERA answer {}: {} -> {}", int32_t(answer), before ? "ON" : "OFF", now ? "ON" : "OFF");
  if (now != before) {
    rex::cvar::SetFlagByName(kFlag, now ? "true" : "false");
    Save(now);
  }
  const uint32_t page = ctx.r3.u32;  // the rebuilt page 3 (sub_82385598(menu, 3, 0, pad))
  if (page && HasRampRow(wwe2k14::gfx_menu::HostPtr(page), wwe2k14::gfx_menu::kTextRamp))
    wwe2k14::gfx_menu::CallGuest(ctx, base, sub_82391100, page, kRampAction);
}

// The flow's cancel step (r3 = the pause flow, its current menu at +104; reached when the menu closed with no result: B). For a CAMERA
// CUTS question (state 4) the game rebuilds page 3 with the cursor on CAMERA CUTS and writes nothing; for ours the cursor goes back to
// RAMP CAMERA. sub_8235BC90 stores the new page at [flow+104] itself and returns no menu in r3 (+314, +31C..+324).
REX_HOOK_RAW(sub_8235BC90) {
  using namespace wwe2k14::ramp_menu;
  using wwe2k14::gfx_menu::W;
  const uint32_t flow = ctx.r3.u32;
  const bool ours = g_question && W(base, flow + 104) == g_question;
  if (ours) g_question = 0;
  __imp__sub_8235BC90(ctx, base);
  if (!ours) return;
  const uint32_t page = W(base, flow + 104);
  REXLOG_INFO("[wwe2k14][ramp] RAMP CAMERA question left with B: still {}", RampOn() ? "ON" : "OFF");
  if (page && HasRampRow(wwe2k14::gfx_menu::HostPtr(page), wwe2k14::gfx_menu::kTextRamp))
    wwe2k14::gfx_menu::CallGuest(ctx, base, sub_82391100, page, kRampAction);
}
