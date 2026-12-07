// wwe2k14 - S112 LOGOHOOKS (docs\research\s112\LOGOHOOKS.md; LOGOSTORE caller lanes 1 and 2, docs\research\s112\LOGOSTORE.md section 3;
// Jarrod 2026-12-04, option B: any number of 256x256 logos, high and low mixed): the hooks that put a created superstar's logos past the
// game's 2 high / 10 low entries into the side store of src\logo_store_ext_core.h, save and find them as sidecars, and draw them.
//
// OFF until the warnings lane (LOGOWARN) turns Enabled() on: while it is off every hook here runs the game's own function and nothing else.
// When on, a superstar within the console's limits has no side, and the block stays the console's byte for byte.
//
// Lane 1, the store (r3 = the 189,564-byte block in every one):
//   sub_822D5030 free (FreeEntry: a block entry, else a new tag), sub_822D5090 find (FindBySum), sub_822D4C68 put (a side entry is
//   copied out of guest memory into a side picture), sub_822D4F08 sum, sub_822D4D78 any, sub_822D4DC8 / sub_822D4E68 (the header walks,
//   the side after the game's), sub_822D60F0 (frees unworn entries: the game's over the block, then the side's),
//   sub_822D5FA0 (clear: the side goes), sub_822D8460 (copy: the side follows the block; a block from a file finds its sidecar),
//   sub_822D7328 (the package checksum: r4 = 1 saves each of the 4 blocks' sidecars, r4 = 0 binds them from theirs).
//   Not hooked: sub_822D4F60 (count). Its 4 callers use the count only as "any entry of this resolution in the block": sub_822D60F0 picks
//   the bank it frees, the save steps sub_83397650 / sub_8339AB70 pick the block bank whose headers they walk (fixed 10 / 2 loops), the
//   assign sub_822E1128 sets descriptor bits 1 and 8 (LOGOWARN clears both while Enabled()). Each wants the block's own answer; a count
//   with the side in it sent the save steps to the empty bank of a mixed block (LOGOHOOKS Review).
// Lane 2, the pictures:
//   sub_822FDCB8 (the layer object's picture, editor and match): a layer naming a side entry builds from the side picture's guest copy
//   (the game's own function runs; its one picture call sub_82302168 gets the side's palette and pixels instead of addresses past the
//   block); a side entry with no picture (its sidecar missing) builds a blank, fully transparent picture.
//   The EDIT LAYERS page: sub_8338EDF0 (which resolution), sub_8338EEA8 (an entry's sum), sub_8338EF28 (store changed) see the side.
//   The logo picker sub_83409868 (sub_8338EEA8's one caller) asks for the current layer's entry in the resolution sub_8338EDF0 answers;
//   while it runs, sub_8338EEA8 answers in the layer's own resolution instead (PickerRes), so a mixed store opens on the layer's logo.
//   Side pictures are drawn from the session's guest copies (GuestPool): never freed while the game runs, since the game's texture
//   object keeps the addresses (sub_822DAAF0 +100 / +104).
//   The page's texture table (+4544, sub_8338FD68) stays the game's; its preview of a side logo uses one texture of that side entry,
//   built when it is selected (logo_store_side_preview.h, S112 LOGOPREVIEW2).
#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "logo_store_ext_core.h"
#include "logo_store_ext_rules.h"
#include "logo_store_tags_core.h"  // S112 LOGOSTOREKEY: new side entries take global tags, one index for every superstar
#include "feed_seen.h"  // WWE_FEED_LOC_PARAM / WWE_FEED_NOTE: the coverage build sees the reads of Ld16 / Ld32 below (empty outside coverage)

// The game's functions this file hooks (the originals run whenever the feature is off or the case is the block's own).
REX_EXTERN(__imp__sub_822D5030);  // the first free entry of r4's resolution, -1 = full
REX_EXTERN(__imp__sub_822D5090);  // the entry whose sum is r5
REX_EXTERN(__imp__sub_822D4C68);  // put entry r5 (r6 palette, r7 pixels, r8 sum, r9 header)
REX_EXTERN(__imp__sub_822D4F08);  // the sum of entry r5
REX_EXTERN(__imp__sub_822D4D78);  // any entry used
REX_EXTERN(__imp__sub_822D4DC8);  // any used entry whose header byte +41 is set
REX_EXTERN(__imp__sub_822D4E68);  // any used entry (sub_82B07FC0 answers 1)
REX_EXTERN(__imp__sub_822D60F0);  // free the entries no layer wears
REX_EXTERN(__imp__sub_822D5FA0);  // clear the whole store
REX_EXTERN(__imp__sub_822D8460);  // copy block r4 to r3
REX_EXTERN(__imp__sub_822D7328);  // the package checksum (r3 package, r4 1 = stamp it for writing)
REX_EXTERN(__imp__sub_822FDCB8);  // a logo layer object's picture
REX_EXTERN(__imp__sub_82302168);  // the picture call (r3 holder, r4 pixels, r5 palette, r6 w, r7 h)
REX_EXTERN(__imp__sub_8338EDF0);  // EDIT LAYERS: 1 high, 2 low, 3 both, 0 none
REX_EXTERN(__imp__sub_8338EEA8);  // EDIT LAYERS: entry r4's sum when used (r5 != 0 high)
REX_EXTERN(__imp__sub_8338EF28);  // EDIT LAYERS: the store changed
REX_EXTERN(__imp__sub_83409868);  // the logo picker's refresh (r3 the picker): sub_8338EEA8's one caller
REX_EXTERN(sub_822D2A18);         // the edit object (sub_822DCD30 answers its +5024: the editor's store)
REX_EXTERN(sub_822D2AE0);         // the editor object, [[0x836F2DB8]+300] (reads only)
REX_EXTERN(sub_822E0550);         // layer r4's record, [[r3+64+4*r4]+48] (reads only; 0 past 64)

