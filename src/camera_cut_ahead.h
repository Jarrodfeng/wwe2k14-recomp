// S112 CUTSTUTTER3 (docs\research\s112\CUTSTUTTER3.md): the camera's eye at the four EVEN motion frames around an odd camera time, read with the
// game's own translation sampler, for the camera cut hold (camera_cut_hold.h; the rule: camera_cut_hold_core.h HoldOdd).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
//
// Why: the scene cameras' odd keys are cubic midpoints of the even keys around them (t-3, t-1, t+1, t+3), so a cut between two evens reaches the
// odd frame BESIDE it too (1/16 of the cut: a 54-degree cut swings the still shot 3.4 degrees for one frame, before and after the cut). The eye
// test of CUTGLITCH sees only the odd frame between the two evens; seeing the cut one frame early needs the evens ahead.
// How: Camera01's motion step (the hook in camera_cut_hold.h) arms `t_ahead` with its eye channel player (Camera01 +1488; the eye is that player's
// node 0: sub_825B69E0 +398 reads the pose entry [Camera01 +1596] = [player +108]), then runs the original. Inside it the player samples node 0's
// translation through sub_823D91C8 / sub_823D9608 (hooked in motion_fix.h, which call SampleAhead first). At an odd frame SampleAhead samples the
// same track at the four evens with a private cursor copy and puts the position cache slot back (motion_fix.h Sample's own method), BEFORE the
// game's own call, which then runs untouched. Read only: nothing the game keeps is changed.
#pragma once

#include <rex/ppc/context.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "decode_probe.h"  // GuestPtr

namespace wwe2k14::camera_cut {

struct Ahead {
  uint32_t player = 0;  // armed: the eye channel player of the camera being stepped (0 = not armed)
  bool have = false;    // the four evens were read in this step
  float t = -1.0f;      // the frame they surround
  float ev[4][3] = {};  // the eye at t0 - 2, t0, t0 + 2, t0 + 4 (t0 = the even frame below t)
};
inline thread_local Ahead t_ahead;

inline uint32_t AheadU32(uint8_t* base, uint32_t a) {
  uint32_t be;
  std::memcpy(&be, decode_probe::GuestPtr(base, a), 4);
  return std::byteswap(be);
}
inline float AheadF32(uint8_t* base, uint32_t a) { return std::bit_cast<float>(AheadU32(base, a)); }

// Called first by the translation sampler hooks (sub_823D91C8 byte keys: kCheck88; sub_823D9608 16-bit keys). Arguments as motion_fix.h Sample:
// r3 = player, r4 = out vec4, r5 = key cursor, r6 = track, r7 = node, f1 = frame (above 65534 = the player's own frame).
template <void (*Original)(PPCContext&, uint8_t*), bool kCheck88>
inline void SampleAhead(PPCContext& ctx, uint8_t* base) {
  Ahead& a = t_ahead;
  if (a.player == 0 || a.have || ctx.r3.u32 != a.player || ctx.r7.u32 != 0) return;
  const uint32_t player = ctx.r3.u32, cursor = ctx.r5.u32, track = ctx.r6.u32;
  const double own = AheadF32(base, player + 56);
  double t = ctx.f1.f64;
  if (t > 65534.0) t = own;
  if (std::fabs(t - own) > 1.0e-3) return;  // only the sample at the player's own frame (a root node also samples frame - delta)
  if (!(t >= 0.0) || t > 65532.0) return;
  const double t0 = 2.0 * std::floor(t * 0.5);
  if (t == t0) return;                                    // an even frame: the console shows it
  if (kCheck88 && !AheadU32(base, player + 88)) return;   // no data: the byte sampler returns at once
  if (!(AheadF32(base, track + 8) >= 1.0e-7f)) {          // a constant track: the sampler writes [track +12..+20]; the eye cannot cut
    for (int k = 0; k < 4; ++k) {
      for (int i = 0; i < 3; ++i) a.ev[k][i] = AheadF32(base, track + 12 + 4 * i);
    }
    a.have = true;  // read (all four evens equal), so the census counts it and HoldOdd's window rule says no cut
    a.t = float(t);
    return;
  }
  const PPCContext entry = ctx;
  const uint32_t cache = AheadU32(base, player + 140);    // node 0's position cache slot
  uint8_t cache_saved[16], cursor_saved[4];
  std::memcpy(cache_saved, decode_probe::GuestPtr(base, cache), 16);
  std::memcpy(cursor_saved, decode_probe::GuestPtr(base, cursor), 4);
  // Scratch on the guest stack below the caller's frame (the sampler's own frame is built later, below r1): one vec4 and a cursor copy.
  const uint32_t scratch = (entry.r1.u32 - 128) & ~15u;
  for (int k = 0; k < 4; ++k) {
    std::memcpy(decode_probe::GuestPtr(base, scratch + 32), cursor_saved, 4);
    ctx = entry;
    ctx.r1.u64 = scratch;
    ctx.r4.u64 = scratch;
    ctx.r5.u64 = scratch + 32;
    ctx.f1.f64 = std::max(0.0, t0 - 2.0 + 2.0 * k);
    Original(ctx, base);
    std::memcpy(decode_probe::GuestPtr(base, cache), cache_saved, 16);
    for (int i = 0; i < 3; ++i) a.ev[k][i] = AheadF32(base, scratch + 4 * i);
  }
  ctx = entry;
  a.have = true;
  a.t = float(t);
}

}  // namespace wwe2k14::camera_cut
