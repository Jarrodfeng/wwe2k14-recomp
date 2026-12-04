// S112 LOGOSTORE: the unit for src\logo_store_ext_core.h (a created superstar's logo store past 2 high / 10 low entries). 0 game runs.
//   pwsh -NoProfile -File tools\tests\logo_store_ext_test.ps1
// Planted twins: a block within the console's limits (no side, the console's bytes), a block that needs a side (the block untouched), a
// sidecar of ANOTHER block, damaged sidecars, an entry the block would hold, a stale binding.
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include "logo_store_ext_core.h"

using namespace wwe2k14::logo_store_ext;

static int g_fail = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), ++g_fail; \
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
static std::vector<uint8_t> EmptyBlock() { return std::vector<uint8_t>(kStoreBytes, 0); }

// The game's offsets, as the listings write them (sub_822D4C68: +0x4C / +0xB4 used byte, +0x58 / +0xC0 palette at P + 1024k with
// P = 14884, +0x70 pixels at 25124 + 16384k (low) / +0xD8 at 16932 + 65536k (high), +0x100 sum word at ((k + 47241) << 2) (low) /
// ((k + 37001) << 2) (high), +0x104 header at 189004 + 56k / 148012 + 56k).
static void GameWrite(uint8_t* b, bool low, uint32_t k, const Picture& p) {
  b[(low ? 14872 : 14882) + k] = 1;
  std::memcpy(b + 14884 + 1024 * k, p.palette.data(), 1024);
  if (low) std::memcpy(b + 25124 + 16384 * k, p.pixels.data(), 16384);
  else std::memcpy(b + 16932 + 65536 * k, p.pixels.data(), 65536);
  PutBe32(b + 4 * ((low ? 47241 : 37001) + k), p.sum);
  std::memcpy(b + (low ? 189004 : 148012) + 56 * k, p.header.data(), 56);
}

static void TestLayout() {
  CHECK(UsedAt(kLow, 9) == 14881 && UsedAt(kHigh, 1) == 14883);
  CHECK(SumAt(kLow, 0) == 4 * 47241u && SumAt(kHigh, 0) == 4 * 37001u);
  CHECK(PixelsAt(kLow, 0) == 25124 && PixelsAt(kHigh, 0) == 16932);
  // the twin: every entry the console can hold, written through WriteBlockEntry and through the game's own offsets, gives the same block
  for (int low = 0; low <= 1; ++low) {
    const Res r = low ? kLow : kHigh;
    auto a = EmptyBlock(), g = EmptyBlock();
    for (uint32_t k = 0; k < Cap(r); ++k) {
      const Picture p = MakePicture(r, uint8_t(10 * low + k));
      WriteBlockEntry(a.data(), r, k, p.sum, p.header.data(), p.palette.data(), p.pixels.data());
      GameWrite(g.data(), low != 0, k, p);
    }
    CHECK(a == g);
  }
}

static void TestConsoleLimits() {
  // 2 high logos: both in the block, no side, the console's rule for the first two
  auto b = EmptyBlock();
  CHECK(Owner(b.data(), nullptr) == -1);
  CHECK(Where(-1, kHigh, 0) == At::Block && Where(-1, kLow, 9) == At::Block);
  CHECK(FreeIndex(b.data(), nullptr, kHigh) == 0);
  const Picture p0 = MakePicture(kHigh, 1), p1 = MakePicture(kHigh, 2);
  WriteBlockEntry(b.data(), kHigh, 0, p0.sum, p0.header.data(), p0.palette.data(), p0.pixels.data());
  CHECK(Owner(b.data(), nullptr) == kHigh);
  CHECK(FreeIndex(b.data(), nullptr, kHigh) == 1);
  WriteBlockEntry(b.data(), kHigh, 1, p1.sum, p1.header.data(), p1.palette.data(), p1.pixels.data());
  CHECK(FindBySum(b.data(), nullptr, kHigh, p1.sum) == 1);
  CHECK(CountUsed(b.data(), nullptr, kHigh) == 2 && Extent(b.data(), nullptr, kHigh) == 2);
  // the game's sub_822D5030 answers -1 here (the cap); this store answers the first side index
  CHECK(FreeIndex(b.data(), nullptr, kHigh) == 2);
  CHECK(Where(kHigh, kHigh, 2) == At::Side);
}

