// wwe2k14 - S112 LOGOTITLE (docs\research\s112\LOGOTITLE.md; Jarrod 2026-12-05: "we should ensure the limit removal covers anywhere you can
// use custom logos"): Create a Championship's custom logos past the game's 2 High Resolution / 8 Low Resolution pictures per title, High and
// Low mixed, no warning boxes. The pure half (the block, the plan, the stamp) is src\title_logo_ext_core.h; the side files are
// logo_store_ext_core.h's with the title Layout (<user data root>\titles\logos\<block hash>.lgx, pictures in the shared pool).
//
// A title within the console's rule takes none of this: every hook runs the game's own function and the block is the console's, byte for byte.
// The hooks (each named by what the game does there):
//   sub_83341060  the custom-logo pick's limit check: 34116 / 34117 (first-logo notice), 53334 / 53335 (mixing), 34120 / 34121 (two / eight
//                 already applied). On: the pick applies as the check's own no-box path does (sub_83340FD8, +0x238).
//   sub_8333BA00  the save page (ACCEPT): after the game numbered the first 8 custom-logo parts, a title outside the console's rule is
//                 renumbered by the plan (owner parts first) and the plan is kept for the page.
//   sub_83342020  the save image: with a plan, the game's build runs with the mode word 0 (its logo loop skipped, +0x134), then the block's
//                 entries are written as that loop writes them, the rest go to the side, the block is stamped and the sidecar saved.
//   sub_8333F688  the editor's load of a title's pictures: after the game's, the sidecar named by the block's hash gives the side pictures
//                 as TGA copies (positions < 8 in the manager's own 8 words, past that in g_editor), and the page's count +68360 covers them
//                 up to 8 (the game's per-part load reads the 8 words with that bound).
//   sub_83339058  the per-part load (state 18): after the pass that ends it (+276 = 20), the parts numbered 8.. get their TGA and texture.
//   sub_83336390  EDIT LAYERS' texture of a loaded logo by position: 8.. answer from g_editor.
//   sub_83335548  the manager's teardown: g_editor's copies and textures freed first, as the game frees its own.
//   sub_83325C88  the match's belt build: the block's hash is taken at its one check (sub_833238C0, return 0x83325D50); after the game's, the
//                 side pictures join the object's TGA table (grown past 8 words when needed, the game's own allocator and tags) and count.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <mutex>
#include <string>
#include <unordered_map>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/xmemory.h>

#include "title_logo_ext_core.h"

REX_EXTERN(__imp__sub_83341060);  // the custom-logo pick's limit check (r3 the part page)
REX_EXTERN(__imp__sub_8333BA00);  // the save page ctor: packs the record's part slots, numbers the custom logos
REX_EXTERN(__imp__sub_83342020);  // the save image: two thumbnails and the 139,360-byte logo block
REX_EXTERN(__imp__sub_8333F688);  // the editor's TGA copies of a loaded title's block
REX_EXTERN(__imp__sub_83339058);  // the editor's per-part load (state 18 of sub_833427C0)
REX_EXTERN(__imp__sub_83336390);  // EDIT LAYERS: a loaded logo's texture pair by position (r3 out, r4 manager, r5 position)
REX_EXTERN(__imp__sub_83335548);  // the editor manager's teardown
REX_EXTERN(__imp__sub_83325C88);  // the match belt object's logo build
REX_EXTERN(__imp__sub_833238C0);  // any used header entry in a block (r3 the block)
REX_EXTERN(sub_83340FD8);         // the pick's apply (the limit check's no-box path)
REX_EXTERN(sub_8332AA38);         // a Paint Tool logo's TGA copy by list position (r3 the part table, r4 position)
REX_EXTERN(sub_8332AA08);         // the part table's group g (five 2136-byte entries)
REX_EXTERN(sub_83323820);         // a part entry is used
REX_EXTERN(sub_8332CA30);         // a part entry takes a TGA (r3 part table, r4 TGA, r5 g, r6 s, r7 part, r8 25)
REX_EXTERN(sub_82250050);         // allocate r3 bytes, tag 1
REX_EXTERN(sub_822FF1E8);         // a texture object's init (r4 x r5)
REX_EXTERN(sub_822FF180);         // queue a texture's fill from a palette and an index plane
REX_EXTERN(sub_822FEEF8);         // a texture object's release
REX_EXTERN(sub_822FEF50);         // a texture object's pair into r3
REX_EXTERN(sub_82C2EA58);         // free (r3 block, r4 tag)
REX_EXTERN(sub_82C2E1E0);         // the current heap counts bytes (else 16-byte units)
REX_EXTERN(sub_82C2DCD8);         // bytes allocator (r3 bytes, r4 tag, r5 0)
REX_EXTERN(sub_82C2F5A8);         // units allocator (r3 units, r4 tag, r5 0)
REX_EXTERN(sub_82252758);         // allocate r3 bytes, tag 2
REX_EXTERN(sub_82C2D808);         // the common heap id
REX_EXTERN(sub_82C2D8C0);         // the current thread's heap id
REX_EXTERN(sub_82C2DE28);         // make heap r3 current