namespace wwe2k14::logo_store_ext {

// The feature switch: on (S112, Jarrod's option B, DECISIONS 2026-12-04 18:1x: any number of 256x256 logos, high and low mixed, no
// warnings, a default, no toggle). LOGOWARN reads it as wwe2k14::logo_store_ext::Enabled().
// OFF again 2026-12-04 21:0x: the check (runs 7458-7464, s112_logostore_check.txt) crashed on a third different 256x256 logo: the parts
// catalogue holds 2 high / 10 low logo entries and sub_822E5308 found none for a side index. LOGOCAP (src\logo_store_catalog.h) asks those
// resolvers an in-range index. ON again 2026-12-04 21:0x with LOGOCAP merged (rounds 1-3: the catalogue walk, the type-49 design, the
// EDIT LAYERS page table read); the check is s112_logostore_check.txt + s112_logostore_match.txt on this build.
inline constexpr bool kOn = true;
inline bool Enabled() { return kOn; }

inline constexpr uint32_t kEditStore = 5024;  // sub_822DCD30: the edit object's store
inline constexpr uint32_t kPickerLayer = 956;  // the picker's current layer index, -2 = none (sub_83409868 +0x1BC..+0x1C4)

inline std::filesystem::path g_root;  // the user data root (Install); sidecars under <root>\superstars\logos
inline Registry& Reg() {
  static Registry* r = new Registry;
  return *r;
}
// The session's guest copies of side pictures: never freed while the game runs (leaked at exit, with the kernel).
inline GuestPool& Pool() {
  static GuestPool* p = new GuestPool;
  return *p;
}
// The one index of tags (S112 LOGOSTOREKEY: every superstar's side pictures since then), kept for the session like the pool.
inline TagIndex& Tags() {
  static TagIndex* t = new TagIndex;
  return *t;
}
// A side entry's picture: the bound side's, else for a tag the index's (a tag names one picture for every superstar).
inline PicRef SidePic(const Side* s, Res r, uint32_t k) {
  if (s) {
    const auto it = s->pics.find({uint8_t(r), k});
    if (it != s->pics.end()) return it->second;
  }
  return IsTag(k) ? Tags().Get(r, k) : nullptr;
}

inline uint8_t Ld8(uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {   // S115 TIPGREEN: the one Ld8 of the logo files (arena_logo_ext.h / title_logo_ext.h use these three)
  WWE_FEED_NOTE(a, 1);
  return *rex::memory::GuestPtr(base, a);
}
inline uint16_t Ld16(uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(a, 2);
  const uint8_t* p = rex::memory::GuestPtr(base, a);
  return uint16_t(p[0] << 8 | p[1]);
}
inline uint32_t Ld32(uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(a, 4);
  return Be32(rex::memory::GuestPtr(base, a));
}
inline const uint8_t* Host(uint8_t* base, uint32_t block) { return rex::memory::GuestPtr(base, block); }
inline Res ResOf(uint32_t r4) { return r4 ? kLow : kHigh; }  // the store functions' r4: != 0 low (sub_822D5030 +0x10)

// One guest call (r3, r4), the context kept.
inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t a0 = 0, uint32_t a1 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0;
  ctx.r4.u64 = a1;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}
// A virtual call on `object` (its table's word at `slot_offset`): sub_822FDCB8 +0xB4 asks its owner for the store this way.
inline uint32_t CallVirtual(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t slot_offset) {
  const uint32_t fn = Ld32(base, Ld32(base, object) + slot_offset);
  const PPCContext saved = ctx;
  ctx.r3.u64 = object;
  ctx.lr = 0;
  REX_CALL_INDIRECT_FUNC(fn);
  const uint32_t r = ctx.r3.u32;
  ctx = saved;
  return r;
}

// The side of `block` (b = its bytes) found from outside the registry, and bound: its sidecar (named by the block's content hash: a
// v0.5.2 side's positional entries live only there), else the live binding; then the tag index (S112 LOGOSTOREKEY): every tag takes the
// index's picture and every tag the block's layers wear joins, so a block whose sidecar is gone, or was written by a twin, shows its own.
inline bool BindFromSidecar(const uint8_t* b, uint32_t block, Side& out) {
  if (g_root.empty()) return false;
  const uint64_t hash = ContentHash(b), print = BankPrint(b);
  std::string why;
  const bool file = LoadSidecar(g_root, hash, out, why);
  if (!file) {
    if (why != "no sidecar") REXLOG_ERROR("[logo store] the sidecar {} was not used: {}", HashHex(hash), why);
    if (!Reg().Lookup(block, print, out)) out = Side{};
  } else if (!why.empty()) {
    REXLOG_WARN("[logo store] the sidecar {}: {}", HashHex(hash), why);  // pictures missing from the pool draw the blank
  }
  std::string note;
  const bool tags = Tags().Adopt(b, out, note);
  if (!note.empty()) REXLOG_WARN("[logo store] the logo tag index: {}", note);
  if (const std::string load = Tags().TakeLoadNote(); !load.empty()) REXLOG_WARN("[logo store] {}", load);
  if (!file && !tags) return !out.Empty();
  Reg().Store(block, out, print);
  REXLOG_INFO("[logo store] block {:08X}: {} logos past the console's from {}", block, out.pics.size(),
              file ? "sidecar " + HashHex(hash) : std::string("the tag index"));
  return !out.Empty();
}
inline bool Resolve(const uint8_t* b, uint32_t block, Side& s, bool by_content) {
  if (Reg().Lookup(block, BankPrint(b), s)) return true;
  return by_content && BindFromSidecar(b, block, s);
}

// A side picture's guest copy (palette at +0, pixels at +1024) from the session pool, made on first use; 0 when the heap is full or the
// picture is missing (the caller draws the blank).
inline uint32_t GuestOf(uint8_t* base, const Pic& p) {
  return Pool().Of(p, [base](const Pic& q) -> uint32_t {
    const uint32_t bytes = GuestPool::CopyBytes(q.res);
    const uint32_t a = REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes);
    if (!a) {
      REXLOG_ERROR("[logo store] no guest memory for a {}x{} logo ({} bytes)", Edge(q.res), Edge(q.res), bytes);
      return 0;
    }
    uint8_t* h = rex::memory::GuestPtr(base, a);
    std::memcpy(h, q.palette.data(), kPaletteBytes);
    std::memcpy(h + kPaletteBytes, q.pixels.data(), PixelBytes(q.res));
    REXLOG_INFO("[logo store] guest copy of logo {} ({}x{}, {} bytes) at {:08X}: kept for the session", HashHex(q.hash), Edge(q.res),
                Edge(q.res), bytes, a);
    return a;
  });
}
// One blank picture per resolution (palette all 0: every pixel fully transparent), made once and kept.
inline std::mutex g_guest_mu;
inline uint32_t g_blank[2] = {0, 0};
inline uint32_t Blank(uint8_t* base, Res r) {
  std::lock_guard<std::mutex> lock(g_guest_mu);
  if (!g_blank[r]) {
    const uint32_t bytes = kPaletteBytes + PixelBytes(r);
    const uint32_t a = REX_KERNEL_MEMORY()->SystemHeapAlloc(bytes);
    if (a) std::memset(rex::memory::GuestPtr(base, a), 0, bytes);
    g_blank[r] = a;
  }
  return g_blank[r];
}

