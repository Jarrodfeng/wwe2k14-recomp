// user_playlist.hooks.cpp: the strong definitions of user_playlist.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of user_playlist.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "user_playlist.h"
#include "music_preview.h"  // hook_units: defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)

//@ hook_units: mark replaces=1 wrap=0 lines=168
// The Create-an-Entrance screen's menu build (lane 309): r3 = the screen object S, whose +84 is the edited character (CurrentKey).
REX_EXTERN(__imp__sub_83355A30);
REX_HOOK_RAW(sub_83355A30) {
  wwe2k14::user_playlist::g_cae_screen.store(ctx.r3.u32);
  __imp__sub_83355A30(ctx, base);
}

// S101 2026-11-13 (Jarrod, phone, log 061: after the USER PLAYLIST pick the editor preview stayed silent; SetSong(9998) logged, no
// "play asked"). Listings read (0 runs): before Play both the editor's sub-player tick (sub_8334B4B0 0x8334B508) and the entrance's
// music manager (sub_82ACDAC8 0x82ACDBFC) call sub_82AF6730(xmp, name), which calls sub_82AF6538(name, xmp+32): it ENUMERATES the
// Xbox playlists (sub_82E1A458, 25 at a time) and compares their names. No Xbox playlists exist here, so it returns 0, sub_82AF6730
// returns 1, the editor's tick goes back to idle and the entrance marks its 9998 track failed (state 8): Play is never asked.
// (This corrects "the game never enumerates" above: sub_82E1A458 was not in that list.) While our library serves USER PLAYLIST,
// the lookup says "found" (1) without enumerating; sub_82AF6730 then sets xmp+860 = 1 and returns 0, and the game goes on to
// Play (vtable 8 -> sub_82AF6800 -> sub_82E1A138, the hook below picks the song). sub_82AF6538 has one caller, sub_82AF6730.
REX_EXTERN(__imp__sub_82AF6538);
// SKIP-ORIGINAL: while our library serves USER PLAYLIST the playlist lookup answers "found" without enumerating (the comment above); otherwise the original runs
REX_HOOK_RAW(sub_82AF6538) {
  if (wwe2k14::user_playlist::g_jukebox_note) wwe2k14::user_playlist::g_jukebox_note(base, ctx.r3.u32);  // S112 JUKEPLAY: our name?
  if (!wwe2k14::user_playlist::Enabled()) return __imp__sub_82AF6538(ctx, base);
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 8) REXLOG_INFO("[wwe2k14][user_playlist] playlist lookup answered 'found' (our library serves USER PLAYLIST)");
  ctx.r3.u64 = 1;
}

