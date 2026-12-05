// S112 LMPAGE (docs\research\s112\LMPAGE.md): the entrance page kept across frames (assets::stage_pools::ComposeDelta, stage_page_delta.h) gives the SAME bytes as composing the whole
// page every frame, and its dirty boxes cover every texel that changed. Compile only, no game, no renderer:
//   pwsh -NoProfile -File tools\scene\build_lmpage_delta_unit.ps1 ; out\tools\lmpage_delta_unit.exe     (exit 1 on a failure)
// Checks, on a 512x512 page with random base bytes, a random 64x64 pool sprite and 400 frames of random pools (moving, re-tinted, overlapping, off the page edge, the count changing,
// none, the follow-spot disk, the same key again):
//   1. ComposeFrom (now AddPool per pool) equals the whole-page loop it replaced (RefCompose below, the old body kept here as the reference);
//   2. after every ComposeDelta the kept page equals RefCompose of that frame's pools, byte for byte;
//   3. the dirty boxes lie inside the page and do not overlap, and every texel that differs from the previous frame's page lies in one of them;
//   4. a page with no pool sprite (sw 0) draws only the disk; the same key again leaves no dirty box;
//   5. teeth: dirty boxes made from the NEW pools only (the old boxes left out) miss changed texels on this data (the old boxes are needed).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "../../src/assets/stage_page_delta.h"

namespace sp = assets::stage_pools;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

// The whole-page compose as it stood before LMPAGE (stage_pools.h ComposeFrom, S103 L2), kept as the reference.
static void RefCompose(const sp::Cache& c, const std::vector<sp::Pool>& pools, std::vector<uint8_t>& out) {
  out = c.base;
  if (!c.ok) return;
  for (const sp::Pool& p : pools) {
    if (!p.disk && c.sw <= 0) continue;
    const float u0 = ((p.x - p.half) * c.lm_xy[0] * 0.5f + 0.5f) * c.w, u1 = ((p.x + p.half) * c.lm_xy[0] * 0.5f + 0.5f) * c.w;
    const float v0 = ((p.z - p.half) * c.lm_xy[1] * 0.5f + 0.5f) * c.h, v1 = ((p.z + p.half) * c.lm_xy[1] * 0.5f + 0.5f) * c.h;
    if (!(u1 > u0) || !(v1 > v0)) continue;
    const int x0 = std::max(0, int(std::floor(u0))), x1 = std::min(c.w - 1, int(std::ceil(u1))), y0 = std::max(0, int(std::floor(v0))), y1 = std::min(c.h - 1, int(std::ceil(v1)));
    for (int y = y0; y <= y1; ++y)
      for (int x = x0; x <= x1; ++x) {
        const float su = (x + 0.5f - u0) / (u1 - u0), sv = (y + 0.5f - v0) / (v1 - v0);
        if (su < 0 || su >= 1 || sv < 0 || sv >= 1) continue;
        uint8_t* o = &out[(size_t(y) * c.w + x) * 4];
        if (p.disk) {
          const float a = sp::FollowDisk(su, sv);
          for (int k = 0; k < 3; ++k) o[k] = uint8_t(std::min(255.f, o[k] + p.rgb[k] * sp::kFollowRgb[k] * a * 255.f + 0.5f));
          continue;
        }
        const float fu = std::clamp(su * c.sw - 0.5f, 0.f, float(c.sw - 1)), fv = std::clamp(sv * c.sh - 0.5f, 0.f, float(c.sh - 1));
        const int ix = int(fu), iy = int(fv), jx = std::min(ix + 1, c.sw - 1), jy = std::min(iy + 1, c.sh - 1);
        const float ax = fu - ix, ay = fv - iy;
        for (int k = 0; k < 3; ++k) {
          auto s = [&](int xx, int yy) { return c.sprite[(size_t(yy) * c.sw + xx) * 4 + k]; };
          const float v = (s(ix, iy) * (1 - ax) + s(jx, iy) * ax) * (1 - ay) + (s(ix, jy) * (1 - ax) + s(jx, jy) * ax) * ay;
          o[k] = uint8_t(std::min(255.f, o[k] + p.rgb[k] * v * 255.f + 0.5f));
        }
      }
  }
}

static bool Inside(const std::vector<sp::TexBox>& boxes, int x, int y) {
  for (const sp::TexBox& b : boxes)
    if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) return true;
  return false;
}