static void TestBeyond() {
  auto b = EmptyBlock();
  for (uint32_t k = 0; k < 2; ++k) {
    const Picture p = MakePicture(kHigh, uint8_t(k));
    WriteBlockEntry(b.data(), kHigh, k, p.sum, p.header.data(), p.palette.data(), p.pixels.data());
  }
  const auto before = b;
  Side s;
  // a third and fourth high logo, and a low one (mixing): all in the side; the block is not touched
  for (uint32_t i = 0; i < 2; ++i) {
    const Picture p = MakePicture(kHigh, uint8_t(20 + i));
    const int32_t k = FreeIndex(b.data(), &s, kHigh);
    CHECK(k == int32_t(2 + i));
    PutSide(s, Owner(b.data(), &s), kHigh, uint32_t(k), Ref(kHigh, p));
  }
  const Picture lo = MakePicture(kLow, 40);
  CHECK(FreeIndex(b.data(), &s, kLow) == 0);  // the other resolution starts at 0, in the side
  CHECK(Where(Owner(b.data(), &s), kLow, 0) == At::Side);
  PutSide(s, Owner(b.data(), &s), kLow, 0, Ref(kLow, lo));
  CHECK(b == before);
  CHECK(s.owner == kHigh);
  CHECK(Used(b.data(), &s, kHigh, 3) && Used(b.data(), &s, kLow, 0) && !Used(b.data(), &s, kLow, 1));
  CHECK(!Used(b.data(), &s, kHigh, 4));
  CHECK(FindBySum(b.data(), &s, kHigh, MakePicture(kHigh, 21).sum) == 3);
  CHECK(FindBySum(b.data(), &s, kLow, lo.sum) == 0);
  CHECK(FindBySum(b.data(), &s, kLow, 12345) == -1);
  CHECK(Sum(b.data(), &s, kHigh, 1) == MakePicture(kHigh, 1).sum && Sum(b.data(), &s, kHigh, 2) == MakePicture(kHigh, 20).sum);
  CHECK(CountUsed(b.data(), &s, kHigh) == 4 && CountUsed(b.data(), &s, kLow) == 1);
  CHECK(Extent(b.data(), &s, kHigh) == 4 && Extent(b.data(), &s, kLow) == 1);
  // a low lookup must never read the block's low bank of a high-owned block (it is the high pictures)
  CHECK(Where(kHigh, kLow, 3) == At::Side);
  // the block emptied (the game frees both): the side keeps the rule, so a new low logo still goes to the side, a new high to the block
  auto e = EmptyBlock();
  CHECK(Owner(e.data(), &s) == kHigh);
  CHECK(FreeIndex(e.data(), &s, kHigh) == 0 && FreeIndex(e.data(), &s, kLow) == 1);
  // freeing a side entry opens its index again
  FreeSide(s, kHigh, 2);
  CHECK(FreeIndex(b.data(), &s, kHigh) == 2);
}

static void TestPrints() {
  auto b = EmptyBlock();
  const Picture p = MakePicture(kHigh, 7);
  WriteBlockEntry(b.data(), kHigh, 0, p.sum, p.header.data(), p.palette.data(), p.pixels.data());
  const uint64_t print = BankPrint(b.data()), hash = ContentHash(b.data());
  auto layer = b;
  layer[100] ^= 0x5A;  // a layer edit: the bank print stays, the content hash moves
  CHECK(BankPrint(layer.data()) == print && ContentHash(layer.data()) != hash);
  auto used = b;
  used[UsedAt(kHigh, 1)] = 1;  // another bank: the print moves
  CHECK(BankPrint(used.data()) != print);
  auto sum = b;
  sum[SumAt(kLow, 3) + 2] ^= 1;
  CHECK(BankPrint(sum.data()) != print);
}

