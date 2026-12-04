// wwe2k14 - S112 JUKELEGEND: the music jukebox's bottom legend gains PREVIOUS TAB (LT) and NEXT TAB (RT) after its own four items,
// laid out, squeezed and drawn by the game's own legend code, the red bar following the run's end as it does for every legend
// (Jarrod, 2026-12-04 20:2x: "the legend can grow and shrink"; the note is docs\research\s112\JUKELEGEND.md). This header is the
// part with no game in it (the squeeze rule, where the two extra items sit, which of them a point is on); the hooks are
// src\jukebox_legend.h. Unit: tools\music\jukebox_legend_unit.cpp.
//
// The game's legend object (vtable 0x820486E8, embedded at HMCl +300) has room for FOUR items and no more: four 145-byte item
// strings at +92 (cleared together by its slot 6 sub_8293B2F0, 580 bytes), four item x's at +752 (16 bytes), then the gap +768,
// the run width +772, the item flag +780, the squeeze +984 and the bar's offset +988; the piece adder sub_8293DD78 refuses an
// item index of 4 or more. So the two extra items live here (their strings and x's), and the game's own code places and draws
// them by being run on the object with the two items in its slots 0 / 1 for the length of one call (src\jukebox_legend.h).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>

#include "mouse_ingame_legend_core.h"  // kY0 / kY1, the layout -> screen transform (kHd* / kSd*), the item offsets

