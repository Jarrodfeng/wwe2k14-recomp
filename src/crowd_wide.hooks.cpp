// crowd_wide.hooks.cpp: the strong definitions of crowd_wide.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of crowd_wide.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "crowd_wide.h"

//@ hook_units: mark replaces=1 wrap=0 lines=43
// sub_8250E110 at 0x8250E1D0 (the line after `bl 0x822505b8` returned): r1 = the frame; the camera's matrices multiplied in place at r1 + 112
// (four rows of 16 bytes, a row vector times it), f29 = m00 K and f28 = m11 K (the member radius scales, loaded from the unmultiplied matrix at
// 0x8250E1B8-0x8250E1C8). Scales output x by 1/k and y by 1/t in both. Listing: docs\renderer\CROWD_WIDE.md section 2.
void wwe2k14_crowd_wide_member(PPCRegister& r1, PPCRegister& f28, PPCRegister& f29) {
  using namespace wwe2k14::crowd_wide;
  const Scale s = Current();
  if (!s.On()) return;
  float r28 = float(f28.f64), r29 = float(f29.f64);
  ApplyMember(GuestPtr(r1.u32), s, r28, r29);
  f28.f64 = double(r28);
  f29.f64 = double(r29);
  g_member_applied.fetch_add(1, std::memory_order_relaxed);
}

// sub_8250DC10 at 0x8250DC94 (the line after `bl 0x82296630` returned): r1 + 160 = the product (rows of 16 bytes), r1 + 96 = the unmultiplied
// camera matrix whose m00 the radius uses (lfs f24,96(r1) at 0x8250DCA4, after this point). The section test is x only.
void wwe2k14_crowd_wide_section(PPCRegister& r1) {
  using namespace wwe2k14::crowd_wide;
  const Scale s = Current();
  if (s.x == 1.0f) return;
  ApplySection(GuestPtr(r1.u32), s);
  g_section_applied.fetch_add(1, std::memory_order_relaxed);
}

// sub_8250E7E0 at 0x8250E858 (the seated floor people's screen test, run every draw): r1 + 96 = the copy of camera +176, not yet multiplied by the
// view. Its member box is +-0.9 (not 1); the radius ([[member + 152] + 20] + the game's term) times m00 K follows the scaled copy.
void wwe2k14_crowd_wide_floor(PPCRegister& r1) {
  using namespace wwe2k14::crowd_wide;
  const Scale s = Current();
  if (!s.On()) return;
  ApplyFloor(GuestPtr(r1.u32), s);
  g_floor_applied.fetch_add(1, std::memory_order_relaxed);
}

// Lane 234: sub_82769B98 (the stage visibility frustum, called every update from sub_826989D8 on the object at 0x837689DC + 16) at 0x82769D10: r31 = the frustum
// (8 corners of 16 bytes at its start, camera space, before the loop that carries them to world space and builds the planes). Corner x x k, y x t.
void wwe2k14_crowd_wide_stage(PPCRegister& r31) {
  using namespace wwe2k14::crowd_wide;
  const Scale s = Current();
  if (!s.On()) return;
  ApplyStageFrustum(GuestPtr(r31.u32), s);
  g_stage_applied.fetch_add(1, std::memory_order_relaxed);
}
