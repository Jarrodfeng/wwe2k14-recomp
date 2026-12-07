// wwe2k14 - kernel export overrides: VdSwap, the end of every guest frame (S115 LONGPOLE: moved verbatim out of src/kernel_overrides.h, which declares it;
// the REX_HOOK line is in src/kernel_overrides.hooks.cpp). This unit includes only the features this body calls.
#include "kernel_overrides.h"
#include <rex/det.h>
#include "decode_probe.h"  // first: native_zlib.h (reached through the definers below) is written to follow its helpers
#include "bookmark.h"  // Session 29: the frame-time ring (bookmark::OnFrame)
#include "boot_skip.h"  // --wwe2k14_skip_boot_screens (Session 12, default off)
#include "d3d_noring.h"  // Session 87 stage 2 (2b): d3d_noring::AfterVdSwap
#include "discord_status.h"  // --wwe2k14_discord (Session 33 item 3, default off)
#include "entrance_music.h"  // --wwe2k14_entrance_music (Session 33 item 5, default off)
#include "flight_recorder.h"  // FlightOnSwap
#include "frame_hash.h"  // --wwe2k14_det_hash (Session 8 task 8b, default off)
#include "frame_split.h"  // S112 ENDFREEZE: frame_split::NowNs / t_waits / HookTimer
#include "frame_stats.h"  // S115 GUESTFRAME review: g_frame_stats.OnSwap (the one caller; kernel_overrides.h no longer includes it)
#include "guest_peek.h"  // --wwe2k14_peek (Session 8 task 7 menu/UI, default off)
#include "input_script.h"  // g_input_script.OnFrame and the per-frame hook slots (photo, touch, wm30, readback, pipeline wait, session)
#include "load_turbo.h"  // --wwe2k14_load_turbo / _boot / _menu (Session 12, default off)
#include "music_picker.h"  // lane 291: the USER PLAYLIST song picker closes when the game leaves its sequence
#include "perf_report.h"  // --wwe2k14_perf_report (Session 20 item 9, default off)
#include "audio_health.h"  // S115 C65STALL: the audio health line, the audio threads' priority (Android)
#include "replay.h"  // replay::g_replay (Session 16; S101 lane31: the hold after the swap)
#include "sampling_profiler.h"  // ProfilerOnSwap
#include "step_rate.h"  // --wwe2k14_step_hz (Session 19 item 10, default off)
#include "ultrawide.h"  // --wwe2k14_aspect (Session 33 item 6, default off)
#include "user_playlist.h"  // lane 282: USER PLAYLIST plays the mods folder's songs
#include "vdswap_hook.h"  // S115 S3h: g_vdswap_hook
#include "victory_theme.h"  // S112 VICTORYMGR: a manager theme of ours
#include "d3d_textures.h"  // defines wwe2k14::d3d_tex::OnDraw (declared only in d3d_layer.h)
#include "music_preview.h"  // defines wwe2k14::entrance_music::OnPreviewFrame (declared only in entrance_music.h)
#include "owner_timing.h"  // defines wwe2k14::owner_timing::Flip (declared only in d3d_noring.h)