namespace wwe2k14::jukebox_legend {

// The legend object's fields the extra items use (beside mouse_ingame_legend's kItemCountOffset / kItemXOffset / kItemGapOffset /
// kRunWidthOffset / kSqueezeOffset / kBuiltIdOffset).
constexpr uint32_t kLegendVtable = 0x820486E8;  // the bottom legend's class (its slot 2 is the build sub_8293E150)
constexpr uint32_t kStringsOffset = 92;         // item k's string at +92 + 145 k (sub_8293DD78; the draw sub_8293D2A0 +2B4..+37C)
constexpr uint32_t kStringStride = 145;
constexpr int kSlots = 4;                       // the object's item slots (sub_8293DD78 refuses k >= 4)
constexpr uint32_t kFlagOffset = 780;           // the piece flag sub_8293DD78 sets (+1E8 / +268)
constexpr uint32_t kBarOffset = 988;            // the red bar's offset the draw steps toward the run's end (sub_8293D2A0 +3D0..+444)
constexpr uint32_t kSeparator = 0x82000D84;     // the " " the build puts between an icon and its label (sub_8293E150 +E4)
// The per-item fade records: [legend +48] -> records of 60 bytes (count [legend +52]), item k's alpha f32 at record k +8, read by
// the draw for item k while the fade mode [legend +72] runs (sub_8293D2A0 +2B4..+2D8); the fade-in (slot 4 sub_8293AFB8 +FC..+12C)
// starts record k [legend +76] x k later than record 0, so the items appear left to right.
constexpr uint32_t kFadeRecordsOffset = 48, kFadeCountOffset = 52, kFadeStride = 60, kFadeAlpha = 8;

// The jukebox's own legends (sub_82B393C0): 74 = SELECT | SAVE PLAYLIST AND EXIT | PREVIEW | HELP MENU, 75 = the same with BACK.
constexpr uint32_t kLegendSave = 74, kLegendBack = 75;
inline constexpr bool IsJukeboxLegend(uint32_t id) { return id == kLegendSave || id == kLegendBack; }

// The two items: the game's LT / RT glyph text ids (45005 = U+E00C, 45009 = U+E00F: the halves of its LT RT pair 45013) and our
// labels (the game has no PREVIOUS TAB / NEXT TAB text: answered by the text hook, src\gfx_menu.h).
constexpr uint16_t kIconLt = 45005, kIconRt = 45009;
constexpr uint32_t kTextBase = 0x7C030000u;  // gfx_menu 0x7C0000xx, music_slots 0x7C01xxxx, tron_slots 0x7C02xxxx
constexpr uint32_t kTextPrevTab = kTextBase + 1, kTextNextTab = kTextBase + 2;
inline constexpr const char* kPrevTabText = "PREVIOUS TAB";
inline constexpr const char* kNextTabText = "NEXT TAB";
struct Extra {
  uint32_t icon, label;
};
inline constexpr Extra kExtra[2] = {{kIconLt, kTextPrevTab}, {kIconRt, kTextNextTab}};

// The squeeze the game gives a run (sub_8293C810 +380..+388): the element's width / the run's when the run is wider, else 1.
inline float Squeeze(float total, float width) {
  if (!std::isfinite(total) || !std::isfinite(width) || total <= 0 || width <= 0) return 1.0f;
  return width < total ? width / total : 1.0f;
}

// Where the two extra items go after the game's four (sub_8293D200, the footer's anchor-0 rule): the next item's edge is the last
// one's end + the gap x the squeeze; the game's run (+772) spans item 0's edge to item 3's end. `step` = item 5's edge - item 4's
// and `run` = the two items' own run, both from laying them out on the object (src\jukebox_legend.h LayExtra).
struct Placed {
  bool valid = false;
  uint32_t id = 0;  // the legend they were laid out for
  float x4 = 0, x5 = 0, end = 0, half_gap = 0;
};
inline Placed Place(uint32_t id, float x0, float run4, float squeeze, float gap, float step, float run) {
  Placed p;
  p.id = id;
  p.x4 = x0 + run4 + squeeze * gap;
  p.x5 = p.x4 + step;
  p.end = p.x4 + run;
  p.half_gap = 0.5f * squeeze * gap;
  p.valid = std::isfinite(p.x4) && std::isfinite(p.x5) && std::isfinite(p.end) && std::isfinite(p.half_gap) && p.half_gap >= 0 &&
            p.x5 > p.x4 && p.end > p.x5;
  return p;
}

// Which extra item a game-screen point (1280 x 720) is on: -1 PREVIOUS TAB, +1 NEXT TAB, 0 neither. The gap between two items is
// split at its middle (mouse_ingame_legend ItemAt's rule); NEXT TAB ends at the run's end.
inline int TabAt(const Placed& p, float ux, float uy, bool sd) {
  namespace il = mouse_ingame_legend;
  if (!p.valid || uy < il::kY0 || uy >= il::kY1) return 0;
  const float scale = sd ? il::kSdScale : il::kHdScale, offset = sd ? il::kSdOffset : il::kHdOffset;
  const float lx = ux / scale - offset;  // the point in layout units
  if (!std::isfinite(lx)) return 0;
  const float l4 = p.x4 - p.half_gap, l5 = p.x5 - p.half_gap;
  if (lx >= l4 && lx < l5) return -1;
  if (lx >= l5 && lx < p.end) return 1;
  return 0;
}

// Game thread -> UI thread: the two items as last laid out (invalid while no jukebox legend is built).
inline std::mutex g_shown_mutex;
inline Placed g_shown;
inline void Publish(const Placed& p) {
  std::lock_guard lock(g_shown_mutex);
  g_shown = p;
}
inline Placed Shown() {
  std::lock_guard lock(g_shown_mutex);
  return g_shown;
}

// UI thread (the jukebox family's click, src\mouse_rules\jukebox_sdk.h OnClick, while the page has the input): a left click / tap
// at (ux, uy) on the game screen. -1 = on PREVIOUS TAB, +1 = on NEXT TAB, 0 = neither; the family turns the tab by it exactly as
// its header arrows do. `sd` = the 2D transform's SD flag ([0x8392DC4C]); `popup` = the help popup is open (the bottom legend
// is hidden).
inline int ClickTab(float ux, float uy, bool sd, bool popup) { return popup ? 0 : TabAt(Shown(), ux, uy, sd); }

}  // namespace wwe2k14::jukebox_legend
