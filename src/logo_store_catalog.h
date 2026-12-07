// wwe2k14 - S112 LOGOCAP (docs\research\s112\LOGOCAP.md): a created superstar's logo layer past the console's 2 high / 10 low entries,
// resolved through Create a Superstar's PARTS CATALOGUE as well as through the logo store (src\logo_store_ext.h, LOGOHOOKS).
//
// The catalogue ([[0x836F2DB8]+20], sub_822D2918; filled from edit.pac's /EDIT/EXSS by sub_822EBA28) keeps per layer type a slot of 76-byte
// entries. Every layer the editor puts or loads is resolved through it: its u16 index is tested against the slot's count; past it the game
// looks in the DLC catalogues (sub_822D2948). The logo types hold exactly 10 (66, low) and 2 (67, high) entries, all byte for byte the same,
// so a side index (high 2+, low 10+) is in no catalogue and the resolver reads a null one: the third different 256x256 logo crashed in
// sub_822E5308 (read at 0x6B0 = the null catalogue's +1712, sub_822EB798). Here a logo index past the count is ASKED as an in-range one
// (CatalogAsk, logo_store_ext_rules.h), which reads the same entry bytes; the store keeps the real index.
//
// The asked index is never written into a game record (LOGOCAP review): a resolver that reads the record itself reads a guest COPY of it
// asking the in-range index, so no other reader, on any thread, ever sees the asked index.
//
// The resolvers of a layer's logo index, each hooked (when logo_store_ext::Enabled()):
//   sub_822E5308 (the put's refresh of the current layer, sub_822E62C8 +0x2FC): compares, then walks the DLC catalogues -> null. WRAPPED:
//     while it runs, the record getter sub_833AF3A0 (an object's +48) answers the layer's object with a copy of its record (RecordRedirects).
//     Inside, the record is only read (its callees are the catalogue getters, sub_822EC988's flag byte +48 and two copies into the object).
//   sub_822E67E8 (the 64 layers at an editor load / undo restore): the same compare and walk per layer. WRAPPED the same way, each layer
//     object whose record asks a different index.
//   sub_834060D0 (the item page's rows for the current layer): copies the current record (sub_822E0500, +0x20) and resolves the copy the
//     same way. WRAPPED: its one sub_822E0500 answer is a guest copy of the record asking the in-range index (only that call: the page's
//     later calls read the record as it is).
//   sub_822EB6E8 (the entry getter, no bound: sub_822D8B78 after the put, sub_822E44E0, sub_822D8E10, ...): a logo index past the count
//     read past the catalogue's table. Asks the in-range index.
// Not resolvers of a logo index (LOGOCAP section 2): sub_822FE618 (types 49..57 / 72 only), sub_822DE938 (skips 66 / 67), sub_833973E8
// (types below 66), sub_822DBF18 (2..10), sub_8338F0E8 (24 / 25), sub_833B8930 / sub_833E5DE0 (35), sub_822D7FD0 (its index is the colour
// entry at +54..+58, not the logo's).
//
// The EDIT LAYERS page (LOGOCAP Review 2) resolves a selected logo layer's index through the record builder sub_822E0F40 too:
//   sub_833E4830 (the start: page+5664 = 49, page+5668 = the record's u16 for a type 66 / 67 layer) builds and puts a type-49 DESIGN
//     record of that index (+0x494, +0x52C; 77 designs, every one different). WRAPPED: inside it, a type-49 build for the selected logo
//     layer (page+5928, the slot it read) asks the index a console logo of that resolution has (k % count): the design it would get.
//   sub_833E4E20 / sub_833E5190 (the copy actions, after the start set page+5664 back to 66 / 67) build a 66 / 67 record of the logo's
//     index (+0x258 / +0x25C) and put it. sub_822E0F40's hook asks the catalogue the in-range index, and the record keeps the side index
//     (KeepIndex through the builder's sub_822D8B78 call), so the copy wears the same side picture.
// Both are register changes only: no game memory is written.
//   sub_833E2C30 (the page's preview of the selected layer, from sub_833E46E0 +0x144) reads word k of the picker texture table at
//     [0x839BFC7C]+4544 (10 words, sub_8338FD68) for a type 66 / 67 layer once the table is ready. A side entry is answered by a mid-asm
//     hook from one texture of the table's kind built for it: logo_store_side_preview.h (S112 LOGOPREVIEW2), which holds the preview's hooks.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#include "logo_store_ext.h"