// sub_822FDCB8's one picture call, redirected to a side picture (set just around the original).
struct PicRedirect {
  bool on = false;
  uint32_t pixels = 0, palette = 0;
};
inline thread_local PicRedirect t_pic;

// The EDIT LAYERS page's store: sub_822DCD30(sub_822D2A18()) = the edit object's +5024 (0 when there is no edit object).
inline uint32_t PageStore(PPCContext& ctx, uint8_t* base) {
  const uint32_t edit = Call(ctx, base, sub_822D2A18);
  return edit ? edit + kEditStore : 0;
}

// The logo picker sub_83409868 while it runs on this thread (0 otherwise): sub_8338EEA8's one caller, so that hook can read its layer.
inline thread_local uint32_t t_picker = 0;
// The type byte (+2) of the picker's current layer record, the record sub_83409868 +0x1C8..+0x1D4 reads its u16 logo index from
// (sub_822E0550(sub_822D2AE0(), [picker+956])); 0 when it names no layer (-2) or a slot past the editor's 64.
inline uint8_t PickerLayerType(PPCContext& ctx, uint8_t* base, uint32_t picker) {
  const uint32_t idx = Ld32(base, picker + kPickerLayer);
  if (idx >= 64) return 0;
  const uint32_t editor = Call(ctx, base, sub_822D2AE0);
  if (!editor) return 0;
  const uint32_t rec = Call(ctx, base, sub_822E0550, editor, idx);
  return rec ? *rex::memory::GuestPtr(base, rec + 2) : 0;
}

inline void Install(const std::filesystem::path& user_data_root) {
  g_root = user_data_root;
  Tags().SetRoot(user_data_root);  // the one tag index's file (superstars\logos\<kTagIndexKey>.lgx): without it no tag would outlive the session
  REXLOG_INFO("[logo store] Create a Superstar logos past 2 high / 10 low: {}", Enabled() ? "on" : "off (the console's limits)");
}

}  // namespace wwe2k14::logo_store_ext

// ---- lane 1: the store ----

// hooks: logo_store_ext.hooks.cpp
// ---- lane 2: the pictures ----