namespace wwe2k14::title_logo_ext {

// On: Jarrod 2026-12-05 ("ensure the limit removal covers anywhere you can use custom logos"), the same option B as Create a Superstar.
inline constexpr bool kOn = true;
inline bool Enabled() { return kOn; }

// ---- the game's fields (docs\research\s112\LOGOTITLE.md section 1) ----
inline constexpr uint32_t kManagerAt = 0x839BFC2C;   // the CAB data manager
inline constexpr uint32_t kMgrParts = 675392;        // its part table object (+28 the logo task, +64 the 3 x 5 entries)
inline constexpr uint32_t kMgrTga = 675612;          // 8 TGA copies by position (sub_8333F688, sub_83339058, sub_83342020)
inline constexpr uint32_t kMgrMode = 675644;         // the mode word: 2 high, 8 low
inline constexpr uint32_t kSaveRecord = 288;         // save page: the working title record
inline constexpr uint32_t kSaveTable = 68888;        // save page: 8 x (u16 position, u16 loaded)
inline constexpr uint32_t kSaveImage = 68944;        // save page: the 139,360-byte block
inline constexpr uint32_t kRecSlots = 192, kSlotBytes = 32, kSlotCategory = 2, kSlotPart = 4;
inline constexpr uint32_t kEntryBytes = 2136, kEntryPart = 2, kEntryCategory = 4;
inline constexpr uint32_t kCategoryLogo = 25;
inline constexpr uint32_t kLoadHolder = 68348;       // load page: [+68348] + 8 = the block read from the save
inline constexpr uint32_t kLoadCount = 68360;        // load page: the used entries (sub_83341D70 +0xA0), the per-part bound
inline constexpr uint32_t kPageState = 276;          // load page: the state (18 = sub_83339058, 20 its end)
inline constexpr uint32_t kStatePartsDone = 20;
inline constexpr uint32_t kMatchCount = 68796, kMatchTable = 68800;  // match belt object: used entries, the TGA table
inline constexpr uint32_t kMatchCheckReturn = 0x83325D50;           // sub_83325C88's call of sub_833238C0 on the chosen block (+0xC4)

inline std::filesystem::path g_root;
inline void Install(const std::filesystem::path& user_data_root) {
  g_root = user_data_root;
  REXLOG_INFO("[title logos] Create a Championship logos past 2 high / 8 low: {}", Enabled() ? "on" : "off (the console's limits)");
}

inline uint8_t* At(uint8_t* base, uint32_t a) { return rex::memory::GuestPtr(base, a); }
inline uint32_t Ld8(uint8_t* base, uint32_t a) { return *At(base, a); }
inline uint32_t Ld16(uint8_t* base, uint32_t a) {
  const uint8_t* p = At(base, a);
  return uint32_t(p[0]) << 8 | p[1];
}
inline uint32_t Ld32(uint8_t* base, uint32_t a) { return lse::Be32(At(base, a)); }
inline void St16(uint8_t* base, uint32_t a, uint32_t v) {
  uint8_t* p = At(base, a);
  p[0] = uint8_t(v >> 8), p[1] = uint8_t(v);
}
inline void St32(uint8_t* base, uint32_t a, uint32_t v) { lse::PutBe32(At(base, a), v); }

// A guest call with r3..r8 set, every register restored after it; -> r3.
inline uint32_t Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), std::initializer_list<uint64_t> args) {
  const PPCContext saved = ctx;
  PPCRegister* regs[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8};
  size_t i = 0;
  for (uint64_t a : args) regs[i++]->u64 = a;
  ctx.lr = 0;
  fn(ctx, base);
  const uint32_t r3 = ctx.r3.u32;
  ctx = saved;
  return r3;
}

