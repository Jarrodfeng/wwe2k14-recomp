// wwe2k14 - S112 JUKELEGEND: PREVIOUS TAB (LT) and NEXT TAB (RT) on the music jukebox's bottom legend, after its own four items,
// placed, squeezed and drawn by the game's own legend code (the rules and the click are src\jukebox_legend_core.h; the note is
// docs\research\s112\JUKELEGEND.md).
//
// How the game lays a legend out (sub_8293E150, the legend's slot 2): pair k of the record becomes item k through
// sub_8293E0E8 / sub_8293DD78 (icon, " ", label), each item's edge placed after the last one's end + the gap x the squeeze; the
// squeeze is the footer element's width / the run's when the run is wider (sub_8293C810). Its draw (sub_8293D2A0, this = legend
// +16) draws the footer group (the red bar, sub_823C6668), then each item at its x, then steps the bar's offset (+988 -> the bar
// element's +120) toward the LAST drawn item's end + 10: the bar grows and shrinks with the run.
// The object has four item slots only (src\jukebox_legend_core.h), so:
//   - after the build of legend 74 / 75 (the jukebox open): the six pairs are laid out at squeeze 1, the run of six is squeezed by
//     the game's rule, and when that squeeze is below 1 the four are laid out again under it; the two extra items are laid out
//     the same way in slots 0 / 1 for one moment (the four saved and put back) and kept here with their x's after item 3;
//   - at the draw: the game's draw runs (the bar, the four items), then once more with the two extra items in slots 0 / 1 and
//     the bar's offset as it was before the first run, the footer group's draw skipped that second time: the two items drawn by
//     the game's own text path, and the bar stepped once, toward NEXT TAB's end.
// Mods off, --wwe2k14_music_slots=false, or any other screen / legend: every hook calls the original only.
#pragma once

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

#include "guest_call.h"           // scene_director::Caller (register save / restore around each guest call)
#include "guest_read.h"           // GuestWordReadableFast
#include "jukebox_custom.h"       // g_obj, kVtable, Active, W / Put, GuestNameLocked
#include "jukebox_legend_core.h"  // the rules
#include "mouse_back.h"           // LegendPairs (the record's four pairs), Pair, kNone

REX_EXTERN(__imp__sub_8293E150);  // the bottom legend's build (vtable 0x820486E8 slot 2)
REX_EXTERN(__imp__sub_8293D2A0);  // its draw (this = legend +16)
REX_EXTERN(__imp__sub_823C6668);  // a layout's record draw (the legend draw's footer group: +20C)
REX_EXTERN(sub_8293E0E8);          // (legend, text id, item): fetch the text and add it to the item
REX_EXTERN(sub_8293DD78);          // (legend, string, item, flag): add a piece to the item (refuses item >= 4)
REX_EXTERN(sub_8293C7B8);          // (legend) -> f1: the footer element's width (640 without one)
REX_EXTERN(sub_8293B7E0);          // (legend) -> the footer group's record id (101 / 102 / 103 by +776), -1 none

