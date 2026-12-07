// entrance_theme.hooks.cpp: the strong definitions of entrance_theme.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of entrance_theme.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "entrance_theme.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=37
// The sound engine's post wrapper for the emitters: r3 = engine, r4 = out playing id, r5 = game object, r6 = event name,
// r7 = emitter, r8 = callback; 0 = posted, 2 = the engine did not post. Called by emitter slots 1 to 4 (vtable 0x82060048).
REX_HOOK_RAW(sub_82AA6300) {
  using namespace wwe2k14::entrance_theme;
  char name[48];
  ReadName(base, ctx.r6.u32, name, sizeof(name));
  wwe2k14::timing_diag::MusicPost(name, ctx.r7.u32, "slot");  // S115 TIMINGDIAG (log only, --wwe2k14_timing_log)
  wwe2k14::victory_theme::OnGamePost(name, ctx.r7.u32);  // (before the filter: it also keeps the music reverb posts)
  if (!Interesting(name)) return __imp__sub_82AA6300(ctx, base);
  const Song ours = Ours();
  const PostDecision d = OnEmitterPost(uint32_t(ctx.lr), name, ctx.r7.u32, wwe2k14::entrance_music::t_pending, ours);
  if (d.stop_ours) StopOurs(name, ours);
  if (d.act == Act::Answer) {
    Answer(d, name, ctx.r7.u32);
    ctx.r3.u64 = 2;
    return;  // SKIP-ORIGINAL: the music command's post of a theme of ours is answered "not posted" (the emitter stays idle, as with the blanked name); our song plays instead
  }
  __imp__sub_82AA6300(ctx, base);
}

// The global post wrapper: r3 = engine, r4 = out playing id, r5 = event name, r6 = cookie, r7 = the end callback (0 = none);
// 0 = posted, 2 = not posted.
REX_HOOK_RAW(sub_82AA63A0) {
  using namespace wwe2k14::entrance_theme;
  char name[48];
  ReadName(base, ctx.r5.u32, name, sizeof(name));
  wwe2k14::timing_diag::MusicPost(name, 0, "global");  // S115 TIMINGDIAG (log only, --wwe2k14_timing_log)
  wwe2k14::victory_theme::OnGamePost(name, 0);  // (before the filter: it also keeps the music reverb posts)
  if (!Interesting(name)) return __imp__sub_82AA63A0(ctx, base);
  const Song ours = Ours();
  const PostDecision d = OnGlobalPost(uint32_t(ctx.lr), name, ctx.r7.u32, wwe2k14::entrance_music::t_pending, ours);
  if (d.stop_ours) StopOurs(name, ours);
  if (d.act == Act::Answer) {
    Answer(d, name, 0);
    ctx.r3.u64 = 2;
    return;  // SKIP-ORIGINAL: the music command's global post of a theme of ours (no G_MUS emitter) is answered "not posted"; our song plays instead
  }
  __imp__sub_82AA63A0(ctx, base);
}