// ---- the editor's pictures past the manager's 8 words (one manager at a time: the global above) ----
struct EditorSide {
  uint32_t mgr = 0;
  uint32_t count = 0;  // positions in use, block and side
  std::array<uint32_t, kMaxParts> tga{}, tex{};  // positions 8.. only
};
// Recursive: the guest calls made under it (allocators, the part copy sub_8332CA30) could reach another hook of this file.
inline std::recursive_mutex g_mu;
inline EditorSide g_editor;
inline std::unordered_map<uint32_t, Plan> g_plans;  // save page -> its plan (made by the ctor hook, taken by the image hook)

inline uint32_t Manager(uint8_t* base) { return Ld32(base, kManagerAt); }

// A TGA copy made as the game makes one (its allocator pick, tag 1; sub_8333F688 +0xD0..+0x1A8), filled from a side picture.
inline uint32_t MakeTga(PPCContext& ctx, uint8_t* base, const lse::Pic& p) {
  const uint32_t t = Call(ctx, base, sub_82C2E1E0, {}) != 0 ? Call(ctx, base, sub_82C2DCD8, {kTgaBytes, 1, 0})
                                                          : Call(ctx, base, sub_82C2F5A8, {(kTgaBytes + 15) / 16, 1, 0});
  if (!t) return 0;
  uint8_t* h = At(base, t);
  WriteTgaHeader(h, p.res);
  std::memcpy(h + kTgaPalette, p.palette.data(), lse::kPaletteBytes);
  std::memcpy(h + kTgaPixels, p.pixels.data(), lse::PixelBytes(p.res));
  return t;
}
inline void FreeTex(PPCContext& ctx, uint8_t* base, uint32_t tex) {
  if (!tex) return;
  Call(ctx, base, sub_822FEEF8, {tex});
  Call(ctx, base, sub_82C2EA58, {tex, 1});
}
// sub_83334C80's texture for position k >= 8: a 64-byte texture object at the TGA's edge, filled from its palette and pixels.
inline void MakeTex(PPCContext& ctx, uint8_t* base, uint32_t k, uint32_t tga) {
  FreeTex(ctx, base, g_editor.tex[k]);
  g_editor.tex[k] = 0;
  uint32_t tex = Call(ctx, base, sub_82250050, {64});
  if (!tex) return;
  const uint32_t e = Ld16(base, tga + kTgaWidth) == 128 ? 128 : 256;
  tex = Call(ctx, base, sub_822FF1E8, {tex, e, e});
  g_editor.tex[k] = tex;
  if (tex) Call(ctx, base, sub_822FF180, {tex, tga + kTgaPalette, tga + kTgaPixels});
}
inline void FreeEditor(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  if (g_editor.mgr != mgr) return;
  for (uint32_t k = kTableEntries; k < kMaxParts; ++k) {
    FreeTex(ctx, base, g_editor.tex[k]);
    if (g_editor.tga[k]) Call(ctx, base, sub_82C2EA58, {g_editor.tga[k], 1});
  }
  g_editor = EditorSide{};
}

