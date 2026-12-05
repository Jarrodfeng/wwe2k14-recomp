// S112 LOGOSTOREKEY: the unit for src\logo_store_tags_core.h (a created superstar's side logos named by global tags, one index). 0 game runs.
//   pwsh -NoProfile -File tools\tests\logo_store_tags_test.ps1
// Planted twin: v0.5.2's positional numbering (FreeIndex) with the same two superstars must FAIL the main check (both show the later save's
// picture); the tag rule passes it.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "logo_store_tags_core.h"

using namespace wwe2k14::logo_store_ext;
namespace fs = std::filesystem;

static int g_fail = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), ++g_fail;      \
  } while (0)

struct Picture {
  std::vector<uint8_t> header, palette, pixels;
  uint32_t sum;
};
static Picture MakePicture(Res r, uint8_t seed) {
  Picture p;
  p.header.assign(kHeaderBytes, uint8_t(seed + 1));
  p.palette.assign(kPaletteBytes, uint8_t(seed + 2));
  p.pixels.assign(PixelBytes(r), uint8_t(seed + 3));
  p.sum = 0x01000000u + seed;
  return p;
}
static PicRef Ref(Res r, const Picture& p) { return MakePic(r, p.sum, p.header.data(), p.palette.data(), p.pixels.data()); }
static uint64_t HashOf(Res r, const Picture& p) { return PicHash(r, p.palette.data(), p.pixels.data()); }
static std::vector<uint8_t> EmptyBlock() { return std::vector<uint8_t>(kStoreBytes, 0); }

// Layer record `layer` (bank 0) wears entry (r, k): u16 +0, type byte +2.
static void Wear(uint8_t* b, uint32_t layer, Res r, uint32_t k) {
  uint8_t* rec = b + layer * kLayerBytes;
  rec[0] = uint8_t(k >> 8), rec[1] = uint8_t(k), rec[2] = LayerType(r);
}
// The console's part: 2 high logos in the block, worn by layers 0 and 1.
static void TwoBlockHighs(uint8_t* b) {
  for (uint32_t k = 0; k < 2; ++k) {
    const Picture p = MakePicture(kHigh, uint8_t(10 + k));
    WriteBlockEntry(b, kHigh, k, p.sum, p.header.data(), p.palette.data(), p.pixels.data());
    Wear(b, k, kHigh, k);
  }
}

struct Star {
  std::vector<uint8_t> b;
  Side s;
  uint32_t k = 0;
};
// One superstar's third high logo as the hooks put it: the free (sub_822D5030), the put (sub_822D4C68: a tag through the index), the
// layer (sub_822D8B78 writes the free's number). ix = null: v0.5.2's positional free.
static void PutThird(Star& st, TagIndex* ix, const Picture& pic, uint32_t layer) {
  const int32_t k = ix ? ix->Free(st.b.data(), &st.s, kHigh) : FreeIndex(st.b.data(), &st.s, kHigh);
  CHECK(k >= 0);
  PicRef p = Ref(kHigh, pic);
  if (ix && IsTag(uint32_t(k))) {
    std::string note;
    p = ix->Put(kHigh, uint32_t(k), std::move(p), note);
    CHECK(note.empty());
  }
  PutSide(st.s, Owner(st.b.data(), &st.s), kHigh, uint32_t(k), std::move(p));
  Wear(st.b.data(), layer, kHigh, uint32_t(k));
  st.k = uint32_t(k);
}
// A new session's side of block b, as BindFromSidecar makes it: the sidecar named by the block's content hash, then the index.
static void Reload(const fs::path& root, const std::vector<uint8_t>& b, TagIndex* ix, Side& s) {
  std::string why;
  s = Side{};
  LoadSidecar(root, ContentHash(b.data()), s, why);
  if (ix) {
    std::string note;
    ix->Adopt(b.data(), s, note);
    CHECK(note.empty());
  }
}
static bool Shows(const Side& s, uint32_t k, const Picture& want) {
  const Pic* p = s.Get(kHigh, k);
  return p && !p->missing && p->hash == HashOf(kHigh, want);
}