namespace wwe2k14 {

// --- Frame timing: VdSwap marks the end of every guest frame (frame_stats.h) ---

// g_vdswap_hook (the freeze cam's and the installs' slot) is src/vdswap_hook.h's (S115 S3h).

void VdSwapOverride(mapped_void buffer_ptr, mapped_void fetch_ptr, mapped_void unk2, mapped_void unk3,
                           mapped_void unk4, mapped_u32 frontbuffer_ptr, mapped_u32 texture_format_ptr,
                           mapped_u32 color_space_ptr, mapped_u32 width, mapped_u32 height) {
  const uint64_t hook_t0 = frame_split::NowNs();   // S112 ENDFREEZE: this hook's wall time before OnSwap (the det barrier below; off in a player build)
  // Session 15 (determinism): with det_frames (SDK patch 0010), every frame ends at a barrier: the other guest
  // threads and the command processor settle first, so the frame's state (and the per-frame hashes below) does not
  // depend on host timing.
  if (rex::det::SerialEnabled() && rex::det::SerialIsGuestThread()) {
    // det_serial: at least one vblank per frame (none if one already came since the previous frame).
    static uint64_t last_frame_vblank = 0;
    const uint64_t target = last_frame_vblank + 1;
    if (rex::det::Vblanks() < target) rex::det::SerialBlock(nullptr, target);
    last_frame_vblank = rex::det::Vblanks();
  } else if (rex::det::Enabled()) {
    rex::det::FrameBarrier();
  }
  frame_split::t_waits.hooks += frame_split::NowNs() - hook_t0;
  g_frame_stats.OnSwap();
  frame_split::HookTimer hook_time;   // S112 ENDFREEZE: the rest of this hook (VdSwap_entry included) is the NEXT frame's: OnSwap has just taken this one
  FlightOnSwap(g_guest_frame);  // no-op unless --wwe2k14_flight_recorder (its forced-hang/crash tests run here)
  rex::perf::timeline::Record("vdswap", uint32_t(g_guest_frame.load()));
  g_input_script.OnFrame(g_guest_frame);
  bookmark::OnFrame(g_guest_frame);  // Session 29: frame-time ring for the bookmark key and the live !status fps
  replay::g_replay.OnFrame(g_guest_frame);  // no-op unless --wwe2k14_replay_* (Session 16)
  if (g_vdswap_hook) g_vdswap_hook(g_guest_frame);  // --wwe2k14_cinecam_freeze (Session 16)
  GuestPeekOnFrame(g_guest_frame);  // no-op unless --wwe2k14_peek
  g_load_turbo.OnFrame(g_guest_frame);  // no-op unless --wwe2k14_load_turbo*
  BootSkipOnFrame(g_guest_frame);       // no-op unless --wwe2k14_skip_boot_screens
  FrameHashOnFrame(g_guest_frame);  // no-op unless --wwe2k14_det_hash
  step_rate::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // --wwe2k14_step_hz
  discord::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // no-op unless --wwe2k14_discord
  if (g_photo_frame_hook) g_photo_frame_hook(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // --wwe2k14_photo_mode
  if (g_touch_frame_hook) g_touch_frame_hook(g_guest_frame);  // S114 PADVIS (Android): menus / match / pause for the menu touch
  if (g_wm30_frame_hook) g_wm30_frame_hook(g_guest_frame);  // --wwe2k14_wm30 (Session 34)
  if (g_readback_frame_hook) g_readback_frame_hook(g_guest_frame);  // --wwe2k14_readback_sequences (Session 57)
  if (g_pipeline_wait_frame_hook) g_pipeline_wait_frame_hook(g_guest_frame);  // --wwe2k14_load_pipeline_wait (S57)
  if (g_session_frame_hook) g_session_frame_hook(g_guest_frame);  // --wwe2k14_session_log (Session 58)
  entrance_music::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless a custom theme plays
  user_playlist::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless the user playlist plays
  music_picker::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // lane 291: closes the picker when the game leaves its sequence
  victory_theme::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0));  // no-op unless a manager theme of ours plays (S112 VICTORYMGR)
  ultrawide::OnFrame(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), g_guest_frame);  // no-op at 16:9
  perf_report::OnFrame();  // no-op unless --wwe2k14_perf_report (after step_rate: its scene flags)
  audio_health::OnSwap();  // S115 C65STALL: the 10 s audio line (silence inserted, picture drift); Android: the audio threads at audio priority
  ProfilerOnSwap();
  const uint64_t vdswap_t0 = frame_split::NowNs();   // S115 C65STALL: VdSwap_entry's share of the hooks' time, named in the slow-frame line
  rex::kernel::xboxkrnl::VdSwap_entry(buffer_ptr, fetch_ptr, unk2, unk3, unk4, frontbuffer_ptr,
                                      texture_format_ptr, color_space_ptr, width, height);
  frame_split::t_waits.hooks_vdswap += frame_split::NowNs() - vdswap_t0;
  // Session 87 stage 2 (2b): the swap's words VdSwap_entry just formed, queued for the no-ring consumer (no-op unless attached).
  wwe2k14::d3d_noring::AfterVdSwap(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(0), buffer_ptr.guest_address());
  replay::g_replay.HoldPoint(g_guest_frame);  // S101 lane31: --wwe2k14_replay_hold, after frame F is hashed and presented
}

}  // namespace wwe2k14
