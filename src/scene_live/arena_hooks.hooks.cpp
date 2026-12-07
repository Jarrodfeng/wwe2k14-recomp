// arena_hooks.hooks.cpp: the strong definitions of arena_hooks.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of arena_hooks.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "arena_hooks.h"

//@ hook_units: mark replaces=1 wrap=0 lines=7
// sub_827F8730 = the per-frame loop over the light sets (see the header). Post-hook: the original, then a read.
REX_HOOK_RAW(sub_827F8730) {
  const uint32_t mgr = ctx.r3.u32;
  __imp__sub_827F8730(ctx, base);
  if (rdr_scene::live::Enabled()) wwe2k14::scene_live::OnLightSets(base, mgr);
}


//@ hook_units: after=7acb50a4417e#1 replaces=0 wrap=0 lines=68
// S103 CAE (review F1): the stage destructor body sub_824E9858 (its deleting wrapper sub_824EBE58 and the derived destructors sub_827641C8 / sub_82764580 all run it; [C q decomp: it resets the vtable words 0x82016560 /
// +1152 / +1168 / +1184 and frees the stage's members; data word 0x821E5C20]). Pre-hook: the stage_fx contributor drops the stage the moment the game frees it. The destructor writes neither +1216 nor 0x83763544.
REX_EXTERN(__imp__sub_824E9858);
REX_HOOK_RAW(sub_824E9858) {
  wwe2k14::arenaworld::StageFreedHook(ctx.r3.u32);
  __imp__sub_824E9858(ctx, base);
}
// S103 CAR (BCA G1 piece 1): sub_8342A8D8(loader, light) opens the created arena's light set /CARL/%04d (r4 & 255; the game retries /CARL/0000 when it is missing). Its one caller is the created-arena loader sub_8342AA30
// (0x8342ADFC). The stage keeps the CAEN / CASD indices itself ([stage + 21184 / 21188]) but not this one, so the stage_fx contributor takes it from this pre-hook (one atomic store; no guest read, no behaviour change).
REX_EXTERN(__imp__sub_8342A8D8);
REX_HOOK_RAW(sub_8342A8D8) {
  if (rdr_scene::live::stagefx::StageFxRegistered()) rdr_scene::live::stagefx::StageFx().NoteCarLight(ctx.r4.u32);
  __imp__sub_8342A8D8(ctx, base);
}
// S103 EPS (360 HABIT row 10; docs\research\s103\PHS.md "BG66"): sub_825BB0E0 = the stage-page pass object's draw (vtable 0x8201F28C slot 1; this = object + 16, 0 direct callers: data words 0x8201F290 / 0x821E9608).
// In the stream-free build it is skipped while the live stage has no page consumer (page_skip_core.h: the arena's published page flag, or BG66 + sequence 76 until the flag is known) AND the object's entrance
// word [this + 72] (obj + 88) is 0 (a set word runs sub_825BACE0, which writes obj + 416 + 16 i: such a frame is never skipped).
// THE SAVING IS GUEST-CPU WORK ONLY: the body records ~40 render-state / pass records into the guest's command buffer and replays them (owner_guest_gpu_only: the stream-free build runs NO GPU work for them, and our own
// BG66 page is empty). Nothing the owned renderer draws changes.
// What the skip replays (the EPS adversary, q decomp sub_825BB0E0 / sub_82BCC510 / sub_82274678, docs\research\s103\PHS.md): ONLY the write at 0x825BB354..0x825BB358, sub_82BCC510([0x8392DDA4], [this + 48]) = the page
// texture handle at word +1180 of the calling thread's 2208-byte element (read back by sub_827F22C8, 0x827F2434, the LightMapParam upload), under the body's own tests ([0x83763544] != 0, [0x8392DDA4] != 0). Everything else is
// identity on guest state: the device getters read at its start (+88..+D0) are the values its tail (+210..+258) sets back, [0x83929A68]+300 / +304 are restored from r26 / r25, the 0x8392DD80 record is saved + reset by
// sub_82274678 and copied back by the loop at 0x825BB37C. The one call the tail does not undo, sub_82BB7BD0(dev, 0, 2) (vtable slot 30, +138), is sub_82C23FE0 = recorder_set_sampler_filter, stage 0 filter code 2 [C, Opus
// review]: it only records a record; nothing in the stream-free build consumes it. Return value: the original leaves r3 = [0x8392DDA4] after the replayed call (sub_82BCC510 returns its r3) when [0x83763544] != 0, else
// r3 = this; a vtable task slot, callers ignore it [U: the dispatcher was not read]; the hook leaves the same r3 either way.
REX_EXTERN(__imp__sub_825BB0E0);
REX_EXTERN(sub_82BCC510);
// SKIP-ORIGINAL: the stream-free page skip (pageskip::ShouldSkip) answers like the original's tail without walking the page pass (the comment inside the branch); otherwise the original runs
REX_HOOK_RAW(sub_825BB0E0) {
  scene_inputs::period::g_page_node_clock.Note(wwe2k14::g_guest_frame.load(std::memory_order_relaxed));   // S111 CUTREACH review: the clock the page pass runs on (log only; both builds), noted before the skip test
  namespace ps = wwe2k14::pageskip;
  ps::g_called.fetch_add(1, std::memory_order_relaxed);
  if (ps::g_on.load(std::memory_order_relaxed)) {
    namespace sl = wwe2k14::scene_live;
    ps::Inputs in;
    in.stream_free = true, in.cvar_on = true;
    uint32_t stage_id = 0;
    in.stage_known = rdr_scene::live::stagefx::StageFx().StageIdRead(stage_id);
    in.stage_arena = in.stage_known && stage_id < 0x7FFFFFFFu ? int32_t(stage_id) : -1;
    in.flag = ps::PageFlagFor(in.stage_arena);
    in.entrance_word_known = sl::Readable(base, ctx.r3.u32, 72);
    in.entrance_word = in.entrance_word_known ? sl::Rd32(base, ctx.r3.u32 + 72) : 0;   // [this + 72] = obj + 88, the stage-page entrance word (PHS B7)
    if (in.flag == ps::PageFlag::Unknown && in.stage_arena == ps::kEditorArena) {   // the fallback's second test, read only when it can matter: [[[0x839400F8]] + 48] (step_rate.h OnFrameInner)
      const uint32_t p1 = sl::Readable(base, 0x839400F8u, 0) ? sl::Rd32(base, 0x839400F8u) : 0;
      const uint32_t p2 = p1 >= 0x40000000u && p1 < 0xE0000000u && sl::Readable(base, p1, 0) ? sl::Rd32(base, p1) : 0;
      if (p2 >= 0x40000000u && p2 < 0xE0000000u && sl::Readable(base, p2, 48)) in.seq_known = true, in.seq_id = sl::Rd32(base, p2 + 48);
    }
    if (ps::ShouldSkip(in)) {
      ps::g_skipped.fetch_add(1, std::memory_order_relaxed);
      const uint32_t self = ctx.r3.u32;
      const uint32_t global = sl::Readable(base, 0x8392DDA4u, 0) ? sl::Rd32(base, 0x8392DDA4u) : 0;
      const bool stage_global = sl::Readable(base, 0x83763544u, 0) && sl::Rd32(base, 0x83763544u) != 0;   // the body's own outer test (0x825BB0F4): nothing at all runs without it
      if (stage_global && global != 0 && sl::Readable(base, self, 48)) {
        ctx.r3.u64 = global, ctx.r4.u64 = sl::Rd32(base, self + 48);
        sub_82BCC510(ctx, base);   // a leaf (no stack, no calls): r1 / lr stay as they are; returns r3 = global, as the original's tail does
      } else if (stage_global) {
        ctx.r3.u64 = global;       // the original's r3 = [0x8392DDA4] (0 here) with no call made
      }
      return;
    }
  }
  __imp__sub_825BB0E0(ctx, base);
}
REX_HOOK_RAW(sub_824E5340) {
  const uint32_t self = ctx.r3.u32;  // saved before the call (r3 is the return value afterwards)
  __imp__sub_824E5340(ctx, base);
  wwe2k14::arenaworld::StageSetupHook(wwe2k14::g_guest_frame.load(std::memory_order_relaxed), self);  // lane 130 (logs the first 16 calls)
}
