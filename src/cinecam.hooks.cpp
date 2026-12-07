// cinecam.hooks.cpp: the strong definitions of cinecam.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of cinecam.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "cinecam.h"

//@ hook_units: mark replaces=1 wrap=0 lines=73
REX_EXTERN(__imp__sub_8257D8E8);
// Game camera per-frame update (see the header): test stage 0. S111 RAMPCAM: the ramp camera's side hold runs first.
REX_HOOK_RAW(sub_8257D8E8) {
  using namespace wwe2k14::cinecam;
  const uint32_t cam = ctx.r3.u32;
  wwe2k14::ramp_camera::BeforeUpdate(ctx, base, cam);
  __imp__sub_8257D8E8(ctx, base);
  if (!cam) return;
  if (REXCVAR_GET(wwe2k14_cinecam_test_camwrite)) {
    float m[16];
    float fov = 0;
    bool ours = false;
    {
      FreeCam& f = F();
      std::lock_guard lock(f.mutex);
      if (f.active && f.seeded && f.have_last) {
        std::memcpy(m, f.last_m, sizeof(m));
        fov = f.last_fov;
        ours = true;
      }
    }
    if (ours) {
      const uint32_t scratch = (ctx.r1.u32 - 1024) & ~15u;
      for (int i = 0; i < 16; ++i) StoreGuestF32(base, scratch + 4 * i, m[i]);
      const PPCContext saved = ctx;
      ctx.r3.u64 = cam + 16;
      ctx.r4.u64 = scratch;
      sub_82280108(ctx, base);
      ctx = saved;
      StoreGuestF32(base, cam + 144, fov);
      return;
    }
  }
  if (REXCVAR_GET(wwe2k14_cinecam_test_stage) != 0) return;
  ApplyTest(ctx, base, cam + 16, "game camera");
}

REX_EXTERN(__imp__sub_827F14C0);
// The depth of field converter (see the header): with the free camera on and depth of field "on", its result is
// replaced with the panel's focus, offsets and strength.
REX_HOOK_RAW(sub_827F14C0) {
  using namespace wwe2k14::cinecam;
  const uint32_t view = ctx.r4.u32;
  __imp__sub_827F14C0(ctx, base);
  wwe2k14::matte::g_last_dof_view.store(view, std::memory_order_relaxed);  // Session 16: near / far for mattes
  FreeCam& f = F();
  std::lock_guard lock(f.mutex);
  if (!f.active || f.dof_mode != 2 || !view) return;
  const uint32_t st = LoadGuestU32(base, kPostEffectSettingsPtr);
  if (!st) return;
  const float zn = LoadGuestF32(base, view + 500), zf = LoadGuestF32(base, view + 504);
  if (!(zn > 0) || !(zf > zn)) return;
  auto z = [&](float d) {
    d = std::clamp(d, zn, zf);
    return zf / (zf - zn) - zn * zf / ((zf - zn) * d);
  };
  // The game's focus: invert its +24 = z(F - S84) (exact unless clamped at the near plane).
  const float z24 = LoadGuestF32(base, st + 24);
  const float d24 = zn * zf / (zf - z24 * (zf - zn));
  f.dof_auto_focus = d24 + LoadGuestF32(base, st + 84);
  const float focus = f.dof_manual ? f.dof_focus : f.dof_auto_focus;
  const float a = f.dof_dist[0], b = f.dof_dist[1], c = f.dof_dist[2], d = f.dof_dist[3];
  for (int i = 0; i < 4; ++i) StoreGuestF32(base, st + 84 + 4 * i, f.dof_dist[i]);
  StoreGuestF32(base, st + 8, z(focus - a));
  StoreGuestF32(base, st + 12, z(focus - c));
  StoreGuestF32(base, st + 16, z(focus + d));
  StoreGuestF32(base, st + 24, z(focus - a));
  StoreGuestF32(base, st + 28, z(focus + b));
  StoreGuestF32(base, st + 172, f.dof_strength);
  const uint32_t one = std::byteswap(uint32_t(1));
  std::memcpy(base + st + 168, &one, 4);
}