static void TestRegistry() {
  Registry reg;
  Side s;
  PutSide(s, kHigh, kHigh, 2, Ref(kHigh, MakePicture(kHigh, 3)));
  reg.Store(0x40001000, s, 111);
  Side got;
  CHECK(reg.Lookup(0x40001000, 111, got) && got.Get(kHigh, 2) == s.Get(kHigh, 2));  // shared, not copied
  CopySide(reg, 0x40002000, 0x40001000, 111);
  CHECK(reg.Lookup(0x40002000, 111, got) && got.Get(kHigh, 2) == s.Get(kHigh, 2));
  // the stale twin: another superstar's block at the same address (another bank print): no side, and the binding is dropped
  CHECK(!reg.Lookup(0x40001000, 222, got));
  CHECK(!reg.Lookup(0x40001000, 111, got));
  // a copy from an unbound block unbinds the target
  CopySide(reg, 0x40002000, 0x40003000, 111);
  CHECK(!reg.Lookup(0x40002000, 111, got));
  reg.Store(0x40004000, Side{}, 1);  // an empty side binds nothing
  CHECK(reg.Size() == 0);
}

// Review (LOGOSTORE): the game's OWN store writes move the bank print: sub_822D4C68's put of a block entry (used byte + sum) and
// sub_822D60F0's free of one (used byte 0; sub_822D4960 / sub_822D4858 zero the sum). A hook that runs one and does not rebind loses the
// side at the next Lookup (the stale twin's rule). The planted twin: the same steps with Lookup alone drop the side.
static void TestRebind() {
  const uint32_t at = 0x40010000;
  auto b = EmptyBlock();
  const Picture p0 = MakePicture(kHigh, 1), p1 = MakePicture(kHigh, 2);
  WriteBlockEntry(b.data(), kHigh, 0, p0.sum, p0.header.data(), p0.palette.data(), p0.pixels.data());
  Side s;
  PutSide(s, kHigh, kHigh, 2, Ref(kHigh, MakePicture(kHigh, 3)));
  Side got;
  {  // the twin: no rebind around the game's put -> the side is gone
    Registry reg;
    auto c = b;
    reg.Store(at, s, BankPrint(c.data()));
    WriteBlockEntry(c.data(), kHigh, 1, p1.sum, p1.header.data(), p1.palette.data(), p1.pixels.data());
    CHECK(!reg.Lookup(at, BankPrint(c.data()), got) && reg.Size() == 0);
  }
  Registry reg;
  const uint64_t before = BankPrint(b.data());
  reg.Store(at, s, before);
  WriteBlockEntry(b.data(), kHigh, 1, p1.sum, p1.header.data(), p1.palette.data(), p1.pixels.data());  // sub_822D4C68 into the block
  const uint64_t after = BankPrint(b.data());
  CHECK(after != before);
  CHECK(reg.Rebind(at, before, after));
  CHECK(reg.Lookup(at, after, got) && got.Get(kHigh, 2) == s.Get(kHigh, 2));
  b[UsedAt(kHigh, 1)] = 0;  // sub_822D60F0 frees block entry 1: used byte 0, sub_822D4960 zeroes its sum
  PutBe32(b.data() + SumAt(kHigh, 1), 0);
  const uint64_t freed = BankPrint(b.data());
  CHECK(freed != after && reg.Rebind(at, after, freed));
  CHECK(reg.Lookup(at, freed, got) && got.Get(kHigh, 2) == s.Get(kHigh, 2));
  // a rebind from a print that is not the bound one (another superstar's block arrived) changes nothing; an unbound address stays unbound
  CHECK(!reg.Rebind(at, after, 1) && reg.Lookup(at, freed, got));
  CHECK(!reg.Rebind(0x40020000, 0, 1) && reg.Size() == 1);
}

