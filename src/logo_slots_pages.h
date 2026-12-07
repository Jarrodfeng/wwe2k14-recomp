// wwe2k14 - S112 SLOTS100 (docs\research\s112\SLOTS100.md; Jarrod: "ensure the limit removal covers anywhere you can use custom
// logos"): the Universe logo pickers and the Superstar Threads crowd-sign logo pages take logo_slots::Count() slots. With Count() == 20
// every hook here runs the game's own function and nothing else, except the select-screen cache's guard (sub_834165E0: a Universe item's
// slot number at or past Count() builds no picture, at any count). The pure part (layouts, the page and window rules) is
// src\logo_slots_pages_core.h.
//
// With Count() > 20:
// - The three Universe logo pickers (the grid object vtable 0x820439F4 and the pages vtable 0x82043170 / 0x82044F10): each object gets one
//   side block of picture records for the custom items past its own bank (made after its constructor, ended and freed before its
//   destructor), keyed from the logo list as the game keys its own 20 (sub_8289DAB8, whose reader sub_8289B158 LOGOSLOTS-E already
//   answers for every slot); the custom mode's item count is Count() (the grid object's fill sub_828DE0C8, the pages' count setters
//   sub_828D58D0 / sub_828EF2A0 with their rows words); after each draw (sub_828D8930 / sub_828D5518 / sub_828EEEE0) the visible custom
//   cells the game left blank (item past its bank) point at their record and are shown, as the game shows its own. A chosen logo is
//   kept by the Universe item as a byte (sub_82B6DB88, read back sign-extended: up to 127) or a word (sub_82B76778): 100 fits both.
// - The Threads crowd-sign page (vtable 0x821BD748): its constructor sub_833D8CA8 still sees only the logos from slots 1-20 (its three
//   tables are 20 words by slot), then every loaded logo is kept here by slot and the tables hold the 20-slot window of the logo page
//   shown; the post-move sub_833D7170 keeps the page word on L1 for every logo page but the last (L2) and turns the window; the page
//   label sub_833D6D18 says the page and the page count over every logo page.
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "logo_slots.h"
#include "logo_slots_cas.h"
#include "logo_slots_loaders.h"
#include "logo_slots_pages_core.h"

REX_EXTERN(__imp__sub_828DF2D0);  // the grid object's constructor (r3 the object, r4 a flag)
REX_EXTERN(__imp__sub_828DF430);  // its destructor body (ends the 77 records and the one at +37008)
REX_EXTERN(__imp__sub_828DE0C8);  // its fill: the records of the mode's logos and the item count
REX_EXTERN(__imp__sub_828D8930);  // its draw: the 15 visible cells
REX_EXTERN(__imp__sub_828DBE08);  // the page vtable 0x82043170's constructor
REX_EXTERN(__imp__sub_828D51A8);  // its destructor body
REX_EXTERN(__imp__sub_828D58D0);  // its count setter (76 / 14 / 20 by the mode) and rows
REX_EXTERN(__imp__sub_828D5518);  // its cell draw
REX_EXTERN(__imp__sub_828EFA70);  // the page vtable 0x82044F10's constructor
REX_EXTERN(__imp__sub_828EEB68);  // its destructor body
REX_EXTERN(__imp__sub_828EF2A0);  // its count setter
REX_EXTERN(__imp__sub_828EEEE0);  // its cell draw
REX_EXTERN(__imp__sub_833D8CA8);  // the Threads crowd-sign logo page's constructor
REX_EXTERN(__imp__sub_833D7078);  // its destructor body
REX_EXTERN(__imp__sub_833D7170);  // its post-move (r3 = the page's input mixin, page + 28)
REX_EXTERN(__imp__sub_833D6D18);  // its page label
REX_EXTERN(__imp__sub_834165E0);  // the select-screen picture cache's builder: one slot of the logo file's blob as a texture
REX_EXTERN(sub_82BC2F80);         // a picture record's constructor (r3 the record)
REX_EXTERN(sub_82BC2260);         // a picture record's destructor body
REX_EXTERN(sub_82BC1928);         // key a picture record (r3 the record, r4 the texture pair as one 64-bit word)
REX_EXTERN(sub_8289DAB8);         // (out, k): the global logo list's texture pair of slot k
REX_EXTERN(sub_823BF6B8);         // (layout, id): the element, or 0
REX_EXTERN(sub_823BEA38);         // (layout, element, text id): set an element's text