//@ hook_units: after=cec69d9bb2f2#1 replaces=0 wrap=0 lines=39
REX_HOOK_RAW(sub_82C2BBE8) {
  using namespace wwe2k14::cinecam;
  if (REXCVAR_GET(wwe2k14_cinecam_dof_log)) {
    static std::chrono::steady_clock::time_point last;
    const auto now = std::chrono::steady_clock::now();
    if (now - last > std::chrono::seconds(1)) {
      last = now;
      const uint32_t st = LoadGuestU32(base, kPostEffectSettingsPtr);
      if (st) {
        REXLOG_INFO("[wwe2k14][cinecam] dof chain reads: +4 {} +176 {} +180 {} +560 {} +168 {} | +84 {:.0f} +88 {:.0f} "
                    "+92 {:.0f} +96 {:.0f} +172 {:.5f} +784 {} +840 {} | effect +16 {}",
                    LoadGuestU32(base, st + 4), LoadGuestU32(base, st + 176), LoadGuestU32(base, st + 180),
                    LoadGuestU32(base, st + 560), LoadGuestU32(base, st + 168), LoadGuestF32(base, st + 84),
                    LoadGuestF32(base, st + 88), LoadGuestF32(base, st + 92), LoadGuestF32(base, st + 96),
                    LoadGuestF32(base, st + 172), LoadGuestU32(base, st + 784), LoadGuestU32(base, st + 840),
                    LoadGuestU32(base, ctx.r3.u32 + 16));
      }
    }
  }
  // The free camera's depth of field (see the header): written here, right before the chain reads them, because the
  // game rewrites the distances every frame while the hard cam (key 0) is shown (run 966). With full arena on, the
  // hard cam's key reads 0 for this call (the blur follows the key too: none with key 10, runs 962-965).
  FreeCam& f = F();
  uint32_t key_cam = 0;
  {
    std::lock_guard lock(f.mutex);
    const uint32_t st = LoadGuestU32(base, kPostEffectSettingsPtr);
    if (f.active && st && f.dof_mode != 0) {
      const uint32_t on = std::byteswap(uint32_t(f.dof_mode == 2 ? 1 : 0));
      std::memcpy(base + st + 168, &on, 4);
      if (f.dof_mode == 2) StoreGuestF32(base, st + 172, f.dof_strength);
    }
    if (f.active && f.key_camera && LoadGuestU32(base, f.key_camera + 300) == 10) key_cam = f.key_camera;
  }
  const uint32_t zero = 0, ten = std::byteswap(uint32_t(10));
  if (key_cam) std::memcpy(base + key_cam + 300, &zero, 4);
  __imp__sub_82C2BBE8(ctx, base);
  if (key_cam) std::memcpy(base + key_cam + 300, &ten, 4);
}

