// logo_store_ext.hooks.cpp: the strong definitions of logo_store_ext.h (hooks, mid-asm and JNI functions), moved here by tools\compile\hook_units.py.
// Hooks of logo_store_ext.h are written here, not in the header; after the move this file is ordinary source (edit it by hand).
#include "logo_store_ext.h"

//@ hook_units: mark replaces=1 wrap=0 lines=138
// SKIP-ORIGINAL: when on, the first free block entry (the game's rule), else a new global tag (FreeEntry); off runs the original
REX_HOOK_RAW(sub_822D5030) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D5030(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  Side s;
  const bool has = Resolve(b, block, s, false);
  ctx.r3.s64 = Tags().Free(b, has ? &s : nullptr, ResOf(ctx.r4.u32));
}
// SKIP-ORIGINAL: when on, the entry with sum r5 in the block or the side (FindBySum); off runs the original
REX_HOOK_RAW(sub_822D5090) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D5090(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  Side s;
  const bool has = Resolve(b, block, s, false);
  ctx.r3.s64 = FindBySum(b, has ? &s : nullptr, ResOf(ctx.r4.u32), ctx.r5.u32);
}
// SKIP-ORIGINAL: a side entry is put into the side (the original would do nothing past the cap); a block entry runs the original
REX_HOOK_RAW(sub_822D4C68) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D4C68(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  const Res r = ResOf(ctx.r4.u32);
  const int32_t k = ctx.r5.s32;
  const uint64_t before = BankPrint(b);
  Side s;
  const bool has = Resolve(b, block, s, false);
  if (k < 0 || uint32_t(k) > kMaxIndex || Where(Owner(b, has ? &s : nullptr), r, uint32_t(k)) == At::Block) {
    __imp__sub_822D4C68(ctx, base);
    if (has) Reg().Rebind(block, before, BankPrint(b));  // the block's put wrote a used byte and a sum: the side stays bound
    return;
  }
  PicRef p = MakePic(r, ctx.r8.u32, rex::memory::GuestPtr(base, ctx.r9.u32), rex::memory::GuestPtr(base, ctx.r6.u32),
                     rex::memory::GuestPtr(base, ctx.r7.u32));
  if (IsTag(uint32_t(k))) {  // a new tag joins the one index (its file written at this put); the block keeps the picture it put
    std::string note;
    p = Tags().Put(r, uint32_t(k), std::move(p), note);
    if (!note.empty()) REXLOG_ERROR("[logo store] logo tag {}: {}", k, note);
  }
  GuestOf(base, *p);
  PutSide(s, Owner(b, &s), r, uint32_t(k), std::move(p));
  Reg().Store(block, s, BankPrint(b));
  ctx.r3.u64 = block;
}
// SKIP-ORIGINAL: when on, the sum of entry r5 in the block or the side (Sum); off runs the original
REX_HOOK_RAW(sub_822D4F08) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D4F08(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  const int32_t k = ctx.r5.s32;
  Side s;
  const bool has = Resolve(b, block, s, false);
  ctx.r3.u64 = k < 0 ? 0u : Sum(b, has ? &s : nullptr, ResOf(ctx.r4.u32), uint32_t(k));
}
// SKIP-ORIGINAL: when on, 1 when any entry of either resolution is used, block or side; off runs the original
REX_HOOK_RAW(sub_822D4D78) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D4D78(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  Side s;
  const Side* sp = Resolve(b, block, s, false) ? &s : nullptr;
  ctx.r3.u64 = CountUsed(b, sp, kHigh) + CountUsed(b, sp, kLow) > 0 ? 1u : 0u;
}
REX_HOOK_RAW(sub_822D4DC8) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t block = ctx.r3.u32;
  __imp__sub_822D4DC8(ctx, base);
  if (!Enabled() || ctx.r3.u32 != 0) return;
  Side s;
  if (Resolve(Host(base, block), block, s, false) && AnyHeaderFlag(s)) ctx.r3.u64 = 1;
}
REX_HOOK_RAW(sub_822D4E68) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t block = ctx.r3.u32;
  __imp__sub_822D4E68(ctx, base);
  if (!Enabled() || ctx.r3.u32 != 0) return;
  Side s;
  if (Resolve(Host(base, block), block, s, false) && !s.Empty()) ctx.r3.u64 = 1;
}
REX_HOOK_RAW(sub_822D60F0) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822D60F0(ctx, base);
  const uint32_t block = ctx.r3.u32;
  const uint8_t* b = Host(base, block);
  const uint64_t before = BankPrint(b);
  Side s;
  const bool has = Resolve(b, block, s, false);  // before the game's frees change the bank print
  __imp__sub_822D60F0(ctx, base);  // the block's own walk (its bank choice: sub_822D4F60, the block's count)
  if (!has) return;
  const uint64_t after = BankPrint(b);
  Reg().Rebind(block, before, after);  // the game's frees cleared used bytes and sums
  if (FreeUnworn(b, s)) Reg().Store(block, s, after);  // an emptied side unbinds
}
REX_HOOK_RAW(sub_822D5FA0) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t block = ctx.r3.u32;
  __imp__sub_822D5FA0(ctx, base);
  if (Enabled()) Reg().Drop(block);
}
REX_HOOK_RAW(sub_822D8460) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32;
  __imp__sub_822D8460(ctx, base);
  if (!Enabled() || !dst || !src) return;
  const uint64_t print = BankPrint(Host(base, dst));  // the copy is byte for byte (sub_822D6670 copies all 88 bytes of every record)
  Side s;
  if (Reg().Lookup(src, print, s) || BindFromSidecar(Host(base, src), src, s)) Reg().Store(dst, s, print);
  else Reg().Drop(dst);
}
REX_HOOK_RAW(sub_822D7328) {
  using namespace wwe2k14::logo_store_ext;
  const uint32_t package = ctx.r3.u32, write = ctx.r4.u32;
  __imp__sub_822D7328(ctx, base);
  if (!Enabled() || !package) return;
  for (uint32_t i = 0; i < 4; ++i) {  // the 4 stores from +20 (sub_822D7328 +0xB4..+0xD8, 189,564 apart)
    const uint32_t block = package + 20 + kStoreBytes * i;
    const uint8_t* b = Host(base, block);
    Side s;
    if (write) {
      if (!Reg().Lookup(block, BankPrint(b), s)) continue;
      std::string why;
      const uint64_t hash = ContentHash(b);
      if (SaveSidecar(g_root, hash, s, why))
        REXLOG_INFO("[logo store] saved {} logos past the console's as sidecar {}", s.pics.size(), HashHex(hash));
      else
        REXLOG_ERROR("[logo store] the sidecar {} was not saved: {}; logos past the console's are lost on reload", HashHex(hash), why);
    } else {
      BindFromSidecar(b, block, s);  // a package read from a file; without a sidecar a live binding stays
    }
  }
}