namespace wwe2k14::logo_slots::pages {

namespace ll = ::wwe2k14::logo_slots::loaders;

inline bool Wide() { return logo_slots::Count() > kConsoleSlots; }

// ---- The Universe logo pickers

// The side block of records for items in_bank .. Count()-1, made in the object's heap right after its constructor.
inline void MakeRecords(PPCContext& ctx, uint8_t* base, const LogoGrid& g, uint32_t obj) {
  const uint32_t n = SideRecords(g, logo_slots::Count());
  if (!n || ll::Side(obj)) return;
  const uint32_t side = ll::Call(ctx, base, sub_82250050, {uint64_t(n) * kRecordBytes});
  if (!side) {
    REXLOG_WARN("[wwe2k14][logoslots] Universe logo picker {:08X}: no room for logos {}-{}; it shows the first {}", obj,
                g.in_bank + 1, logo_slots::Count(), g.in_bank);
    return;
  }
  for (uint32_t i = 0; i < n; ++i) ll::Call(ctx, base, sub_82BC2F80, {side + i * kRecordBytes});
  ll::SetSide(obj, side);
}
inline void FreeRecords(PPCContext& ctx, uint8_t* base, const LogoGrid& g, uint32_t obj) {
  const uint32_t side = ll::TakeSide(obj);
  if (!side) return;
  for (uint32_t i = 0, n = SideRecords(g, logo_slots::Count()); i < n; ++i) ll::Call(ctx, base, sub_82BC2260, {side + i * kRecordBytes});
  ll::Call(ctx, base, sub_82C2EA58, {side, 1});
}
// The custom items from..Count()-1 keyed as the game keys its own 20 (sub_828DE0C8 +0x7C..+0x9C): the list's pair of slot k.
inline void KeyCustom(PPCContext& ctx, uint8_t* base, const LogoGrid& g, uint32_t obj, uint32_t from) {
  const uint32_t side = ll::Side(obj), n = logo_slots::Count();
  const uint32_t sp = ctx.r1.u32;
  ctx.r1.u64 = sp - 0x100;  // the calls' frames go below; the pair is written at sp - 0x40
  const uint32_t out = sp - 0x40;
  for (uint32_t k = from; k < n; ++k) {
    const uint32_t rec = RecordAt(g, obj, side, k);
    if (!rec) break;
    ll::Call(ctx, base, sub_8289DAB8, {out, k});
    const uint64_t pair = (uint64_t(ll::Ld(base, out)) << 32) | ll::Ld(base, out + 4);
    ll::Call(ctx, base, sub_82BC1928, {rec, pair});
  }
  ctx.r1.u64 = sp;
}
// After a draw in the custom mode: the visible cells whose item is past the bank and below the count show their record.
inline void DrawPastBank(PPCContext& ctx, uint8_t* base, const LogoGrid& g, uint32_t obj) {
  if (ll::Ld(base, obj + g.mode) != kCustomMode) return;
  const uint32_t layout = ll::Ld(base, obj + g.layout), count = ll::Ld(base, obj + g.count), side = ll::Side(obj);
  if (!layout || !side || count <= g.in_bank) return;
  const int32_t top = int32_t(ll::Ld(base, obj + g.top));
  const uint32_t child = ModeChild(g, ll::Ld(base, kHdWord));
  for (uint32_t v = 0; v < kWindowRows; ++v) {
    for (uint32_t c = 0; c < kColumns; ++c) {
      const int32_t item = CellItem(g, top, v, c);
      if (!CellNeedsUs(g, item, count)) continue;
      const uint32_t el = ll::Call(ctx, base, sub_823BF6B8, {layout, CellElement(v, c, child)});
      if (!el) continue;
      ll::St(base, el + 168, RecordAt(g, obj, side, uint32_t(item)));
      ll::St(base, el + 144, 0);
    }
  }
}

// The grid object's cursor caption: the game sets it only for a cursor item below 76 (sub_828D8930 +0x2C4..+0x350); past it, the CUSTOM
// mode's own text.
inline void GridCursorCaption(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  const LogoGrid& g = kGridPicker;
  if (ll::Ld(base, obj + g.mode) != kCustomMode) return;
  const uint32_t item = kColumns * ll::Ld(base, obj + kGridCursorRow) + ll::Ld(base, obj + kGridCursorCol);
  const uint32_t layout = ll::Ld(base, obj + g.layout);
  if (item < g.in_bank || !layout) return;
  const uint32_t el = ll::Call(ctx, base, sub_823BF6B8, {layout, kCursorTextElement});
  ll::Call(ctx, base, sub_823BEA38, {layout, el, kCustomLogoText});
}

// A clone page's count setter in the custom mode, at Count() items: the count, its rows, the visible rows when 5 or fewer, the input
// mixin's row count (sub_828D58D0 / sub_828EF2A0 with 20).
inline void CountCustom(uint8_t* base, const LogoGrid& g, uint32_t page) {
  if (ll::Ld(base, page + g.mode) != kCustomMode || !ll::Side(page)) return;  // no side block: the game's 20
  const uint32_t n = logo_slots::Count(), rows = GridRows(n);
  ll::St(base, page + g.count, n);
  ll::St(base, page + g.rows, rows);
  if (rows <= kWindowRows) ll::St(base, page + g.window, rows - 1);
  ll::St(base, page + g.list_rows, rows + 1);
}

// After a page's constructor (sub_828DBE08 / sub_828EFA70): the side records made and keyed. When the item already holds a custom logo
// the constructor itself sets the CUSTOM mode, runs the count setter and draws (sub_828DBE08 +0x338..+0x3EC, sub_828EFA70 +0x2C0..+0x374)
// before the side block exists, so the count, its rows and the cells past the bank are set here as the setter and draw hooks set them.
inline void PageMade(PPCContext& ctx, uint8_t* base, const LogoGrid& g, uint32_t page) {
  MakeRecords(ctx, base, g, page);
  KeyCustom(ctx, base, g, page, kConsoleSlots);
  CountCustom(base, g, page);
  DrawPastBank(ctx, base, g, page);
}

// ---- The Threads crowd-sign logo pages

struct SignPage {
  uint32_t q = 0;                        // the logo page shown
  std::vector<uint32_t> tex, tga, hdr;   // by slot, as the constructor files slots 1-20
};
inline std::mutex g_signs_mu;
inline std::unordered_map<uint32_t, SignPage> g_signs;

inline uint32_t SignPages() { return SignLogoPages(logo_slots::Count()); }

// The three tables' 20-slot window for logo page q.
inline void WriteSignWindow(uint8_t* base, uint32_t page, const SignPage& s) {
  const uint32_t b = SignWindowBase(s.q, SignPages());
  for (uint32_t i = 0; i < kSignWords; ++i) {
    const uint32_t slot = b + i;
    const bool in = slot < s.tex.size();
    ll::St(base, page + kSignTex + 4 * i, in ? s.tex[slot] : 0);
    ll::St(base, page + kSignTga + 4 * i, in ? s.tga[slot] : 0);
    ll::St(base, page + kSignHeader + 4 * i, in ? s.hdr[slot] : 0);
  }
}

// After the constructor: every loaded logo by slot (the loader's getters' values, sub_833D8CA8 +0xE4..+0x138), the window of page 0.
inline void SignsMade(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t loader, uint32_t loaded) {
  namespace lc = ::wwe2k14::logo_slots_cas;
  const uint32_t n = logo_slots::Count();
  SignPage s;
  s.tex.assign(n, 0), s.tga.assign(n, 0), s.hdr.assign(n, 0);
  for (uint32_t k = 0; loader && k < loaded; ++k) {
    lc::Entry e;
    if (!lc::EntryAt(loader, k, e)) break;
    const uint32_t slot = lc::Ld32(base, e.slot);
    if (slot >= n) continue;
    s.tex[slot] = lc::TextureOf(base, e);
    s.tga[slot] = e.tga;
    s.hdr[slot] = lc::Call(ctx, base, sub_827D8B20, e.header);
  }
  WriteSignWindow(base, page, s);
  std::lock_guard<std::mutex> lock(g_signs_mu);
  g_signs[page] = std::move(s);
}
inline bool SignQ(uint32_t page, uint32_t& q) {
  std::lock_guard<std::mutex> lock(g_signs_mu);
  const auto it = g_signs.find(page);
  if (it == g_signs.end()) return false;
  q = it->second.q;
  return true;
}
inline void SignTurn(uint8_t* base, uint32_t page, uint32_t q) {
  std::lock_guard<std::mutex> lock(g_signs_mu);
  const auto it = g_signs.find(page);
  if (it == g_signs.end() || it->second.q == q) return;
  it->second.q = q;
  WriteSignWindow(base, page, it->second);
}
inline void WriteLabel(uint8_t* base, uint32_t at, const std::string& text) {
  const uint32_t buf = ll::Ld(base, at);
  if (!buf || text.size() >= 16) return;
  std::memcpy(rex::memory::GuestPtr(base, buf), text.c_str(), text.size() + 1);
}

}  // namespace wwe2k14::logo_slots::pages

// ---- The Universe logo pickers

// hooks: logo_slots_pages.hooks.cpp
// ---- The Threads crowd-sign logo pages