// A part's TGA copy: a loaded part's from the manager's words (or g_editor past 8), a Paint Tool part's from the logo task.
inline uint32_t TgaOf(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint16_t idx, bool loaded) {
  if (!loaded) return Call(ctx, base, sub_8332AA38, {Ld32(base, mgr + kMgrParts), idx});
  if (idx < kTableEntries) return Ld32(base, mgr + kMgrTga + 4u * idx);
  return g_editor.mgr == mgr && idx < kMaxParts ? g_editor.tga[idx] : 0;
}

// The sidecar named `hash`; false when there is none or it was refused (logged).
inline bool FindSide(uint64_t hash, lse::Side& side) {
  if (g_root.empty()) return false;
  std::string why;
  if (!lse::LoadSidecar(g_root, hash, side, why, kTitleLayout)) {
    if (why != "no sidecar") REXLOG_ERROR("[title logos] the sidecar {} was not used: {}", lse::HashHex(hash), why);
    return false;
  }
  if (!why.empty()) REXLOG_WARN("[title logos] the sidecar {}: {}", lse::HashHex(hash), why);
  return !side.Empty();
}

// ---- the save ----
// After sub_8333BA00: the first up-to-8 custom-logo slots (slot order) hold c | 0x8000 and table entry c their (position, loaded); the rest
// are as the editor left them. Read back each part's own number, size it by its TGA, and renumber a title outside the console's rule.
inline void PlanSave(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const uint32_t mgr = Manager(base), rec = Ld32(base, page + kSaveRecord);
  std::lock_guard<std::recursive_mutex> lock(g_mu);
  g_plans.erase(page);
  if (!mgr || !rec) return;
  std::vector<Part> parts;
  uint32_t c = 0;
  for (uint32_t i = 0; i < kMaxParts; ++i) {
    const uint32_t s = rec + kRecSlots + kSlotBytes * i;
    if (Ld16(base, s + kSlotCategory) != kCategoryLogo) continue;
    Part p;
    p.slot = i;
    if (c < kTableEntries) {
      p.idx = uint16_t(Ld16(base, page + kSaveTable + 4u * c));
      p.loaded = Ld16(base, page + kSaveTable + 4u * c + 2) != 0;
    } else {
      const uint32_t v = Ld16(base, s + kSlotPart);
      p.idx = uint16_t(v & 0x7FFF);
      p.loaded = (v & kNumbered) != 0;
    }
    ++c;
    const uint32_t tga = TgaOf(ctx, base, mgr, p.idx, p.loaded);
    p.pic = tga != 0;
    p.res = tga ? ResOfWidth(Ld16(base, tga + kTgaWidth)) : kLow;
    parts.push_back(p);
  }
  Plan plan = MakePlan(parts, Ld32(base, mgr + kMgrMode));
  if (plan.console) return;
  for (uint32_t e = 0; e < kTableEntries; ++e) St16(base, page + kSaveTable + 4u * e, 0xFFFF), St16(base, page + kSaveTable + 4u * e + 2, 0);
  for (const Placed& pl : plan.placed) {
    St16(base, rec + kRecSlots + kSlotBytes * pl.part.slot + kSlotPart, pl.pos | kNumbered);
    if (pl.pos < kTableEntries) {
      St16(base, page + kSaveTable + 4u * pl.pos, pl.part.idx);
      St16(base, page + kSaveTable + 4u * pl.pos + 2, pl.part.loaded ? 1 : 0);
    }
  }
  REXLOG_INFO("[title logos] save page {:08X}: {} custom logos, owner {}, {} in the block, {} in the side", page, plan.placed.size(),
              plan.owner == int(kLow) ? "128x128" : "256x256", plan.block, plan.placed.size() - plan.block);
  g_plans[page] = std::move(plan);
}