// Two superstars whose blocks are byte for byte equal (the same 2 block logos and layers) each put a DIFFERENT third 256x256 logo on layer
// 2 and save (sub_822D7328's hook: the per-block sidecar by content hash); a new session reloads both. True = each shows its own.
static bool TwoSuperstarsKeepTheirOwn(const fs::path& root, bool tags) {
  std::error_code ec;
  fs::remove_all(root, ec);
  TagIndex ix;
  ix.SetRoot(root);
  Star a, b;
  a.b = EmptyBlock();
  TwoBlockHighs(a.b.data());
  b.b = a.b;
  const Picture pa = MakePicture(kHigh, 50), pb = MakePicture(kHigh, 60);
  PutThird(a, tags ? &ix : nullptr, pa, 2);
  PutThird(b, tags ? &ix : nullptr, pb, 2);
  std::string why;
  CHECK(SaveSidecar(root, ContentHash(a.b.data()), a.s, why));
  CHECK(SaveSidecar(root, ContentHash(b.b.data()), b.s, why));
  TagIndex fresh;
  fresh.SetRoot(root);
  Side sa, sb;
  Reload(root, a.b, tags ? &fresh : nullptr, sa);
  Reload(root, b.b, tags ? &fresh : nullptr, sb);
  const bool ok = Shows(sa, a.k, pa) && Shows(sb, b.k, pb);
  fs::remove_all(root, ec);
  return ok;
}

static void TestTwoSuperstars() {
  const fs::path root = fs::temp_directory_path() / "logo_store_tags_twin";
  CHECK(!TwoSuperstarsKeepTheirOwn(root, false));  // the planted twin: v0.5.2's rule, both take number 2, one sidecar, the later's picture
  CHECK(TwoSuperstarsKeepTheirOwn(root, true));
}

static void TestTags() {
  const fs::path root = fs::temp_directory_path() / "logo_store_tags_index";
  std::error_code ec;
  fs::remove_all(root, ec);
  CHECK(SidecarPath(root, kTagIndexKey) == root / "superstars" / "logos" / "4341534C4F474F53.lgx");
  TagIndex ix;
  ix.SetRoot(root);
  Star a, b;
  a.b = EmptyBlock();
  TwoBlockHighs(a.b.data());
  b.b = a.b;
  const Picture pa = MakePicture(kHigh, 50), pb = MakePicture(kHigh, 60);
  PutThird(a, &ix, pa, 2);
  PutThird(b, &ix, pb, 2);
  CHECK(a.k == kTagFirst && b.k == kTagFirst + 1);
  CHECK(a.b != b.b && ContentHash(a.b.data()) != ContentHash(b.b.data()));  // different pictures, different numbers, different blocks
  CHECK(fs::exists(SidecarPath(root, kTagIndexKey)));  // written at the put, before any save
  // a new session: the index holds both tags and never hands either out again
  {
    TagIndex fresh;
    fresh.SetRoot(root);
    CHECK(fresh.Size() == 2 && fresh.TakeLoadNote().empty());
    Star c;
    c.b = EmptyBlock();
    TwoBlockHighs(c.b.data());
    CHECK(fresh.Free(c.b.data(), nullptr, kHigh) == int32_t(kTagFirst + 2));
  }
  // a block with NO sidecar (saved by an older build, a story save never saved in a package): its worn tags come from the index
  {
    TagIndex fresh;
    fresh.SetRoot(root);
    Side sa;
    Reload(root, a.b, &fresh, sa);
    CHECK(Shows(sa, a.k, pa) && sa.pics.size() == 1);
  }
  // a sidecar named by A's hash that names ANOTHER picture for A's tag: the block's own file wins for it, and the disagreement is said
  // (LOGOSTOREKEY review: own first; TestReissued is the case that needs it)
  {
    Side other;
    PutSide(other, kHigh, kHigh, a.k, Ref(kHigh, pb));
    std::string why;
    CHECK(SaveSidecar(root, ContentHash(a.b.data()), other, why));
    TagIndex fresh;
    fresh.SetRoot(root);
    Side sa;
    CHECK(LoadSidecar(root, ContentHash(a.b.data()), sa, why));
    std::string note;
    fresh.Adopt(a.b.data(), sa, note);
    CHECK(Shows(sa, a.k, pb) && !note.empty());
    CHECK(fresh.Get(kHigh, a.k)->hash == HashOf(kHigh, pa));  // the index keeps its own
  }
  // a put at a tag the index holds with the SAME picture shares the index's
  {
    std::string note;
    const PicRef same = ix.Put(kHigh, a.k, Ref(kHigh, pa), note);
    CHECK(same->hash == HashOf(kHigh, pa) && note.empty());
  }
  // the index lost: a block's sidecar that names a tag gives it back to the index (written again)
  {
    Side own;
    PutSide(own, kHigh, kHigh, b.k, Ref(kHigh, pb));
    std::string why;
    CHECK(SaveSidecar(root, ContentHash(b.b.data()), own, why));
    fs::remove(SidecarPath(root, kTagIndexKey), ec);
    TagIndex fresh;
    fresh.SetRoot(root);
    Side sb;
    Reload(root, b.b, &fresh, sb);
    CHECK(Shows(sb, b.k, pb) && fresh.Size() == 1 && fs::exists(SidecarPath(root, kTagIndexKey)));
  }
  // a damaged index is refused and never overwritten
  {
    std::string err;
    CHECK(wwe2k14::seat_card::detail::WriteAtomic(SidecarPath(root, kTagIndexKey), std::string("not an index"), &err));
    TagIndex fresh;
    fresh.SetRoot(root);
    CHECK(fresh.Size() == 0 && !fresh.TakeLoadNote().empty());
    std::string note;
    fresh.Put(kHigh, kTagFirst, Ref(kHigh, pa), note);
    CHECK(!note.empty());
    std::string bytes;
    CHECK(wwe2k14::seat_card::detail::ReadAll(SidecarPath(root, kTagIndexKey), bytes) && bytes == "not an index");
  }
  fs::remove_all(root, ec);
}