// The session's guest copies (LOGOHOOKS review): the game's texture object keeps the addresses it was given (sub_822DAAF0 +100 / +104),
// so a copy must stay readable after every binding and every Pic that made it are gone, and the same picture must get the same copy.
// Planted twin (run by hand at the review): a pool keyed by the Pic's address instead of its hash fails the "same copy after the drop" rows.
static std::vector<uint8_t> g_mem;  // a stand-in for guest memory
static uint32_t g_top = 0x1000, g_allocs = 0;
static uint32_t FakeMake(const Pic& p) {
  const uint32_t a = g_top, n = GuestPool::CopyBytes(p.res);
  if (g_mem.size() < a + n) g_mem.resize(a + n);
  std::memcpy(g_mem.data() + a, p.palette.data(), kPaletteBytes);
  std::memcpy(g_mem.data() + a + kPaletteBytes, p.pixels.data(), p.pixels.size());
  g_top += n, ++g_allocs;
  return a;
}
static bool CopyIs(uint32_t a, const Picture& p) {
  return std::memcmp(g_mem.data() + a, p.palette.data(), kPaletteBytes) == 0 &&
         std::memcmp(g_mem.data() + a + kPaletteBytes, p.pixels.data(), p.pixels.size()) == 0;
}
static void TestGuestPool() {
  GuestPool pool;
  const Picture pa = MakePicture(kHigh, 21), pb = MakePicture(kHigh, 22), pl = MakePicture(kLow, 23);
  uint32_t a = 0;
  {
    Registry reg;
    Side s;
    PutSide(s, kHigh, kHigh, 2, Ref(kHigh, pa));
    reg.Store(0x40010000, s, 7);
    a = pool.Of(*s.Get(kHigh, 2), FakeMake);
    CHECK(a != 0 && g_allocs == 1 && CopyIs(a, pa));
    Side copy;  // a block copy of the same superstar: the same copy
    PutSide(copy, kHigh, kHigh, 2, Ref(kHigh, pa));
    CHECK(pool.Of(*copy.Get(kHigh, 2), FakeMake) == a && g_allocs == 1);
    reg.Drop(0x40010000);  // the binding goes (FreeUnworn / a stale print / a clear), then every Pic with it
  }
  CHECK(CopyIs(a, pa));  // a layer object built from it still reads the picture
  const PicRef again = Ref(kHigh, pa);
  CHECK(pool.Of(*again, FakeMake) == a && g_allocs == 1);  // and the picture, put again, draws from the same copy
  const uint32_t b = pool.Of(*Ref(kHigh, pb), FakeMake), l = pool.Of(*Ref(kLow, pl), FakeMake);
  CHECK(b != a && l != a && l != b && g_allocs == 3 && CopyIs(b, pb) && CopyIs(l, pl) && CopyIs(a, pa));
  CHECK(pool.Size() == 3 && pool.Bytes() == 2ull * 66560 + 17408);  // the session's bound: distinct pictures x their copy
  auto miss = Ref(kHigh, pb);
  miss->missing = true;  // an index entry whose pool file was absent: no copy (the hooks draw the blank)
  Pic& m = *miss;
  CHECK(pool.Of(m, FakeMake) == 0 && g_allocs == 3);
  CHECK(pool.Of(*Ref(kHigh, MakePicture(kHigh, 24)), [](const Pic&) { return 0u; }) == 0 && pool.Size() == 3);  // guest heap full
}