// After the game's image (its logo loop skipped): the block's entries as that loop writes them, the side, the stamp, the sidecar.
inline void BuildImage(PPCContext& ctx, uint8_t* base, uint32_t page, const Plan& plan) {
  const uint32_t mgr = Manager(base), blk = Ld32(base, page + kSaveImage);
  if (!mgr || !blk) return;
  uint8_t* b = At(base, blk);
  const Res owner = Res(plan.owner);
  static const std::vector<uint8_t> zeros(lse::PixelBytes(kHigh), 0);
  static const std::array<uint8_t, lse::kHeaderBytes> no_header{};
  lse::Side side;
  side.owner = plan.owner;
  for (const Placed& pl : plan.placed) {
    const uint32_t tga = TgaOf(ctx, base, mgr, pl.part.idx, pl.part.loaded);
    const uint8_t* pal = tga ? At(base, tga + kTgaPalette) : zeros.data();
    const uint8_t* pix = tga ? At(base, tga + kTgaPixels) : zeros.data();
    if (pl.pos < plan.block) WriteTitleEntry(b, pl.pos, pl.part.idx, owner, pal, pix);
    else lse::PutSide(side, plan.owner, pl.part.res, pl.pos, lse::MakePic(pl.part.res, 0, no_header.data(), pal, pix));
  }
  if (side.Empty()) return;
  lse::PutBe32(b + kStampAt, SideStamp(side));
  const uint64_t hash = BlockHash(b);
  std::string why;
  if (g_root.empty() || !lse::SaveSidecar(g_root, hash, side, why, kTitleLayout))
    REXLOG_ERROR("[title logos] the sidecar {} was not written: {} (the title keeps its block's {} logos)", lse::HashHex(hash),
                 g_root.empty() ? std::string("no save folder") : why, plan.block);
  else
    REXLOG_INFO("[title logos] sidecar {}: {} logos past the block's {}", lse::HashHex(hash), side.pics.size(), plan.block);
}

// ---- the editor's load ----
inline void LoadEditor(PPCContext& ctx, uint8_t* base, uint32_t page) {
  const uint32_t mgr = Manager(base), holder = Ld32(base, page + kLoadHolder);
  const uint32_t blk = holder ? Ld32(base, holder + 8) : 0;
  if (!mgr || !blk) return;
  const uint64_t hash = BlockHash(At(base, blk));
  lse::Side side;
  if (!FindSide(hash, side)) return;
  std::lock_guard<std::recursive_mutex> lock(g_mu);
  g_editor.mgr = mgr;
  const uint32_t block = Ld32(base, page + kLoadCount);
  uint32_t n = block;
  for (const auto& [key, pic] : side.pics) {
    const uint32_t p = key.second;
    if (p >= kMaxParts || p < block) continue;  // a title holds 15 parts; the block's own positions are the game's
    const uint32_t t = MakeTga(ctx, base, *pic);
    if (p < kTableEntries) St32(base, mgr + kMgrTga + 4u * p, t);
    else g_editor.tga[p] = t;
    n = std::max(n, p + 1);
  }
  g_editor.count = n;
  St32(base, page + kLoadCount, std::min(n, kTableEntries));
  REXLOG_INFO("[title logos] editor: sidecar {}: {} logos past the block's {}", lse::HashHex(hash), side.pics.size(), block);
}

// After the per-part load's last pass: the parts numbered 8.. (the game's bound +0x9C skipped them) take their TGA and texture.
inline void LoadPartsPastTable(PPCContext& ctx, uint8_t* base) {
  std::lock_guard<std::recursive_mutex> lock(g_mu);
  const uint32_t mgr = Manager(base);
  if (!mgr || g_editor.mgr != mgr || g_editor.count <= kTableEntries) return;
  const uint32_t parts = Ld32(base, mgr + kMgrParts);
  if (!parts) return;
  for (uint32_t g = 0; g < 3; ++g) {
    const uint32_t grp = Call(ctx, base, sub_8332AA08, {parts, g});
    if (!grp) continue;
    for (uint32_t s = 0; s < 5; ++s) {
      const uint32_t e = grp + kEntryBytes * s;
      if (!Call(ctx, base, sub_83323820, {e}) || Ld8(base, e + kEntryCategory) != kCategoryLogo) continue;
      const uint32_t part = Ld16(base, e + kEntryPart), k = part & 0x7FFF;
      if (k < kTableEntries || k >= g_editor.count || !g_editor.tga[k]) continue;
      Call(ctx, base, sub_8332CA30, {parts, g_editor.tga[k], g, s, part, kCategoryLogo});
      MakeTex(ctx, base, k, g_editor.tga[k]);
    }
  }
}