//@ hook_units: after=da39a3ee5e6b#20 replaces=0 wrap=0 lines=74
// A layer naming a side entry: the original runs with its picture call redirected to the side picture (blank when it has none).
REX_HOOK_RAW(sub_822FDCB8) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_822FDCB8(ctx, base);
  const uint32_t obj = ctx.r3.u32, owner = Ld32(base, obj + 8), layer = Ld32(base, obj + 48);
  if (!owner || !layer) return __imp__sub_822FDCB8(ctx, base);
  const uint32_t k = Ld16(base, layer);
  const Res r = ResOfLayerType(*rex::memory::GuestPtr(base, layer + 2));
  const uint32_t store = CallVirtual(ctx, base, owner, 12);  // +0xB4: sub_822E02B8 (editor) / sub_822EC9E8 (match), both getters
  if (!store) return __imp__sub_822FDCB8(ctx, base);
  const uint8_t* b = Host(base, store);
  Side s;
  bool has = Resolve(b, store, s, false);
  if (Where(Owner(b, has ? &s : nullptr), r, k) == At::Block) return __imp__sub_822FDCB8(ctx, base);
  if (!has) has = BindFromSidecar(b, store, s);
  if (has && Where(Owner(b, &s), r, k) == At::Block) return __imp__sub_822FDCB8(ctx, base);
  uint32_t guest = 0;
  if (const PicRef p = SidePic(has ? &s : nullptr, r, k)) guest = GuestOf(base, *p);
  if (!guest) guest = Blank(base, r);
  if (!guest) return __imp__sub_822FDCB8(ctx, base);
  t_pic = PicRedirect{true, guest + kPaletteBytes, guest};
  __imp__sub_822FDCB8(ctx, base);
  t_pic.on = false;
}
REX_HOOK_RAW(sub_82302168) {
  using namespace wwe2k14::logo_store_ext;
  if (t_pic.on) {
    t_pic.on = false;
    ctx.r4.u64 = t_pic.pixels;
    ctx.r5.u64 = t_pic.palette;
  }
  __imp__sub_82302168(ctx, base);
}

// The EDIT LAYERS page (r3 the page; its store is the edit object's +5024: PageStore).
REX_HOOK_RAW(sub_8338EDF0) {
  using namespace wwe2k14::logo_store_ext;
  __imp__sub_8338EDF0(ctx, base);
  if (!Enabled()) return;
  const uint32_t store = PageStore(ctx, base);
  Side s;
  if (store && Resolve(Host(base, store), store, s, false)) ctx.r3.u64 = PageBits(Host(base, store), &s);
}
// Inside the picker the entry's resolution is the current layer's own (PickerRes), not the store owner's that sub_8338EDF0 answered.
REX_HOOK_RAW(sub_8338EEA8) {
  using namespace wwe2k14::logo_store_ext;
  const int32_t k = ctx.r4.s32;
  const Res game = ctx.r5.u32 ? kHigh : kLow;  // sub_8338EEA8 +0x28: r5 != 0 reads the high bank
  __imp__sub_8338EEA8(ctx, base);
  if (!Enabled() || k < 0) return;
  const Res r = t_picker ? PickerRes(PickerLayerType(ctx, base, t_picker), game) : game;
  const uint32_t store = PageStore(ctx, base);
  if (!store) return;
  Side s;
  const bool has = Resolve(Host(base, store), store, s, false);
  if (has || r != game) ctx.r3.u64 = PageSum(Host(base, store), has ? &s : nullptr, r, uint32_t(k));
}
// WRAP: the picker's refresh runs unchanged; while it runs, sub_8338EEA8 (its +0x1F8 call) knows the picker.
REX_HOOK_RAW(sub_83409868) {
  using namespace wwe2k14::logo_store_ext;
  if (!Enabled()) return __imp__sub_83409868(ctx, base);
  const uint32_t prev = t_picker;
  t_picker = ctx.r3.u32;
  __imp__sub_83409868(ctx, base);
  t_picker = prev;
}
REX_HOOK_RAW(sub_8338EF28) {
  using namespace wwe2k14::logo_store_ext;
  __imp__sub_8338EF28(ctx, base);
  if (!Enabled() || ctx.r3.u32 != 0) return;
  const uint32_t store = PageStore(ctx, base);
  Side s;
  if (store && Resolve(Host(base, store), store, s, false) && !s.Empty()) ctx.r3.u64 = 1;
}