namespace wwe2k14::jukebox_legend {

namespace il = mouse_ingame_legend;
namespace jc = jukebox_custom;

inline float F(uint8_t* base, uint32_t a) { return std::bit_cast<float>(jc::W(base, a)); }
inline void PutF(uint8_t* base, uint32_t a, float v) { jc::Put(base, a, std::bit_cast<uint32_t>(v)); }

// The object's item block: the count, the four strings, the four x's, the run, the piece flag (raw guest bytes).
struct Block {
  uint32_t count = 0, run = 0, flag = 0;
  std::array<uint8_t, kStringStride * kSlots> strings{};
  std::array<uint8_t, 4 * kSlots> xs{};
};
inline bool Reachable(uint32_t lg) {
  return lg >= 0x1000 && GuestWordReadableFast(lg) && GuestWordReadableFast(lg + kBarOffset) &&
         GuestWordReadableFast(lg + kStringsOffset + kStringStride * kSlots);
}
inline Block Save(uint8_t* base, uint32_t lg) {
  Block b;
  b.count = jc::W(base, lg + il::kItemCountOffset);
  b.run = jc::W(base, lg + il::kRunWidthOffset);
  b.flag = jc::W(base, lg + kFlagOffset);
  std::memcpy(b.strings.data(), rex::memory::GuestPtr(base, lg + kStringsOffset), b.strings.size());
  std::memcpy(b.xs.data(), rex::memory::GuestPtr(base, lg + il::kItemXOffset), b.xs.size());
  return b;
}
inline void Restore(uint8_t* base, uint32_t lg, const Block& b) {
  jc::Put(base, lg + il::kItemCountOffset, b.count);
  jc::Put(base, lg + il::kRunWidthOffset, b.run);
  jc::Put(base, lg + kFlagOffset, b.flag);
  std::memcpy(rex::memory::GuestPtr(base, lg + kStringsOffset), b.strings.data(), b.strings.size());
  std::memcpy(rex::memory::GuestPtr(base, lg + il::kItemXOffset), b.xs.data(), b.xs.size());
}
// What the legend's slot 6 (sub_8293B2F0) clears before a build, less the gap and the squeeze (kept: they are set already).
inline void ClearItems(uint8_t* base, uint32_t lg) {
  jc::Put(base, lg + il::kItemCountOffset, 0);
  std::memset(rex::memory::GuestPtr(base, lg + kStringsOffset), 0, kStringStride * kSlots);
  std::memset(rex::memory::GuestPtr(base, lg + il::kItemXOffset), 0, 4 * kSlots);
  PutF(base, lg + il::kRunWidthOffset, 0.0f);
}

// One pair as item k, the build's own calls (sub_8293E150 +B0..+FC): the icon, then " " when a label follows, then the label.
inline void LayPair(scene_director::Caller& call, uint32_t lg, uint32_t k, uint32_t icon, uint32_t label) {
  if (icon != mouse_back::kNone) {
    call(sub_8293E0E8, {lg, icon, k});
    if (label != mouse_back::kNone) call(sub_8293DD78, {lg, kSeparator, k, 0});
  }
  if (label != mouse_back::kNone) call(sub_8293E0E8, {lg, label, k});
}

// The two extra items laid out in slots 0 / 1 under the object's current gap and squeeze; the object's own items put back.
struct ExtraLaid {
  bool ok = false;
  float step = 0, run = 0;  // item 1's edge - item 0's; the two items' run
  std::array<uint8_t, kStringStride * 2> strings{};
};
inline ExtraLaid LayExtra(scene_director::Caller& call, uint8_t* base, uint32_t lg) {
  ExtraLaid e;
  const Block saved = Save(base, lg);
  ClearItems(base, lg);
  for (uint32_t k = 0; k < 2; ++k) LayPair(call, lg, k, kExtra[k].icon, kExtra[k].label);
  e.ok = jc::W(base, lg + il::kItemCountOffset) == 2;
  e.step = F(base, lg + il::kItemXOffset + 4) - F(base, lg + il::kItemXOffset);
  e.run = F(base, lg + il::kRunWidthOffset);
  std::memcpy(e.strings.data(), rex::memory::GuestPtr(base, lg + kStringsOffset), e.strings.size());
  Restore(base, lg, saved);
  return e;
}

// Game thread: what the draw needs for its second run.
struct Laid {
  bool valid = false;
  uint32_t legend = 0, id = 0, run4 = 0;  // run4: the run word the four were left with (a rebuild we did not see changes it)
  float x4 = 0, x5 = 0;
  std::array<uint8_t, kStringStride * 2> strings{};
};
inline Laid g_laid;
inline thread_local int32_t t_skip_record = -1;  // the footer group record the second draw run skips (-1: skip nothing)

// The open jukebox's own legend on the bottom legend object (its class, its built id).
inline bool Armed(uint8_t* base, uint32_t lg) {
  if (!jc::Active() || !Reachable(lg) || jc::W(base, lg) != kLegendVtable) return false;
  const uint32_t page = jc::g_obj.load();
  return page && jc::W(base, page) == jc::kVtable && IsJukeboxLegend(jc::W(base, lg + il::kBuiltIdOffset));
}

// After the game's build of legend `lg`.
inline void AfterBuild(PPCContext& ctx, uint8_t* base, uint32_t lg) {
  if (g_laid.legend == lg) g_laid.valid = false;
  if (!Armed(base, lg)) {
    if (Shown().valid) Publish({});
    return;
  }
  const uint32_t id = jc::W(base, lg + il::kBuiltIdOffset);
  mouse_back::Pair pairs[mouse_back::kPairs];
  if (!mouse_back::LegendPairs([base](uint32_t a) { return jc::W(base, a); }, id, pairs)) return Publish({});
  uint32_t shown = 0;
  for (const mouse_back::Pair& p : pairs) shown += (p.icon != mouse_back::kNone || p.label != mouse_back::kNone) ? 1u : 0u;
  if (jc::W(base, lg + il::kItemCountOffset) != shown) return Publish({});  // the build did not lay the record out (nothing to add to)
  scene_director::Caller call(ctx, base);
  const float gap = F(base, lg + il::kItemGapOffset);
  const float width = float(call.retf(sub_8293C7B8, {lg}));
  auto lay_all = [&](float squeeze) {
    PutF(base, lg + il::kSqueezeOffset, squeeze);
    ClearItems(base, lg);
    for (uint32_t k = 0; k < uint32_t(mouse_back::kPairs); ++k) LayPair(call, lg, k, pairs[k].icon, pairs[k].label);
    return LayExtra(call, base, lg);
  };
  ExtraLaid e = lay_all(1.0f);  // the six at squeeze 1: the run's own width
  const float total = F(base, lg + il::kRunWidthOffset) + gap + e.run;
  const float squeeze = Squeeze(total, width);
  if (squeeze < 1.0f) e = lay_all(squeeze);  // the game's rule on the run of six (sub_8293C810 +380..+388)
  const Placed p = Place(id, F(base, lg + il::kItemXOffset), F(base, lg + il::kRunWidthOffset), squeeze, gap, e.step, e.run);
  if (!e.ok || !p.valid || jc::W(base, lg + il::kItemCountOffset) != shown) {
    Publish({});
    REXLOG_WARN("[wwe2k14][jukebox] legend {}: PREVIOUS TAB / NEXT TAB not laid out (items {}, step {:.1f}, run {:.1f})", id,
                jc::W(base, lg + il::kItemCountOffset), e.step, e.run);
    return;
  }
  g_laid.valid = true, g_laid.legend = lg, g_laid.id = id, g_laid.run4 = jc::W(base, lg + il::kRunWidthOffset);
  g_laid.x4 = p.x4, g_laid.x5 = p.x5, g_laid.strings = e.strings;
  Publish(p);
  REXLOG_INFO("[wwe2k14][jukebox] legend {}: + PREVIOUS TAB / NEXT TAB at x {:.1f} / {:.1f} (run of six {:.1f} in {:.1f}: squeeze {:.3f})",
              id, p.x4, p.x5, total, width, squeeze);
}

// The draw's second run is due: the jukebox legend this object last laid out, unchanged since.
inline bool SecondRunDue(uint8_t* base, uint32_t lg) {
  return g_laid.valid && g_laid.legend == lg && Armed(base, lg) && jc::W(base, lg + il::kBuiltIdOffset) == g_laid.id &&
         jc::W(base, lg + il::kRunWidthOffset) == g_laid.run4;
}

// The two extra items into slots 0 / 1 (count 2), the bar's offset back to `bar`. The caller restores the block after the run.
inline void PutExtraItems(uint8_t* base, uint32_t lg, uint32_t bar) {
  jc::Put(base, lg + il::kItemCountOffset, 2);
  uint8_t* s = rex::memory::GuestPtr(base, lg + kStringsOffset);
  std::memset(s, 0, kStringStride * kSlots);
  std::memcpy(s, g_laid.strings.data(), g_laid.strings.size());
  std::memset(rex::memory::GuestPtr(base, lg + il::kItemXOffset), 0, 4 * kSlots);
  PutF(base, lg + il::kItemXOffset, g_laid.x4);
  PutF(base, lg + il::kItemXOffset + 4, g_laid.x5);
  jc::Put(base, lg + kBarOffset, bar);
}

// The second run's two items take the fade of the game's LAST item (records 0 / 1's alpha set to record count-1's for that run):
// they appear and go with HELP MENU, after the four, never ahead of them with items 0 / 1. ReturnFade puts the two alphas back.
struct Fade {
  uint32_t records = 0;
  uint32_t alpha[2]{};
};
inline Fade BorrowLastFade(uint8_t* base, uint32_t lg, uint32_t count) {
  Fade f;
  const uint32_t r = jc::W(base, lg + kFadeRecordsOffset), n = jc::W(base, lg + kFadeCountOffset);
  if (count < 2 || count > n || r < 0x1000) return f;
  const uint32_t last = r + kFadeStride * (count - 1) + kFadeAlpha;
  if (!GuestWordReadableFast(r + kFadeAlpha) || !GuestWordReadableFast(last)) return f;
  f.records = r;
  for (uint32_t k = 0; k < 2; ++k) {
    f.alpha[k] = jc::W(base, r + kFadeStride * k + kFadeAlpha);
    jc::Put(base, r + kFadeStride * k + kFadeAlpha, jc::W(base, last));
  }
  return f;
}
inline void ReturnFade(uint8_t* base, const Fade& f) {
  if (!f.records) return;
  for (uint32_t k = 0; k < 2; ++k) jc::Put(base, f.records + kFadeStride * k + kFadeAlpha, f.alpha[k]);
}

// The text hook (src\gfx_menu.h): our two labels; 0 = not ours.
inline uint32_t TextFor(uint32_t text_id) {
  if (text_id != kTextPrevTab && text_id != kTextNextTab) return 0;
  std::lock_guard lock(jc::g_mutex);
  return jc::GuestNameLocked(text_id == kTextPrevTab ? kPrevTabText : kNextTabText);
}

}  // namespace wwe2k14::jukebox_legend