// ---- the match ----
inline thread_local bool t_match_armed = false, t_match_seen = false;
inline thread_local uint64_t t_match_hash = 0;

// After sub_83325C88 (which freed the block it read): the sidecar by the hash taken at its check.
inline void ExtendMatch(PPCContext& ctx, uint8_t* base, uint32_t obj, uint64_t hash) {
  uint32_t table = Ld32(base, obj + kMatchTable);
  if (!table) return;
  lse::Side side;
  if (!FindSide(hash, side)) return;
  const uint32_t block = Ld32(base, obj + kMatchCount);
  uint32_t n = std::min(SideExtent(side, block), kMaxParts);
  // sub_83325C88's heap bracket (+0xD0..+0xE4, +0x320)
  const uint32_t heap = Call(ctx, base, sub_82C2D808, {});
  const uint32_t old = Call(ctx, base, sub_82C2D8C0, {});
  Call(ctx, base, sub_82C2DE28, {heap});
  if (n > kTableEntries) {
    const uint32_t grown = Call(ctx, base, sub_82252758, {4 * n});  // the game's table allocator (tag 2, freed so by sub_83324BB8 +0x118)
    if (grown) {
      std::memset(At(base, grown), 0, 4 * n);
      std::memcpy(At(base, grown), At(base, table), 4 * kTableEntries);
      Call(ctx, base, sub_82C2EA58, {table, 2});
      St32(base, obj + kMatchTable, grown);
      table = grown;
    } else {
      n = kTableEntries;
    }
  }
  for (const auto& [key, pic] : side.pics) {
    const uint32_t p = key.second;
    if (p >= n || p < block || Ld32(base, table + 4 * p)) continue;
    St32(base, table + 4 * p, MakeTga(ctx, base, *pic));
  }
  St32(base, obj + kMatchCount, n);
  Call(ctx, base, sub_82C2DE28, {old});
  REXLOG_INFO("[title logos] match belt {:08X}: sidecar {}: {} logos past the block's {}", obj, lse::HashHex(hash), side.pics.size(), block);
}

}  // namespace wwe2k14::title_logo_ext