static void TestSidecar() {
  Side s;
  PutSide(s, kHigh, kHigh, 2, Ref(kHigh, MakePicture(kHigh, 5)));
  PutSide(s, kHigh, kLow, 0, Ref(kLow, MakePicture(kLow, 6)));
  const uint64_t hash = 0x0123456789ABCDEFull;
  const std::string bytes = SerialiseIndex(s, hash);
  CHECK(bytes.size() == kFileHead + 2 * kEntryBytes);  // the index holds no pixels
  Side back;
  std::string why;
  CHECK(ParseIndex(bytes, hash, back, why));
  CHECK(back.owner == kHigh && back.pics.size() == 2);
  const Pic* h = back.Get(kHigh, 2);
  CHECK(h && h->sum == MakePicture(kHigh, 5).sum && h->header[0] == 6 && h->hash == s.Get(kHigh, 2)->hash && h->missing && h->Valid());
  CHECK(SerialiseIndex(back, hash) == bytes);
  // the planted twins
  CHECK(!ParseIndex(bytes, hash + 1, back, why) && why.find("another block") != std::string::npos);  // another block's sidecar
  CHECK(!ParseIndex(bytes.substr(0, bytes.size() - 1), hash, back, why));                         // one byte short
  CHECK(!ParseIndex(bytes + std::string(1, '\0'), hash, back, why));                              // one byte over
  std::string magic = bytes;
  magic[7] = '1';  // the old one-file format's magic
  CHECK(!ParseIndex(magic, hash, back, why));
  std::string count = bytes;
  count[20] = 3;  // a count past the entries
  CHECK(!ParseIndex(count, hash, back, why) && why == "truncated");
  Side shadow;  // an owner entry the block itself holds (high 1 of a high-owned block): it would hide the block's own picture
  shadow.owner = kHigh;
  shadow.pics[{uint8_t(kHigh), 1}] = Ref(kHigh, MakePicture(kHigh, 8));
  CHECK(!ParseIndex(SerialiseIndex(shadow, hash), hash, back, why) && why == "an entry the block holds");
  std::string badres = bytes;
  badres[kFileHead] = 2;
  CHECK(!ParseIndex(badres, hash, back, why));
  // a pool file: round trip; another picture's bytes and a damaged body are refused
  const Pic& hp = *s.Get(kHigh, 2);
  Pic pin;
  pin.res = kHigh, pin.hash = hp.hash;
  const std::string pb = SerialisePic(hp);
  CHECK(pb.size() == PicFileBytes(kHigh) && ParsePic(pb, pin, why) && pin.pixels == hp.pixels && pin.palette == hp.palette);
  std::string dam = pb;
  dam[dam.size() - 1] ^= 1;
  Pic pd;
  pd.res = kHigh, pd.hash = hp.hash, pd.missing = true;
  CHECK(!ParsePic(dam, pd, why) && pd.missing);
  // files: nothing written for an empty side; a written one reads back whole; another block's hash finds nothing
  const std::filesystem::path root = std::filesystem::temp_directory_path() / "logo_store_ext_test";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  CHECK(SaveSidecar(root, hash, Side{}, why) && !std::filesystem::exists(SidecarPath(root, hash)));
  CHECK(SaveSidecar(root, hash, s, why));
  CHECK(SidecarPath(root, hash).filename() == "0123456789ABCDEF.lgx");
  CHECK(LoadSidecar(root, hash, back, why) && back.pics.size() == 2 && why.empty());
  CHECK(back.Get(kHigh, 2) && !back.Get(kHigh, 2)->missing && back.Get(kHigh, 2)->pixels == MakePicture(kHigh, 5).pixels);
  CHECK(back.Get(kLow, 0) && back.Get(kLow, 0)->pixels == MakePicture(kLow, 6).pixels);
  CHECK(!LoadSidecar(root, hash ^ 1, back, why) && why == "no sidecar");
  std::filesystem::remove_all(root, ec);
}

static size_t CountFiles(const std::filesystem::path& dir) {
  std::error_code ec;
  size_t n = 0;
  for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) ++n;
  return n;
}
static std::string FileBytes(const std::filesystem::path& p) {
  std::string s;
  wwe2k14::seat_card::detail::ReadAll(p, s);
  return s;
}

