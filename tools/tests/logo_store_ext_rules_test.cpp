// S112 LOGOHOOKS: the unit for src\logo_store_ext_rules.h (the logo store hooks' pure rules). 0 game runs.
//   pwsh -NoProfile -File tools\tests\logo_store_ext_rules_test.ps1
#include <cstdio>
#include <vector>

#include "logo_store_ext_rules.h"

using namespace wwe2k14::logo_store_ext;

// The planted twin (LOGOCAP), built by hand with -DLOGOCAP_PLANT: the resolvers asked the layer's own index, the code before the fix.
#ifdef LOGOCAP_PLANT
#define ASK(type, k, count) (k)
#else
#define ASK(type, k, count) CatalogAsk(type, k, count)
#endif
// The game's resolver (sub_822E5308 +0xA8..+0x18C): the base catalogue (0) when k is below its count, else DLC catalogue i (i + 1) by a
// running base; -1 = none, the null catalogue whose +1712 the third high logo read (0x6B0).
static int GameCatalog(uint32_t k, uint32_t base_count, const std::vector<uint32_t>& dlc) {
  if (k < base_count) return 0;
  uint32_t run = base_count;
  for (size_t i = 0; i < dlc.size(); ++i) {
    if (k >= run && k < run + dlc[i]) return int(i) + 1;
    run += dlc[i];
  }
  return -1;
}

// The record builder sub_822E0F40 for a logo type as the hooks run it: the catalogue entry it reads is ASK's index (-1 = none: the null
// catalogue the copy actions read for a side logo), and the record keeps the logo's own index (KeepIndex through sub_822D8B78).
struct Built {
  int entry;
  uint32_t index;
};
static Built BuildLogo(uint32_t type, uint32_t k, uint32_t count) {
  const uint32_t ask = ASK(type, k, count);
  return {GameCatalog(ask, count, {}) == 0 ? int(ask) : -1, k};
}

// LOGOPREVIEW2: the EDIT LAYERS page's preview as the hooks run it (sub_833E2C30 +0x15C..+0x190). A side layer (PageSideLayer) is answered
// by the mid-asm hook at +0x15C from the page's one side texture, built when that picture is selected (made = textures built, freed = those
// handed back), whatever the table's state; every other layer takes the game's path: the readiness ask (word 10 == 2), then word k.
// 0 = no preview. The planted twin (-DLOGOPREVIEW2_PLANT) is LOGOPREVIEW's order: the readiness ask first, for every layer.
struct PreviewPage {
  std::vector<uint32_t> root;  // words 0..9 the table, word 10 the state
  SidePreview pv;
  uint32_t made = 0;
  std::vector<uint32_t> freed;
  bool fill_fails = false;  // the fill's texture handle resolves to 0 (sub_822FEF88 +0x38): the texture never loads
};
static uint32_t Preview(PreviewPage& p, int owner, uint32_t type, uint32_t k, uint32_t picture) {
#ifdef LOGOPREVIEW2_PLANT
  if (p.root.at(kPageTextureSlots) != 2) return 0;
#endif
  Res r = kLow;
  if (PageSideLayer(owner, type, k, r)) {
    const SidePreview::Key key{uint8_t(r), k, picture};
    if (!p.pv.Holds(key)) {
      const uint32_t o = p.fill_fails ? 0 : 0x60000000u + ++p.made;  // an unloaded texture is freed at once: none kept
      if (const uint32_t old = p.pv.Replace(key, o)) p.freed.push_back(old);
    }
    return p.pv.obj;
  }
  if (p.root.at(kPageTextureSlots) != 2) return 0;
  return p.root.at(k);
}

static int g_fail = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);    \
      ++g_fail;                                                   \
    }                                                             \
  } while (0)

static PicRef Pic1(Res r, uint32_t sum, uint8_t flag41 = 0) {
  std::vector<uint8_t> header(kHeaderBytes, 0), palette(kPaletteBytes, 1), pixels(PixelBytes(r), 2);
  header[41] = flag41;
  return MakePic(r, sum, header.data(), palette.data(), pixels.data());
}
static void Wear(std::vector<uint8_t>& b, uint32_t bank, uint32_t i, Res r, uint32_t k) {
  uint8_t* rec = b.data() + bank * kLayerBankBytes + i * kLayerBytes;
  rec[0] = uint8_t(k >> 8), rec[1] = uint8_t(k), rec[2] = LayerType(r);
}