// When on the pick applies with no box (the check's own +0x238 path); off runs the original (the console's six boxes).
REX_HOOK_RAW(sub_83341060) {
  if (wwe2k14::title_logo_ext::Enabled()) {
    sub_83340FD8(ctx, base);
    return;  // SKIP-ORIGINAL: no limit box; the pick applies as the check's own no-box path (+0x238) applies it
  }
  __imp__sub_83341060(ctx, base);
}
// WRAP: the game's save page, then the plan for a title outside the console's rule.
REX_HOOK_RAW(sub_8333BA00) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  __imp__sub_8333BA00(ctx, base);
  if (tl::Enabled()) tl::PlanSave(ctx, base, page);
}
// WRAP: with a plan, the game's image without its logo loop (mode word 0 around it), then the block / side / sidecar; else the original.
// The plan is read, not taken: the save update sub_83342288 (state 6) builds the image again on every update while the save request
// sub_8332A178 answers 0, and a rebuild without the plan would run the game's loop over the renumbered table (a loaded part numbered
// 8.. reads past the manager's 8 TGA words). The page's ctor hook replaces it (PlanSave erases first).
REX_HOOK_RAW(sub_83342020) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  tl::Plan plan;
  bool planned = false;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    const auto it = tl::g_plans.find(page);
    if (it != tl::g_plans.end()) plan = it->second, planned = true;
  }
  const uint32_t mgr = tl::Manager(base);
  if (!planned || !mgr) return __imp__sub_83342020(ctx, base);
  const uint32_t mode = tl::Ld32(base, mgr + tl::kMgrMode);
  tl::St32(base, mgr + tl::kMgrMode, 0);
  __imp__sub_83342020(ctx, base);
  tl::St32(base, mgr + tl::kMgrMode, mode);
  std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
  tl::BuildImage(ctx, base, page, plan);
}
// WRAP: the editor's own copies are freed first (the game frees its 8 words), then the game's load, then the side.
REX_HOOK_RAW(sub_8333F688) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::FreeEditor(ctx, base, tl::Manager(base));
  }
  __imp__sub_8333F688(ctx, base);
  if (tl::Enabled()) tl::LoadEditor(ctx, base, page);
}
// WRAP: the game's per-part load; after the pass that ends it, the parts numbered 8..
REX_HOOK_RAW(sub_83339058) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t page = ctx.r3.u32, before = tl::Ld32(base, page + tl::kPageState);
  __imp__sub_83339058(ctx, base);
  if (tl::Enabled() && before != tl::kStatePartsDone && tl::Ld32(base, page + tl::kPageState) == tl::kStatePartsDone)
    tl::LoadPartsPastTable(ctx, base);
}
// Positions 8..14 when on are ours (the game's table holds 8 words); every other position runs the original.
REX_HOOK_RAW(sub_83336390) {
  namespace tl = wwe2k14::title_logo_ext;
  const uint32_t out = ctx.r3.u32, mgr = ctx.r4.u32, k = ctx.r5.u32;
  if (tl::Enabled() && k >= tl::kTableEntries && k < tl::kMaxParts) {
    uint32_t tex = 0;
    {
      std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
      if (tl::g_editor.mgr == mgr) tex = tl::g_editor.tex[k];
    }
    if (tex) tl::Call(ctx, base, sub_822FEF50, {out, tex});
    else std::memset(tl::At(base, out), 0, 8);  // the game's empty pair (+0x48..+0x6C)
    ctx.r3.u64 = out;
    return;  // SKIP-ORIGINAL: positions 8..14 lie past the game's 8-word texture table; the side's textures answer them
  }
  __imp__sub_83336390(ctx, base);
}
// WRAP: the editor's own copies and textures go before the game's teardown.
REX_HOOK_RAW(sub_83335548) {
  namespace tl = wwe2k14::title_logo_ext;
  if (tl::Enabled()) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::FreeEditor(ctx, base, ctx.r3.u32);
  }
  __imp__sub_83335548(ctx, base);
}
// WRAP: the block sub_83325C88 builds from is the one it checks at +0xC4; its hash is taken there (the game frees it before returning).
REX_HOOK_RAW(sub_833238C0) {
  namespace tl = wwe2k14::title_logo_ext;
  if (tl::t_match_armed && uint32_t(ctx.lr) == tl::kMatchCheckReturn && ctx.r3.u32) {
    tl::t_match_hash = tl::BlockHash(tl::At(base, ctx.r3.u32));
    tl::t_match_seen = true;
  }
  __imp__sub_833238C0(ctx, base);
}
// WRAP: the game's belt logo build, then the side pictures.
REX_HOOK_RAW(sub_83325C88) {
  namespace tl = wwe2k14::title_logo_ext;
  if (!tl::Enabled()) return __imp__sub_83325C88(ctx, base);
  const uint32_t obj = ctx.r3.u32;
  tl::t_match_armed = true, tl::t_match_seen = false;
  __imp__sub_83325C88(ctx, base);
  tl::t_match_armed = false;
  if (tl::t_match_seen) {
    std::lock_guard<std::recursive_mutex> lock(tl::g_mu);
    tl::ExtendMatch(ctx, base, obj, tl::t_match_hash);
  }
}