//@ hook_units: after=a90ed225234a#2 replaces=0 wrap=0 lines=97
// The scene manager's hand-off of the composed view to the renderer (see the header): the free camera, else test
// stage 1.
REX_HOOK_RAW(sub_823C79A8) {
  using namespace wwe2k14::cinecam;
  const uint32_t mgr = ctx.r3.u32;
  if (!g_freeze_calling && mgr && mgr == LoadGuestU32(base, kSceneManagerPtr)) {
    g_last_handoff.store(wwe2k14::g_guest_frame.load(std::memory_order_relaxed), std::memory_order_relaxed);
    if (REXCVAR_GET(wwe2k14_cinecam_freeze)) {  // Session 16: keep the game's view for the freeze cam's hand-back
      const uint32_t views = LoadGuestU32(base, mgr + 24), index = LoadGuestU32(base, mgr + 32);
      if (views && int32_t(index) >= 0 && int32_t(index) < int32_t(LoadGuestU32(base, mgr + 28))) {
        std::memcpy(g_game_slot, base + views + index * 272, 272);
        std::memcpy(g_game_1488, base + mgr + 1488, 64);
        std::memcpy(g_game_1552, base + mgr + 1552, 4);
        g_game_slot_valid = true;
      }
    }
  }
  bool free_cam;
  {
    std::lock_guard lock(F().mutex);
    if (PathActive() && mgr && F().installed && mgr == LoadGuestU32(base, kSceneManagerPtr)) {
      PathTick(base, F());  // S2: anchor, step log, replay turns the free camera on
    }
    free_cam = F().active;
  }
  const bool test = REXCVAR_GET(wwe2k14_cinecam_test_stage) == 1 || REXCVAR_GET(wwe2k14_cinecam_dump_view) != 0;
  if (mgr && F().installed && mgr == LoadGuestU32(base, kSceneManagerPtr)) UpdateFullArena(base, mgr);
  if ((free_cam || test) && mgr) {
    if (mgr != LoadGuestU32(base, kSceneManagerPtr)) {
      if (g_other_managers_logged.fetch_add(1) < 3) {
        REXLOG_INFO("[wwe2k14][cinecam] hand-off for another manager {:08X} (main {:08X}); not overridden", mgr,
                    LoadGuestU32(base, kSceneManagerPtr));
      }
    } else {
      const uint32_t views = LoadGuestU32(base, mgr + 24);
      const uint32_t index = LoadGuestU32(base, mgr + 32);
      if (views && int32_t(index) >= 0 && int32_t(index) < int32_t(LoadGuestU32(base, mgr + 28))) {
        const uint32_t vb = views + index * 272;
        if (const int32_t setting = REXCVAR_GET(wwe2k14_cinecam_dump_view); setting > 0 || setting < -1) {
          // N > 0: dump this hand-off as N, then the next one as N + 10 (the render views are double-buffered, so a
          // pair covers both frame parities); the setting holds -(N + 10) in between.
          const int32_t label = setting > 0 ? setting : -setting;
          rex::cvar::SetFlagByName("wwe2k14_cinecam_dump_view", setting > 0 ? std::to_string(-(setting + 10)) : "0");
          const uint32_t shown = LoadGuestU32(base, mgr + 1392);
          REXLOG_INFO("[wwe2k14][cinecam] view dump {}: slot {:08X} (index {}), manager {:08X}, shown camera {:08X} "
                      "vtable {:08X}",
                      label, vb, index, mgr, shown, shown ? LoadGuestU32(base, shown) : 0);
          DumpBytes(base, vb, 272, label, "slot");
          DumpBytes(base, mgr, 4096, label, "mgr");
          DumpBytes(base, shown, 4096, label, "cam");
          DumpBytes(base, 0x83500000, 0x00560000, label, "data");  // globals (image end 0x83A60000, run log)
          DumpBytes(base, LoadGuestU32(base, kPostEffectSettingsPtr), 1024, label, "post");  // post-effect settings
          // The director (key 10 in the table at [mgr+1380]: 8-byte entries, key at +0, camera at +4).
          const uint32_t table = LoadGuestU32(base, mgr + 1380), count = LoadGuestU32(base, mgr + 1384);
          for (uint32_t i = 0; table && i < count && i < 256; ++i) {
            if (LoadGuestU32(base, table + i * 8) == 10) DumpBytes(base, LoadGuestU32(base, table + i * 8 + 4), 8192, label, "dir");
          }
          for (uint32_t off = 0; off < 272; off += 16) {
            REXLOG_INFO("[wwe2k14][cinecam] view dump {} +{:3}: {:08X} {:08X} {:08X} {:08X} | {:.4g} {:.4g} {:.4g} {:.4g}",
                        label, off, LoadGuestU32(base, vb + off), LoadGuestU32(base, vb + off + 4),
                        LoadGuestU32(base, vb + off + 8), LoadGuestU32(base, vb + off + 12),
                        LoadGuestF32(base, vb + off), LoadGuestF32(base, vb + off + 4),
                        LoadGuestF32(base, vb + off + 8), LoadGuestF32(base, vb + off + 12));
          }
        }
        if (free_cam) {
          ApplyFreeCam(ctx, base, mgr, vb);
          ApplyTestPoke(base, LoadGuestU32(base, mgr + 1392));
        } else if (ApplyTest(ctx, base, vb, "hand-off")) {
          // Keep the composer's copies (0x823C88E4..0x823C890C) in step: matrix -> +1488, FOV -> +1552.
          std::memcpy(base + mgr + 1488, base + vb, 64);
          std::memcpy(base + mgr + 1552, base + vb + 128, 4);
        }
      }
    }
  }
  // Session 95: the exact freeze (the diagnostic run) holds the view of its first frozen hand-off.
  if (mgr && !free_cam && mgr == LoadGuestU32(base, kSceneManagerPtr)) {
    const uint32_t views = LoadGuestU32(base, mgr + 24), index = LoadGuestU32(base, mgr + 32);
    if (views && int32_t(index) >= 0 && int32_t(index) < int32_t(LoadGuestU32(base, mgr + 28)))
      wwe2k14::freeze::HoldView(base, mgr, views + index * 272);
  }
  // Session 18 (DLAA): the composed view (after the free camera) for the motion vectors. Session 24: sent after the
  // hand-off, which fills the render view (mgr+48 + 656 * [mgr+1360]) with this camera's near / far (+500 / +504).
  wwe2k14::dlaa::HandoffView dlaa_view;
  const bool dlaa_mgr = wwe2k14::dlaa::g_on && mgr && mgr == LoadGuestU32(base, kSceneManagerPtr);
  if (dlaa_mgr) {
    const uint32_t views = LoadGuestU32(base, mgr + 24), index = LoadGuestU32(base, mgr + 32);
    if (views && int32_t(index) >= 0 && int32_t(index) < int32_t(LoadGuestU32(base, mgr + 28)))
      dlaa_view = wwe2k14::dlaa::ReadHandoffView(base, views + index * 272);  // before the hand-off (Session 18)
  }
  __imp__sub_823C79A8(ctx, base);
  if (dlaa_view.valid) {
    const uint32_t rv = mgr + 48 + 656 * (LoadGuestU32(base, mgr + 1360) & 1);
    wwe2k14::dlaa::OnHandoff(dlaa_view, LoadGuestF32(base, rv + 500), LoadGuestF32(base, rv + 504));
  }
}