REX_EXTERN(__imp__sub_822E5308);  // the current layer's catalogue refresh (r3 the editor object, r4 the layer slot)
REX_EXTERN(__imp__sub_822E67E8);  // every layer's catalogue refresh (r3 the editor object)
REX_EXTERN(__imp__sub_834060D0);  // the item page's rows for the current layer (r3 the page)
REX_EXTERN(__imp__sub_822E0500);  // the current layer's record (r3 the editor object)
REX_EXTERN(__imp__sub_822EB6E8);  // catalogue r3's entry r5 of layer type r4 (no bound)
REX_EXTERN(__imp__sub_833AF3A0);  // object r3's word +48 (a layer object's record; also vtable slot +44 of many classes)
REX_EXTERN(__imp__sub_822E0F40);  // build layer record r4 (a stack record of the caller) of type r5 from catalogue index r6
REX_EXTERN(__imp__sub_822D8B78);  // set record r3's u16 index to r4 and copy its catalogue entry's bytes (r5 = 0)
REX_EXTERN(__imp__sub_833E4830);  // the EDIT LAYERS page's start (r3 the page)
REX_EXTERN(sub_822D2918);         // the base catalogue, [[0x836F2DB8]+20] while [+16] is set, else 0 (reads only)

namespace wwe2k14::logo_store_ext {

inline void St16(uint8_t* base, uint32_t a, uint16_t v) {
  uint8_t* p = rex::memory::GuestPtr(base, a);
  p[0] = uint8_t(v >> 8), p[1] = uint8_t(v);
}
// How many entries of `type` catalogue `catalog` holds: sub_822EB0B0's slot (+56 + 16 * type for the types below 68), its u16 at +0.
inline uint32_t CatalogCount(uint8_t* base, uint32_t catalog, uint32_t type) {
  return Ld16(base, catalog + kCatalogSlotAt + kCatalogSlotBytes * type);
}
// The index layer record `rec` asks the base catalogue for (CatalogAsk over its type byte +2 and its u16 +0).
inline uint32_t RecordAsk(uint8_t* base, uint32_t catalog, uint32_t rec, uint32_t& k) {
  const uint32_t type = *rex::memory::GuestPtr(base, rec + 2);
  k = Ld16(base, rec);
  return IsLogoLayerType(type) ? CatalogAsk(type, k, CatalogCount(base, catalog, type)) : k;
}
// Layer slot `slot`'s object: [ss + 4 * (slot + 16)] (sub_822E5308 +0x2C; sub_822E67E8's r21 = ss + 64 + 4i); its record is its +48.
inline uint32_t LayerObject(uint8_t* base, uint32_t ss, uint32_t slot) { return Ld32(base, ss + 4 * (slot + 16)); }

// Guest room for one call's record copies (RecordRedirects::kMax records), one per nesting level on this thread; made on first use and kept
// (a few KB per thread that runs the editor, like the side pictures' guest copies).
inline thread_local uint32_t t_depth = 0;
inline thread_local std::vector<uint32_t> t_copy_room;
inline uint32_t CopyRoom(uint32_t depth) {
  while (t_copy_room.size() <= depth) t_copy_room.push_back(REX_KERNEL_MEMORY()->SystemHeapAlloc(RecordRedirects::kMax * kLayerBytes));
  return t_copy_room[depth];
}
// The objects whose record the running wrapped resolver reads from a copy (sub_833AF3A0's hook answers them); null outside one.
inline thread_local const RecordRedirects* t_redirects = nullptr;

// Object `obj`'s record, copied into `room` asking the in-range index, when the record asks a logo index past the catalogue's count.
inline void RedirectIfPast(uint8_t* base, uint32_t catalog, uint32_t obj, uint32_t room, RecordRedirects& rr) {
  const uint32_t rec = obj ? Ld32(base, obj + 48) : 0;
  if (!rec || !room) return;
  uint32_t k = 0;
  const uint32_t ask = RecordAsk(base, catalog, rec, k);
  if (ask == k) return;
  const uint32_t copy = room + rr.n * kLayerBytes;
  if (!rr.Add(obj, copy)) return;
  std::memcpy(rex::memory::GuestPtr(base, copy), rex::memory::GuestPtr(base, rec), kLayerBytes);
  St16(base, copy, uint16_t(ask));
}
// While a wrapped resolver runs: sub_833AF3A0 answers `rr`'s objects with their copies on this thread. Nothing is put back after it.
struct RedirectScope {
  const RecordRedirects* prev;
  explicit RedirectScope(const RecordRedirects* rr) : prev(t_redirects) { t_redirects = rr, ++t_depth; }
  ~RedirectScope() { t_redirects = prev, --t_depth; }
  RedirectScope(const RedirectScope&) = delete;
  RedirectScope& operator=(const RedirectScope&) = delete;
};

// sub_834060D0's one sub_822E0500 answer is redirected to this thread's guest copy of the record (88 bytes, made once, kept).
inline thread_local bool t_cur_copy = false;
inline thread_local uint32_t t_rec_copy = 0;

// The EDIT LAYERS page (LOGOCAP Review 2): the page inside sub_833E4830 on this thread (0 outside), the slot it read its selected layer
// from (sub_833E4830 +0x16C, the same rule as its reads at +0x88 / +0xFC), the design type it asks, and the builder's kept index.
inline constexpr uint32_t kPageSelectedSlot = 5928, kDesignType = 49;
inline thread_local uint32_t t_layer_page = 0;
inline thread_local KeepIndex t_keep;

}  // namespace wwe2k14::logo_store_ext

// hooks: logo_store_catalog.hooks.cpp
