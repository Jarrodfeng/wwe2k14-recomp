// S112 LMPAGE (docs\research\s112\LMPAGE.md): the entrance's stage light-map page kept across frames, so a frame re-composes and sends only the texels that changed.
//
// In an entrance the game draws the page every frame from fade_lightmap00 + the rig's pool sprites + the follow spot (sub_825BACE0); the pools' tints follow the rig's RGB keys, so the
// page's key (stage_look.h PoolsHash) moves every frame. The page outside the pools' boxes is the base page in every one of those frames. ComposeFrom (stage_pools.h) rebuilt the whole
// 512x512 page (1 MB) and the front end sent all of it each frame (HOSTCPU C9: run 7476, 600 page uploads in 600 frames); ComposeDelta keeps the page and touches only the old and the new
// pools' boxes: those texels go back to the base and take every pool again in order (AddPool, the same arithmetic ComposeFrom runs), so the bytes equal ComposeFrom's
// (tools\scene\lmpage_delta_unit.cpp checks it on random pools). Header only, no renderer: the caller sends the dirty boxes (FrontEnd::UpdatePageRects).
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "stage_pools.h"

namespace assets {
namespace stage_pools {

// The page as last composed and what it was composed with.
struct PageDelta {
  std::vector<uint8_t> page;          // RGBA8, the cache's size: ComposeFrom(cache, pools of `key`)
  uint64_t key = ~uint64_t(0);        // the key `page` holds (~0 = nothing composed yet)
  std::vector<TexBox> boxes;          // the texel boxes of the pools `page` was composed with (PoolBox)
};

inline bool BoxesOverlap(const TexBox& a, const TexBox& b) { return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1; }

// Overlapping boxes are replaced by their bounding box until no two overlap (one copy region per box: the regions of one copy must not overlap).
inline void MergeBoxes(std::vector<TexBox>& v) {
  for (bool again = true; again;) {
    again = false;
    for (size_t i = 0; i < v.size() && !again; ++i)
      for (size_t j = i + 1; j < v.size(); ++j)
        if (BoxesOverlap(v[i], v[j])) {
          v[i] = TexBox{std::min(v[i].x0, v[j].x0), std::min(v[i].y0, v[j].y0), std::max(v[i].x1, v[j].x1), std::max(v[i].y1, v[j].y1)};
          v.erase(v.begin() + long(j));
          again = true;
          break;
        }
  }
}

// Brings d.page to the entrance page of `pools` (key `key`, the caller's PoolsHash). full = the whole page was built (the first call, a size change, an unusable cache): send all of it.
// Else `dirty` = the disjoint boxes whose texels may differ from the page d held before (empty = the same key: nothing changed).
inline void ComposeDelta(const Cache& c, const std::vector<Pool>& pools, uint64_t key, PageDelta& d, std::vector<TexBox>& dirty, bool& full) {
  dirty.clear();
  full = false;
  std::vector<TexBox> now;
  for (const Pool& p : pools) {
    TexBox b;
    if (PoolBox(c, p, b)) now.push_back(b);
  }
  const size_t n = size_t(c.w > 0 ? c.w : 0) * size_t(c.h > 0 ? c.h : 0) * 4;
  if (!c.ok || c.base.size() != n || d.key == ~uint64_t(0) || d.page.size() != n) {
    ComposeFrom(c, pools, d.page);
    full = true;
  } else if (d.key != key) {
    dirty = d.boxes;
    dirty.insert(dirty.end(), now.begin(), now.end());
    MergeBoxes(dirty);
    for (const TexBox& b : dirty) {
      const size_t row = size_t(b.x1 - b.x0 + 1) * 4;
      for (int y = b.y0; y <= b.y1; ++y) std::memcpy(&d.page[(size_t(y) * c.w + b.x0) * 4], &c.base[(size_t(y) * c.w + b.x0) * 4], row);
      for (const Pool& p : pools) AddPool(c, p, d.page, &b);
    }
  }
  d.key = key;
  d.boxes = std::move(now);
}

}  // namespace stage_pools
}  // namespace assets