// XMPPlay (0x7003B): r3 = the 820-byte playlist block (zero-filled by the game), r4 = overlapped or 0. 0 = ok.
// SKIP-ORIGINAL: while our library serves USER PLAYLIST, Play starts our song and answers 0 (the comment above); the original runs when nothing is playable or the library cannot be read
REX_HOOK_RAW(sub_82E1A138) {
  using namespace wwe2k14::user_playlist;
  if (!Enabled()) return __imp__sub_82E1A138(ctx, base);
  const uint32_t ovl = ctx.r4.u32;
  if (g_jukebox_take) {  // S112 JUKEPLAY: the menus' jukebox (or its CUSTOM MUSIC preview) asked for one of the custom tracks
    std::filesystem::path f;
    int jukebox = 0;
    try {
      jukebox = g_jukebox_take(&f);
    } catch (...) {
      jukebox = 1, f.clear();
    }
    if (jukebox != 0) {
      if (!f.empty() && wwe2k14::entrance_music::g_playing_id.load() >= 0) wwe2k14::entrance_music::Stop();
      if (f.empty() || TheMachine().PlayFile(f) != 0) {
        REXLOG_INFO("[wwe2k14][user_playlist] jukebox: no custom track could be played: the SDK answers");
        g_jukebox_play = false;
        return __imp__sub_82E1A138(ctx, base);
      }
      g_play_seq = ReadSeq(base);
      g_jukebox_play = true;
      REXLOG_INFO("[wwe2k14][user_playlist] jukebox plays {} (seq {})", U8(f.filename()), g_play_seq.load());
      CompleteOverlapped(base, ovl);
      ctx.r3.u64 = 0;
      return;
    }
  }
  g_jukebox_play = false;
  size_t first = size_t(-1);
  try {
    if (Rescan() != 0) {  // the machine's list = what Rescan chose; the sidecar sits in the library folder
      const std::string key = CurrentKey(base);
      first = ChooseSong(ParseChoices(ReadChoices()), key, TheMachine().Songs());
      // Lane 309: which wrestler's line decided (the next hands-on run reads it: editor preview = the edited character, entrance = '' until
      // the entrance side can name its wrestler).
      REXLOG_INFO("[wwe2k14][user_playlist] play asked: key '{}' -> song {} (seq {})", key,
                  first != size_t(-1) ? U8(TheMachine().Songs()[first].filename()) : std::string("none"), ReadSeq(base));
    }
  } catch (...) {  // never an exception out of a guest hook: the game's own behaviour (the SDK answers)
    REXLOG_WARN("[wwe2k14][user_playlist] could not read the library: the SDK answers");
    return __imp__sub_82E1A138(ctx, base);
  }
  // Two songs at once (review S3): a custom theme of the previous wrestler is never stopped by a 9998 track.
  if (first != size_t(-1) && wwe2k14::entrance_music::g_playing_id.load() >= 0) wwe2k14::entrance_music::Stop();
  if (first == size_t(-1) || TheMachine().Play(first, true) != 0) {
    REXLOG_INFO("[wwe2k14][user_playlist] play asked, no playable song in the mods folder: the SDK answers");
    return __imp__sub_82E1A138(ctx, base);
  }
  g_play_seq = ReadSeq(base);  // OnFrame stops when this sequence is left (the editor's 25 or the entrance's 9)
  CompleteOverlapped(base, ovl);
  ctx.r3.u64 = 0;
}