// v0.5.2's sidecars: a positional side entry still loads for the block that wrote it; the collision that already happened shows the later
// save's picture on both, and the earlier's picture stays in the pool.
static void TestLegacy() {
  const fs::path root = fs::temp_directory_path() / "logo_store_tags_legacy";
  std::error_code ec;
  fs::remove_all(root, ec);
  Star a, b;
  a.b = EmptyBlock();
  TwoBlockHighs(a.b.data());
  b.b = a.b;
  const Picture pa = MakePicture(kHigh, 70), pb = MakePicture(kHigh, 80);
  PutThird(a, nullptr, pa, 2);
  CHECK(a.k == 2);
  std::string why;
  CHECK(SaveSidecar(root, ContentHash(a.b.data()), a.s, why));
  TagIndex ix;
  ix.SetRoot(root);
  Side sa;
  Reload(root, a.b, &ix, sa);
  CHECK(Shows(sa, 2, pa) && ix.Size() == 0);  // a positional entry stays the block's own
  // the next logo on that superstar takes a tag, past its positional one
  CHECK(ix.Free(a.b.data(), &sa, kHigh) == int32_t(kTagFirst));
  // the collision: B (the same bytes) saved later with another picture at number 2
  PutThird(b, nullptr, pb, 2);
  CHECK(SaveSidecar(root, ContentHash(b.b.data()), b.s, why));
  Side sa2, sb2;
  Reload(root, a.b, &ix, sa2);
  Reload(root, b.b, &ix, sb2);
  CHECK(Shows(sa2, 2, pb) && Shows(sb2, 2, pb));
  CHECK(fs::exists(PicPath(root, HashOf(kHigh, pa))) && fs::exists(PicPath(root, HashOf(kHigh, pb))));
  fs::remove_all(root, ec);
}