int main() {
  std::vector<uint8_t> b(kStoreBytes, 0);
  const uint8_t zeros[kHeaderBytes] = {};
  std::vector<uint8_t> pal(kPaletteBytes, 3), pixH(PixelBytes(kHigh), 4);

  // A high-owned block: 2 high entries in the block, a third high and a low one in the side.
  WriteBlockEntry(b.data(), kHigh, 0, 0x100, zeros, pal.data(), pixH.data());
  WriteBlockEntry(b.data(), kHigh, 1, 0x101, zeros, pal.data(), pixH.data());
  Side s;
  PutSide(s, BlockOwner(b.data()), kHigh, 2, Pic1(kHigh, 0x102, 5));
  PutSide(s, BlockOwner(b.data()), kLow, 0, Pic1(kLow, 0x200));

  // Worn: by type and index in any of the 3 banks.
  CHECK(!Worn(b.data(), kHigh, 2));
  Wear(b, 2, 55, kHigh, 2);
  CHECK(Worn(b.data(), kHigh, 2));
  CHECK(!Worn(b.data(), kLow, 2));  // the type byte decides the resolution
  Wear(b, 0, 0, kLow, 0);
  CHECK(Worn(b.data(), kLow, 0));
  CHECK(ResOfLayerType(66) == kLow && ResOfLayerType(67) == kHigh);

  // FreeUnworn keeps worn side pictures and lets the others go.
  Side s2 = s;
  PutSide(s2, BlockOwner(b.data()), kHigh, 3, Pic1(kHigh, 0x103));
  CHECK(FreeUnworn(b.data(), s2) == 1);
  CHECK(s2.Get(kHigh, 2) && s2.Get(kLow, 0) && !s2.Get(kHigh, 3));

  // PageBits: a mixed store answers its block owner's resolution, never 3.
  CHECK(PageBits(b.data(), &s) == 1);
  CHECK(PageBits(b.data(), nullptr) == 1);
  std::vector<uint8_t> e(kStoreBytes, 0);
  CHECK(PageBits(e.data(), nullptr) == 0);
  std::vector<uint8_t> low(kStoreBytes, 0);
  std::vector<uint8_t> pixL(PixelBytes(kLow), 5);
  WriteBlockEntry(low.data(), kLow, 0, 0x300, zeros, pal.data(), pixL.data());
  CHECK(PageBits(low.data(), nullptr) == 2);
  Side sl;
  PutSide(sl, BlockOwner(low.data()), kHigh, 0, Pic1(kHigh, 0x301));
  CHECK(PageBits(low.data(), &sl) == 2);

  // PageSum: used entries only, block or side.
  CHECK(PageSum(b.data(), &s, kHigh, 1) == 0x101);
  CHECK(PageSum(b.data(), &s, kHigh, 2) == 0x102);
  CHECK(PageSum(b.data(), &s, kLow, 0) == 0x200);
  CHECK(PageSum(b.data(), &s, kLow, 1) == 0);
  CHECK(PageSum(low.data(), &sl, kLow, 1) == 0);  // an unused block entry answers 0, as sub_8338EEA8

  // The picker (sub_83409868 +0x1E0): a low layer on the high-owned mixed store opens on ITS logo (side low 0, sum 0x200). The twin: the
  // game's question (sub_8338EDF0 answers 1 there, so r5 = high) reads high entry 0, another logo (0x100).
  const Res game = PageBits(b.data(), &s) == 1 ? kHigh : kLow;
  CHECK(game == kHigh && PageSum(b.data(), &s, game, 0) == 0x100);
  CHECK(PageSum(b.data(), &s, PickerRes(kTypeLow, game), 0) == 0x200);
  CHECK(PageSum(b.data(), &s, PickerRes(kTypeHigh, game), 2) == 0x102);  // a high layer past the console's two
  CHECK(PickerRes(29, kLow) == kLow && PickerRes(0, kHigh) == kHigh);    // not a logo layer / no layer: the game's question
  const Res game_low = PageBits(low.data(), &sl) == 1 ? kHigh : kLow;  // the low-owned store with a side high 0
  CHECK(game_low == kLow && PageSum(low.data(), &sl, PickerRes(kTypeHigh, game_low), 0) == 0x301);

  // AnyHeaderFlag: byte +41 of a side picture's header.
  CHECK(AnyHeaderFlag(s));
  CHECK(!AnyHeaderFlag(sl));

  // LOGOCAP: the parts catalogue holds 2 high (67) / 10 low (66) logo entries (edit.pac /EDIT/EXSS). The old fall-through: a side index
  // asked as it is finds no catalogue (no DLC, or DLC without logo entries).
  CHECK(GameCatalog(2, 2, {}) == -1 && GameCatalog(10, 10, {}) == -1 && GameCatalog(2, 2, {0, 0}) == -1);
  // Asked through CatalogAsk, a side index resolves in the base catalogue: the third and fourth high, the eleventh and twelfth low.
  CHECK(GameCatalog(ASK(kTypeHigh, 2, 2), 2, {}) == 0 && ASK(kTypeHigh, 2, 2) == 0 && ASK(kTypeHigh, 3, 2) == 1);
  CHECK(GameCatalog(ASK(kTypeLow, 10, 10), 10, {}) == 0 && GameCatalog(ASK(kTypeLow, 11, 10), 10, {0}) == 0);
  CHECK(ASK(kTypeHigh, kMaxIndex, 2) < 2 && ASK(kTypeLow, kMaxIndex, 10) < 10);
  // Unchanged: the console's own indices, other layer types (49 has 77 entries), no entry, a type the catalogue has none of.
  CHECK(CatalogAsk(kTypeHigh, 1, 2) == 1 && CatalogAsk(kTypeLow, 9, 10) == 9 && CatalogAsk(kTypeLow, 0, 10) == 0);
  CHECK(CatalogAsk(49, 80, 77) == 80 && CatalogAsk(52, 3, 2) == 3);
  CHECK(CatalogAsk(kTypeHigh, kNoEntry, 2) == kNoEntry && CatalogAsk(kTypeHigh, 5, 0) == 5);
  CHECK(IsLogoLayerType(66) && IsLogoLayerType(67) && !IsLogoLayerType(65) && !IsLogoLayerType(66 + 256));

  // RecordRedirects (LOGOCAP review: the wrapped resolvers read a COPY of a layer's record, never a swapped one): the record getter's hook
  // answers a redirected layer object with its copy and every other object with 0 (the game's own record).
  {
    RecordRedirects rr;
    CHECK(rr.n == 0 && rr.Find(0x40001000) == 0);
    CHECK(rr.Add(0x40001000, 0x50000000) && rr.Add(0x40002000, 0x50000058));
    CHECK(rr.Find(0x40001000) == 0x50000000 && rr.Find(0x40002000) == 0x50000058 && rr.Find(0x40003000) == 0);
    CHECK(!rr.Add(0, 0x500000B0) && !rr.Add(0x40003000, 0) && rr.n == 2 && rr.Find(0) == 0);
    for (uint32_t i = 2; i < RecordRedirects::kMax; ++i) CHECK(rr.Add(0x41000000 + i, 0x51000000 + i));
    CHECK(!rr.Add(0x42000000, 0x52000000) && rr.Find(0x42000000) == 0 && rr.Find(0x41000000 + 63) == 0x51000000 + 63);
  }

  // LOGOCAP review 2, the EDIT LAYERS page through the record builder sub_822E0F40.
  // (a) The page's start (sub_833E4830 +0x494) asks type 49 (77 designs, every entry different) with a selected logo layer's index. A
  // 78th high logo (index 77) found no type-49 entry (the null catalogue); asked as a console logo's index (k % 2) it is design 1, the one
  // a console high logo 1 gets. A side logo's design is always one a console logo of its resolution gets.
  CHECK(GameCatalog(77, 77, {}) == -1);
  CHECK(GameCatalog(ASK(kTypeHigh, 77, 2), 77, {}) == 0 && ASK(kTypeHigh, 77, 2) == 1);
  CHECK(ASK(kTypeHigh, 5, 2) == 1 && ASK(kTypeLow, 77, 10) == 7 && ASK(kTypeLow, 12, 10) == 2);
  for (uint32_t k = 0; k <= kMaxIndex; k += 97) CHECK(ASK(kTypeHigh, k, 2) < 2 && ASK(kTypeLow, k, 10) < 10);
  // (b) The copy actions (sub_833E4E20 / sub_833E5190) build a type 66 / 67 record of the logo's own index: the builder is asked the
  // in-range index (the entry bytes) and the record keeps the side index (the copy wears the same side picture).
  CHECK(BuildLogo(kTypeHigh, 5, 2).entry == 1 && BuildLogo(kTypeHigh, 5, 2).index == 5);
  CHECK(BuildLogo(kTypeLow, 77, 10).entry == 7 && BuildLogo(kTypeLow, 77, 10).index == 77);
  CHECK(BuildLogo(kTypeLow, 9, 10).entry == 9 && BuildLogo(kTypeLow, 9, 10).index == 9);  // a console logo: the game's own
  // KeepIndex: the builder's one sub_822D8B78 call gets the logo's own index back, once; any other value passes as it is.
  {
    KeepIndex keep{true, 1, 5};
    CHECK(keep.Pass(3) == 3 && keep.on);
    CHECK(keep.Pass(1) == 5 && !keep.on && keep.Pass(1) == 1);
    KeepIndex off;
    CHECK(off.Pass(1) == 1 && off.Pass(0) == 0);
  }
  // Not an index: a panel's -1 stays -1; no entry stays; a genuine type-49 design keeps its own index.
  CHECK(CatalogAsk(kTypeHigh, 0xFFFFFFFFu, 2) == 0xFFFFFFFFu && CatalogAsk(49, 40, 77) == 40);

  // LOGOPREVIEW2 (LOGOPREVIEW review findings 2-4): a side logo's preview is ONE texture built for it when selected, whatever the table's
  // state; nothing past the table's 10 words and its state is read (root.at throws past word 10). Root words 0..9 = the table (a low page:
  // every used entry has a texture; a high page fills only 0 / 1), word 10 = the state.
  {
    PreviewPage low, high;
    low.root.assign(kPageTextureSlots + 1, 0), high.root.assign(kPageTextureSlots + 1, 0);
    for (uint32_t i = 0; i < kPageTextureSlots; ++i) low.root[i] = 0x40000000u + i, high.root[i] = i < 2 ? 0x41000000u + i : 0;
    low.root[kPageTextureSlots] = high.root[kPageTextureSlots] = 2;
    const int lo = int(kLow), hi = int(kHigh);
    const uint32_t picA = 0x50000000u, picB = 0x50100000u;
    CHECK(Preview(low, lo, kTypeLow, 12, picA) == 0x60000001u);                   // a low logo past the 10: its texture, built now
    CHECK(Preview(low, lo, kTypeLow, 12, picA) == 0x60000001u && low.made == 1);  // the same selection: reused, nothing built
    CHECK(Preview(low, lo, kTypeLow, 3, 0) == 0x40000003u && low.pv.obj == 0x60000001u);  // a console logo: the game's word; ours kept
    CHECK(Preview(low, lo, kTypeHigh, 0, picB) == 0x60000002u && low.freed == std::vector<uint32_t>{0x60000001u});  // replaced, old freed
    CHECK(Preview(high, hi, kTypeHigh, 5, picA) == 0x60000001u);   // a high side logo below 10, not the table's empty word 5
    CHECK(Preview(high, hi, kTypeHigh, 1, 0) == 0x41000001u && Preview(high, -1, kTypeHigh, 1, 0) == 0x41000001u);  // the console's own
    // 40 high logos selected in turn: one texture at a time (a constant cost), each old one freed as the next is built.
    PreviewPage many;
    many.root = high.root;
    for (uint32_t k = 2; k < 42; ++k) {
      const uint32_t t = Preview(many, hi, kTypeHigh, k, 0x52000000u + k);
      CHECK(t == 0x60000000u + many.made);
    }
    CHECK(many.made == 40 && many.freed.size() == 39 && many.pv.obj == 0x60000028u);
    // Finding 2: a block with no used entry never reaches state 1 (sub_8338FD68 +0x16C), so the state stays 0: its side logos still preview.
    PreviewPage empty;
    empty.root.assign(kPageTextureSlots + 1, 0);
    CHECK(Preview(empty, lo, kTypeLow, 12, picA) == 0x60000001u);
    // The table still filling (state 1): a side logo does not wait for it; a console logo does (the game's own path).
    PreviewPage building;
    building.root = low.root;
    building.root[kPageTextureSlots] = 1;
    CHECK(Preview(building, lo, kTypeLow, 12, picA) == 0x60000001u && Preview(building, lo, kTypeLow, 3, 0) == 0);
    // Finding 4: a fill that never loads gives no preview and leaves nothing to wait on; the next ask builds again.
    PreviewPage bad;
    bad.root = low.root;
    bad.fill_fails = true;
    CHECK(Preview(bad, lo, kTypeLow, 12, picA) == 0 && bad.pv.obj == 0 && bad.made == 0);
    bad.fill_fails = false;
    CHECK(Preview(bad, lo, kTypeLow, 12, picA) == 0x60000001u);
    // The page closes: its one texture is handed back, once.
    CHECK(low.pv.Drop() == 0x60000002u && low.pv.obj == 0 && low.pv.Drop() == 0);
    // Every index a layer can name is the game's word below the table, or a side entry (answered by the mid-asm hook).
    for (uint32_t k = 0; k <= kMaxIndex; k += 7)
      for (const int owner : {-1, lo, hi})
        for (const uint32_t type : {uint32_t(kTypeLow), uint32_t(kTypeHigh)}) {
          Res r = kLow;
          CHECK(PageSideLayer(owner, type, k, r) || k < kPageTextureSlots);
        }
    Res r = kHigh;
    CHECK(!PageSideLayer(lo, 49, 40, r) && !PageSideLayer(lo, kTypeLow, 9, r) && PageSideLayer(hi, kTypeLow, 0, r) && r == kLow);
  }

  if (g_fail) return std::printf("logo_store_ext_rules_test: %d FAILED\n", g_fail), 1;
  std::printf("logo_store_ext_rules_test: all passed\n");
  return 0;
}