// XMPGetStatus (0x70009): r3 = client, r4 = out (u32 BE).
// SKIP-ORIGINAL: while our player is not idle XMPGetStatus answers its state (r3 = 0); otherwise the original runs
REX_HOOK_RAW(sub_82E1A6F0) {
  using namespace wwe2k14::user_playlist;
  const uint32_t out = ctx.r4.u32;
  if (g_machine && g_machine->state() != State::Idle && out >= 0x1000 && !(out & 3) &&
      wwe2k14::GuestWordReadableFast(out)) {
    PutBe32(rex::memory::GuestPtr(base, out), uint32_t(g_machine->state()));
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82E1A6F0(ctx, base);
}

// XMPStop (0x70004): r3 = client, r5 = overlapped or 0 (sub_82E1A2C0(ovl) tail-calls here with r3 = 2, r4 = 0, r5 = ovl).
// S101 2026-11-13 (hands-on run 7220: leaving Create-an-Entrance after a USER PLAYLIST preview hung on the loading screen). Since
// the playlist lookup answers "found", the game's Play succeeds and sets xmp+860; on leaving, the editor's sub-player stops it
// (sub_82AF67B8 -> Stop sub_82AF6DF8 -> sub_82E1A2C0 with the overlapped at xmp+4, xmp+852 = 1) and waits until
// sub_82AF6C70 sees that overlapped done. The SDK never played anything (our Play hook answers it), so its stop was never seen to
// complete [cause read from the listings + the log going silent after 20:44:21; the fix is checked by the next hands-on run].
// While our library serves USER PLAYLIST the stop is ours, like Play: stop our player, complete the overlapped, answer 0.
// SKIP-ORIGINAL: while our library serves USER PLAYLIST the stop is ours: stop our player, complete the overlapped, answer 0 (the comment above); the original runs only with the library off
REX_HOOK_RAW(sub_82E1A220) {
  using namespace wwe2k14::user_playlist;
  if (!Enabled()) {
    __imp__sub_82E1A220(ctx, base);
    if (g_machine) g_machine->Stop();
    return;
  }
  if (g_machine) g_machine->Stop();
  CompleteOverlapped(base, ctx.r5.u32);
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 8) REXLOG_INFO("[wwe2k14][user_playlist] stop answered by us (overlapped {:08X})", ctx.r5.u32);
  ctx.r3.u64 = 0;
}
// XMPPause (0x70005) / XMPContinue (0x70003): r3 = overlapped or 0. S112 MODVICTORY: the SDK's XMPPause / XMPContinue always broadcast the
// XMP "state changed" notification, which the sound engine's XMP listener never takes off (see sub_82E1A970 below), so while our library
// serves USER PLAYLIST they are ours only: our player pauses / continues, the overlapped is completed by us, 0 is answered.
REX_HOOK_RAW(sub_82E1A208) {
  using namespace wwe2k14::user_playlist;
  if (Enabled()) {  // SKIP-ORIGINAL: while our library serves USER PLAYLIST the pause is ours (the SDK's would broadcast a notification the sound engine never drains)
    if (g_machine) g_machine->Pause();
    CompleteOverlapped(base, ctx.r3.u32);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82E1A208(ctx, base);
  if (g_machine) g_machine->Pause();
}
REX_HOOK_RAW(sub_82E1A1F0) {
  using namespace wwe2k14::user_playlist;
  if (Enabled()) {  // SKIP-ORIGINAL: while our library serves USER PLAYLIST the continue is ours (the SDK's would broadcast a notification the sound engine never drains)
    if (g_machine) g_machine->Continue();
    CompleteOverlapped(base, ctx.r3.u32);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82E1A1F0(ctx, base);
  if (g_machine) g_machine->Continue();
}

// XMPSetPlaybackBehavior (0x70008) through sub_82E1A970, whose one caller is the XMP player's Play (sub_82AF6800) in its synchronous form:
// the music manager's player (built with r4 = 1, so +856 = 0), right after Play answered 0. S112 MODVICTORY (a player's report: after a
// match won by a wrestler whose music is USER PLAYLIST the victory never loaded; the AK::EventManager thread at 98 %): the SDK answers
// 0x70008 by broadcasting the XMP notification "playback behaviour changed". The sound engine's thread (sub_82EF8350) waits on an XMP
// listener (mask XNOTIFY_XMP) as the FIRST of its three handles and takes only "playback controller changed" off it (sub_82EF8238); the
// SDK's listener keeps the other notification queued with its event set, so the wait answers that handle at once for ever and the engine's
// work (sub_82EBEE00) never runs again. While our library serves USER PLAYLIST the SDK plays nothing, so it is not asked: answered 0 here.
REX_EXTERN(__imp__sub_82E1A970);
// SKIP-ORIGINAL: while our library serves USER PLAYLIST the playback behaviour is answered by us (0, no SDK notification: the comment above); otherwise the original runs
REX_HOOK_RAW(sub_82E1A970) {
  if (!wwe2k14::user_playlist::Enabled()) return __imp__sub_82E1A970(ctx, base);
  static std::atomic<int> n{0};
  if (n.fetch_add(1) < 8) REXLOG_INFO("[wwe2k14][user_playlist] playback behaviour answered by us (no SDK notification)");
  ctx.r3.u64 = 0;
}
// XMPSetVolume (0x7000C): r3 = client, f1 = the volume (the game's music volume times its constant).
REX_HOOK_RAW(sub_82E1A7C0) {
  const float v = float(ctx.f1.f64);
  {  // S101: the loudness check reads the volume the game asks for (its music option x the constant sub_82ACD288 stores at 0x83628CC0)
    static std::atomic<int> n{0};
    if (n.fetch_add(1) < 12) REXLOG_INFO("[wwe2k14][user_playlist] the game sets the user-music volume {:.4f}", v);
  }
  wwe2k14::user_playlist::g_volume = v;  // kept even before the machine exists (review S2)
  if (wwe2k14::music_app::Active()) wwe2k14::music_app::SetGameVolume(v);  // lane 288: one volume rule for entrance, preview and playlist
  __imp__sub_82E1A7C0(ctx, base);
  if (wwe2k14::user_playlist::g_machine) wwe2k14::user_playlist::g_machine->SetVolume(v);
}