// LOGOSTOREKEY review: the index lost (deleted, or refused as damaged) hands a tag out again; a block's OWN entry (its sidecar) keeps its
// picture, the index only fills what a block lacks. The same holds for a v0.5.2 positional entry at or past kTagFirst. Planted twin: the
// index-wins rule showed the reissued tag's other picture on A.
static void TestReissued() {
  const fs::path root = fs::temp_directory_path() / "logo_store_tags_reissue";
  std::error_code ec;
  fs::remove_all(root, ec);
  const Picture pa = MakePicture(kHigh, 90), pc = MakePicture(kHigh, 91);
  Star a;
  a.b = EmptyBlock();
  TwoBlockHighs(a.b.data());
  {
    TagIndex ix;
    ix.SetRoot(root);
    PutThird(a, &ix, pa, 2);
  }
  CHECK(a.k == kTagFirst);
  std::string why;
  CHECK(SaveSidecar(root, ContentHash(a.b.data()), a.s, why));
  fs::remove(SidecarPath(root, kTagIndexKey), ec);  // the index lost
  TagIndex fresh;
  fresh.SetRoot(root);
  Star c;  // another superstar (one more layer: not A's twin)
  c.b = EmptyBlock();
  TwoBlockHighs(c.b.data());
  Wear(c.b.data(), 5, kHigh, 0);
  PutThird(c, &fresh, pc, 2);
  CHECK(c.k == kTagFirst);  // handed out again: nothing on disk named it
  Side sa;
  CHECK(LoadSidecar(root, ContentHash(a.b.data()), sa, why));
  std::string note;
  fresh.Adopt(a.b.data(), sa, note);
  CHECK(Shows(sa, a.k, pa));  // A keeps its own picture
  CHECK(!note.empty());       // and the disagreement is said
  // a put at a tag the index already names with another picture: the block takes its own picture, the index keeps its first
  {
    std::string put_note;
    const PicRef got = fresh.Put(kHigh, kTagFirst, Ref(kHigh, pa), put_note);
    CHECK(got->hash == HashOf(kHigh, pa) && !put_note.empty());
    CHECK(fresh.Get(kHigh, kTagFirst)->hash == HashOf(kHigh, pc));
  }
  fs::remove_all(root, ec);
}

static void TestFreeAndWorn() {
  Side none;
  auto b = EmptyBlock();
  CHECK(FreeEntry(b.data(), nullptr, none, kHigh) == 0 && FreeEntry(b.data(), nullptr, none, kLow) == 0);  // the console's first entry
  const Picture p = MakePicture(kHigh, 1);
  WriteBlockEntry(b.data(), kHigh, 0, p.sum, p.header.data(), p.palette.data(), p.pixels.data());
  CHECK(FreeEntry(b.data(), nullptr, none, kHigh) == 1);                  // the block's own second
  CHECK(FreeEntry(b.data(), nullptr, none, kLow) == int32_t(kTagFirst));  // a low on a high block: a tag (v0.5.2 answered 0)
  CHECK(FreeIndex(b.data(), nullptr, kLow) == 0);
  // worn tags: logo types 66 / 67 only, numbers from kTagFirst only
  Wear(b.data(), 0, kHigh, 0);
  Wear(b.data(), 1, kLow, kTagFirst + 5);
  Wear(b.data(), 2, kHigh, kTagFirst + 6);
  Wear(b.data(), 3, kHigh, 12);
  b[4 * kLayerBytes + 0] = uint8_t((kTagFirst + 7) >> 8), b[4 * kLayerBytes + 1] = uint8_t(kTagFirst + 7), b[4 * kLayerBytes + 2] = 35;
  b[kLayerBankBytes + 0] = uint8_t((kTagFirst + 8) >> 8), b[kLayerBankBytes + 1] = uint8_t(kTagFirst + 8), b[kLayerBankBytes + 2] = kTypeHigh;
  const auto worn = WornTags(b.data());
  CHECK(worn.size() == 3);
  CHECK(worn.size() == 3 && worn[0].first == kLow && worn[0].second == kTagFirst + 5 && worn[1].second == kTagFirst + 6 &&
        worn[2].second == kTagFirst + 8);
  CHECK(!IsTag(kTagFirst - 1) && IsTag(kTagFirst) && IsTag(kMaxIndex) && !IsTag(kNoEntry));
}

int main() {
  TestTwoSuperstars();
  TestTags();
  TestLegacy();
  TestReissued();
  TestFreeAndWorn();
  if (g_fail) {
    std::printf("logo_store_tags_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("logo_store_tags_test: all passed\n");
  return 0;
}