int main() {
  std::mt19937 rng(20261205u);
  std::uniform_real_distribution<float> u01(0.f, 1.f);
  sp::Cache c;
  c.ok = true, c.w = c.h = 512, c.sw = c.sh = 64;
  c.base.resize(size_t(c.w) * c.h * 4);
  for (uint8_t& b : c.base) b = uint8_t(rng() & 0xFF);
  c.sprite.resize(size_t(c.sw) * c.sh * 4);
  for (float& f : c.sprite) f = u01(rng);
  c.lm_xy[0] = c.lm_xy[1] = 1.f / 3500.f;

  std::vector<sp::Pool> pools(8);
  for (sp::Pool& p : pools) p.x = (u01(rng) - 0.5f) * 6000.f, p.z = (u01(rng) - 0.5f) * 6000.f;
  sp::PageDelta d;
  std::vector<uint8_t> ref, prev, mine;
  std::vector<sp::TexBox> dirty, prev_boxes;
  bool equal_all = true, ref_all = true, boxes_ok = true, covered_all = true, teeth = false, full_first = false, same_key_clean = true;
  size_t dirty_texels = 0, frames_dirty = 0;
  uint64_t key = 0x1000;
  for (int f = 0; f < 400; ++f) {
    // the frame's pools: tints every frame (the rig's RGB keys), positions drift, now and then a jump, a count change, none, the disk
    const bool same_key = f > 0 && f % 37 == 0;
    if (!same_key) {
      for (sp::Pool& p : pools) {
        for (float& v : p.rgb) v = u01(rng) * 1.2f;
        if (f % 5 == 0) p.x += (u01(rng) - 0.5f) * 200.f, p.z += (u01(rng) - 0.5f) * 200.f;
        if (f % 61 == 0) p.x = (u01(rng) - 0.5f) * 8000.f, p.z = (u01(rng) - 0.5f) * 8000.f;   // sometimes past the page edge
      }
      if (f % 50 == 10) pools.resize(3);
      if (f % 50 == 20) pools.clear();
      if (f % 50 == 30) {
        pools.resize(9);
        for (size_t i = 0; i < pools.size(); ++i) if (i >= 3) pools[i].x = (u01(rng) - 0.5f) * 6000.f, pools[i].z = (u01(rng) - 0.5f) * 6000.f, pools[i].half = sp::kPoolHalf;
        pools[8].disk = true, pools[8].half = sp::kFollowHalf;
      }
      if (f % 50 == 31 && pools.size() > 2) pools[1].x = pools[0].x + 100.f, pools[1].z = pools[0].z + 50.f;   // two pools overlapping
      ++key;
    }
    prev = d.page;
    prev_boxes = d.boxes;
    bool full = false;
    sp::ComposeDelta(c, pools, key, d, dirty, full);
    if (f == 0) full_first = full;
    RefCompose(c, pools, ref);
    sp::ComposeFrom(c, pools, mine);
    ref_all = ref_all && mine == ref;
    equal_all = equal_all && d.page == ref;
    if (same_key) same_key_clean = same_key_clean && !full && dirty.empty();
    for (size_t i = 0; i < dirty.size(); ++i) {
      const sp::TexBox& b = dirty[i];
      boxes_ok = boxes_ok && b.x0 >= 0 && b.y0 >= 0 && b.x1 < c.w && b.y1 < c.h && b.x0 <= b.x1 && b.y0 <= b.y1;
      for (size_t j = i + 1; j < dirty.size(); ++j) boxes_ok = boxes_ok && !sp::BoxesOverlap(b, dirty[j]);
      dirty_texels += size_t(b.x1 - b.x0 + 1) * size_t(b.y1 - b.y0 + 1);
    }
    if (!full && prev.size() == ref.size()) {
      ++frames_dirty;
      std::vector<sp::TexBox> new_only;   // the teeth arm: the new pools' boxes alone
      for (const sp::Pool& p : pools) {
        sp::TexBox b;
        if (sp::PoolBox(c, p, b)) new_only.push_back(b);
      }
      for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
          const size_t o = (size_t(y) * c.w + x) * 4;
          if (std::memcmp(&prev[o], &ref[o], 4) == 0) continue;
          covered_all = covered_all && Inside(dirty, x, y);
          teeth = teeth || !Inside(new_only, x, y);
        }
    }
  }
  Check(full_first, "the first frame builds the whole page");
  Check(ref_all, "ComposeFrom (AddPool per pool) equals the whole-page loop it replaced, every frame");
  Check(equal_all, "the kept page equals the whole-page compose of the frame's pools, byte for byte, every frame");
  Check(boxes_ok, "dirty boxes inside the page, non-empty, no two overlapping");
  Check(covered_all, "every texel that changed lies in a dirty box");
  Check(same_key_clean, "the same key again: nothing re-composed, no dirty box");
  Check(teeth, "teeth: the new pools' boxes alone miss changed texels (the old boxes are needed)");
  {  // no pool sprite in this arena: only the disk draws (ComposeFrom's rule), the delta agrees
    sp::Cache c2 = c;
    c2.sw = c2.sh = 0, c2.sprite.clear();
    sp::PageDelta d2;
    std::vector<sp::Pool> p2(3);
    p2[2].disk = true, p2[2].half = sp::kFollowHalf, p2[2].rgb[0] = p2[2].rgb[1] = p2[2].rgb[2] = 0.5f;
    bool ok = true, full = false;
    for (int f = 0; f < 6; ++f) {
      p2[2].x = 100.f * f, p2[0].rgb[0] = 0.1f * f;
      sp::ComposeDelta(c2, p2, 0x9000 + uint64_t(f), d2, dirty, full);
      RefCompose(c2, p2, ref);
      ok = ok && d2.page == ref && d2.boxes.size() == 1;
    }
    Check(ok, "no pool sprite (sw 0): only the disk has a box and draws; the kept page equals the whole-page compose");
  }
  std::printf("lmpage_delta_unit: %zu delta frames, mean dirty %.1f KB a frame (the whole page: %zu KB)\n", frames_dirty,
              frames_dirty ? double(dirty_texels) * 4.0 / 1024.0 / double(frames_dirty) : 0.0, c.base.size() / 1024);
  std::printf("lmpage_delta_unit: %s\n", g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