// The legend's build: on the open jukebox's legend 74 / 75, the six pairs laid out and squeezed as one run (the extra two kept).
REX_HOOK_RAW(sub_8293E150) {
  const uint32_t lg = ctx.r3.u32;
  __imp__sub_8293E150(ctx, base);
  wwe2k14::jukebox_legend::AfterBuild(ctx, base, lg);
}

// The legend's draw. TWICE-ORIGINAL: on the jukebox legend the game's draw runs a second time with PREVIOUS TAB / NEXT TAB in its item slots 0 / 1 (the object has no slot 4 / 5), the footer group not drawn again, so the two items and the bar's step come from the game's own draw
REX_HOOK_RAW(sub_8293D2A0) {
  using namespace wwe2k14::jukebox_legend;
  const uint32_t lg = ctx.r3.u32 - 16;
  if (!SecondRunDue(base, lg)) return __imp__sub_8293D2A0(ctx, base);
  const uint32_t bar = wwe2k14::jukebox_custom::W(base, lg + kBarOffset);
  const PPCContext in = ctx;
  __imp__sub_8293D2A0(ctx, base);
  const PPCContext out = ctx;
  int32_t record = -1;
  {
    wwe2k14::scene_director::Caller call(ctx, base);
    record = int32_t(call(sub_8293B7E0, {lg}));
  }
  const Block items = Save(base, lg);
  PutExtraItems(base, lg, bar);
  const Fade fade = BorrowLastFade(base, lg, items.count);
  t_skip_record = record;
  ctx = in;
  __imp__sub_8293D2A0(ctx, base);
  t_skip_record = -1;
  ReturnFade(base, fade);
  Restore(base, lg, items);
  ctx = out;
}

// A layout's record draw: skipped only for the footer group during the legend draw's second run (drawn once, by the first).
REX_HOOK_RAW(sub_823C6668) {
  const int32_t skip = wwe2k14::jukebox_legend::t_skip_record;
  if (skip >= 0 && int32_t(ctx.r4.u32) == skip) {
    return;  // SKIP-ORIGINAL: the legend draw's second run (PREVIOUS TAB / NEXT TAB) must not draw the footer group and its red bar twice
  }
  __imp__sub_823C6668(ctx, base);
}