// The pool (review decision, 2026-12-04): a picture is stored once whoever wears it; a re-save writes only the index; a missing or
// damaged picture leaves its entry in place, blank; a damaged index is refused whole. The twin for each is the old one-file format:
// two blocks wearing one picture wrote it twice, and a lost file lost every side entry of the block.
static void TestPool() {
  const std::filesystem::path root = std::filesystem::temp_directory_path() / "logo_store_ext_pool";
  const std::filesystem::path pics = root / "superstars" / "logos" / "pics";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::string why;
  const Picture shared = MakePicture(kHigh, 30), own = MakePicture(kHigh, 31), lo = MakePicture(kLow, 32);
  Picture shared_b = shared;  // another superstar wears the same picture under its own header and sum
  shared_b.header.assign(kHeaderBytes, 0x77);
  shared_b.sum = 0x0BADF00Du;
  Side a, b;
  PutSide(a, kHigh, kHigh, 2, Ref(kHigh, shared));
  PutSide(a, kHigh, kHigh, 3, Ref(kHigh, own));
  PutSide(b, kHigh, kHigh, 2, Ref(kHigh, shared_b));
  PutSide(b, kHigh, kLow, 0, Ref(kLow, lo));
  CHECK(a.Get(kHigh, 2)->hash == b.Get(kHigh, 2)->hash);
  const uint64_t ha = 0xA, ha2 = 0xA2, hb = 0xB;
  CHECK(SaveSidecar(root, ha, a, why) && SaveSidecar(root, hb, b, why));
  CHECK(CountFiles(pics) == 3);  // dedupe: the shared picture is one file
  CHECK(std::filesystem::file_size(SidecarPath(root, ha), ec) == kFileHead + 2 * kEntryBytes);
  // written once: the block changes (a layer moved: a new block hash), a re-save writes a new index and no picture
  const auto own_path = PicPath(root, a.Get(kHigh, 3)->hash);
  const auto stamp = std::filesystem::file_time_type::clock::now() - std::chrono::hours(48);
  std::filesystem::last_write_time(own_path, stamp, ec);
  CHECK(SaveSidecar(root, ha2, a, why));
  CHECK(CountFiles(pics) == 3 && std::filesystem::last_write_time(own_path, ec) == stamp);
  CHECK(std::filesystem::exists(SidecarPath(root, ha)) && std::filesystem::exists(SidecarPath(root, ha2)));  // the older index stays
  // each block reads back its own header and sum over the shared pixels
  Side back;
  CHECK(LoadSidecar(root, hb, back, why) && why.empty());
  const Pic* sb = back.Get(kHigh, 2);
  CHECK(sb && !sb->missing && sb->header[0] == 0x77 && sb->sum == 0x0BADF00Du && sb->pixels == shared.pixels);
  // a missing picture: the index still loads; that entry stays (blank, its sum and header kept), the others draw
  std::filesystem::remove(own_path, ec);
  Side miss;
  CHECK(LoadSidecar(root, ha, miss, why) && why.find("1 picture(s)") != std::string::npos);
  const Pic* m = miss.Get(kHigh, 3);
  CHECK(m && m->missing && m->Valid() && m->sum == own.sum && m->header[0] == own.header[0] && m->pixels == std::vector<uint8_t>(65536, 0));
  CHECK(miss.Get(kHigh, 2) && !miss.Get(kHigh, 2)->missing);
  CHECK(CountUsed(EmptyBlock().data(), &miss, kHigh) == 2);  // the index still holds the entry: FreeIndex does not hand its index out
  // re-saving that side keeps naming the picture and writes no blank under its name
  CHECK(SaveSidecar(root, ha, miss, why) && !std::filesystem::exists(own_path));
  CHECK(FileBytes(SidecarPath(root, ha)) == SerialiseIndex(a, ha));
  // the picture comes back (the player restores the file): the same index finds it again
  CHECK(SaveSidecar(root, ha, a, why) && std::filesystem::exists(own_path));
  CHECK(LoadSidecar(root, ha, miss, why) && why.empty() && !miss.Get(kHigh, 3)->missing);
  // a damaged picture (one pixel changed, same size) is refused as that picture: missing
  {
    std::string bytes = FileBytes(own_path);
    bytes[bytes.size() / 2] ^= 0x10;
    std::string err;
    CHECK(wwe2k14::seat_card::detail::WriteAtomic(own_path, bytes, &err));
  }
  CHECK(LoadSidecar(root, ha, miss, why) && miss.Get(kHigh, 3)->missing && why.find("damaged") != std::string::npos);
  // a damaged index (truncated) is refused whole: no side, the block's own logos untouched
  {
    std::string bytes = FileBytes(SidecarPath(root, hb));
    std::string err;
    CHECK(wwe2k14::seat_card::detail::WriteAtomic(SidecarPath(root, hb), bytes.substr(0, bytes.size() - 3), &err));
  }
  Side none;
  CHECK(!LoadSidecar(root, hb, none, why) && none.Empty() && why == "truncated");
  std::filesystem::remove_all(root, ec);
}

int main() {
  TestLayout();
  TestConsoleLimits();
  TestBeyond();
  TestPrints();
  TestRegistry();
  TestRebind();
  TestGuestPool();
  TestSidecar();
  TestPool();
  if (g_fail) {
    std::printf("logo_store_ext_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("logo_store_ext_test: all passed\n");
  return 0;
}
