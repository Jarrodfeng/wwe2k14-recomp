// S112 ARENALOGO: the unit for src\arena_logo_ext_core.h (Create an Arena's Paint Tool logos past 2 high / 8 low) with the arena Layout
// of src\logo_store_ext_core.h. 0 game runs.
//   pwsh -NoProfile -File tools\tests\arena_logo_ext_test.ps1
// Planted twins: a tag the game's reader would take as a store number (every block number 0..9 and 0xFFFF must not be a tag), a side
// index inside the store's 8 (refused by the arena layout's index check), two pictures whose home index collides (they must get two
// indexes), a page byte whose r21 is a store number; (review) a stock record of another kind holding a sentinel number, and a record of
// another part / layer holding one (neither may take the tag); a picture another session already indexed (it keeps its tag, and a new
// picture whose home it holds gets another index).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "arena_logo_ext_core.h"

using namespace wwe2k14::arena_logo_ext;

static int g_fail = 0;
#define CHECK(c)                                                                  \
  do {                                                                            \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), ++g_fail;   \
  } while (0)

struct Picture {
  std::vector<uint8_t> palette, pixels;
};
static Picture MakePicture(Res r, uint32_t seed) {
  Picture p;
  p.palette.assign(lse::kPaletteBytes, uint8_t(seed + 1));
  p.pixels.assign(lse::PixelBytes(r), uint8_t(seed * 7 + 2));
  p.pixels[0] = uint8_t(seed >> 8);
  return p;
}
static lse::PicRef PicOf(Res r, uint32_t k, const Picture& p) {
  const auto h = DescHeader(r, k, 3, true);
  return lse::MakePic(r, 0, h.data(), p.palette.data(), p.pixels.data());
}
static uint64_t HashOf(Res r, const Picture& p) { return lse::PicHash(r, p.palette.data(), p.pixels.data()); }

static void TestLayout() {
  CHECK(kStoreBytes == 139328u && kStoreAt + kStoreBytes == kWorkBytes);
  CHECK(ArenaPaletteAt(1) == 64 + 1024 && ArenaPixelsAt(kLow, 1) == 8256 + 16384 && ArenaPixelsAt(kHigh, 1) == 8256 + 65536);
  // sub_822AFAF8 addresses palette i at W + 487500 + 1024 i and pixels at W + 495692 + (i << 14 / << 16)
  CHECK(kStoreAt + ArenaPaletteAt(0) == 487500u && kStoreAt + ArenaPixelsAt(kLow, 0) == 495692u);
  CHECK(ArenaCap(kHigh) == 2 && ArenaCap(kLow) == 8);
  Res r = kHigh;
  CHECK(ResOfEdges(128, 128, r) && r == kLow);
  CHECK(ResOfEdges(256, 256, r) && r == kHigh);
  CHECK(!ResOfEdges(128, 256, r) && !ResOfEdges(64, 64, r));
}

static void TestTags() {
  // every number the game's reader takes (0..9) and the empty number is not a tag
  for (uint32_t v = 0; v < kGameLimit; ++v) CHECK(!IsTag(v));
  CHECK(!IsTag(kNoPicture));
  for (Res r : {kLow, kHigh})
    for (uint32_t k : {kSideFirst, kSideFirst + 1, kSideFirst + kSideSpan / 2, kSideFirst + kSideSpan - 1}) {
      const uint16_t t = Tag(r, k);
      CHECK(IsTag(t) && TagRes(t) == r && TagIndex(t) == k);
      CHECK(t >= kGameLimit && t != kNoPicture);
    }
  CHECK(Tag(kLow, kSideFirst) != Tag(kHigh, kSideFirst));
  // indexes outside the side's range are not tags (the store's own, and past the span)
  CHECK(!IsTag(kTagBit | 3) && !IsTag(kTagBit | (kSideFirst + kSideSpan)));
  // the page byte: r21 = it for a 128 x 128 pick, it - 8 for a 256 x 256 one (either check, either byte) is a sentinel, never a number
  for (Res r : {kLow, kHigh}) {
    const uint8_t b = PageByte(r);
    CHECK(IsSentinel(b) && IsSentinel(uint8_t(b - 8)));
    CHECK(b >= kGameLimit && uint8_t(b - 8) >= kGameLimit);
  }
  for (uint32_t v = 0; v < kGameLimit; ++v) CHECK(!IsSentinel(v));
}

static void TestSideIndex() {
  lse::Side s;
  const Picture a = MakePicture(kLow, 1), b = MakePicture(kLow, 2), h = MakePicture(kHigh, 1);
  const uint64_t ha = HashOf(kLow, a);
  const int32_t ka = SideIndex(s, kLow, ha);
  CHECK(ka == int32_t(kSideFirst + ha % kSideSpan));
  lse::PutSide(s, -1, kLow, uint32_t(ka), PicOf(kLow, uint32_t(ka), a));
  // the same picture answers its own entry
  CHECK(SideIndex(s, kLow, ha) == ka);
  // a picture whose home index another picture holds takes the next free one (planted: b's home is taken by a copy of a's)
  const uint64_t hb = HashOf(kLow, b);
  const uint32_t home_b = kSideFirst + uint32_t(hb % kSideSpan);
  lse::PutSide(s, -1, kLow, home_b, PicOf(kLow, home_b, a));
  const int32_t kb = SideIndex(s, kLow, hb);
  CHECK(kb >= int32_t(kSideFirst) && uint32_t(kb) != home_b && !s.Get(kLow, uint32_t(kb)));
  // the high bank is its own: the same index is free there
  const uint64_t hh = HashOf(kHigh, h);
  CHECK(SideIndex(s, kHigh, hh) == int32_t(kSideFirst + hh % kSideSpan));
  // every side index is a tag index
  CHECK(IsTag(Tag(kLow, uint32_t(kb))));
}

// sub_822AF910's walk: the LAST record of the part id + layer takes r21's low byte; only it, and only as a Paint Tool record, takes the tag.
static void TestNumberedRecord() {
  std::vector<uint8_t> recs(size_t(kRecords) * kRecordBytes, 0xFF);
  auto rec = [&](uint32_t j) { return recs.data() + size_t(kRecordBytes) * j; };
  auto set = [&](uint32_t j, uint8_t id, uint8_t layer, uint8_t kind, uint16_t number) {
    uint8_t* r = rec(j);
    r[0] = id, r[1] = layer, r[kRecordKind] = kind;
    r[kRecordNumber] = uint8_t(number >> 8), r[kRecordNumber + 1] = uint8_t(number);
  };
  set(3, 7, 2, uint8_t(kKindPaint), 0x00F0);   // an older record of the same part + layer (the walk keeps the last)
  set(9, 7, 2, uint8_t(kKindPaint), 0x00F0);   // the record the put numbered
  set(4, 5, 0, 20, 0x00E8);                   // planted: a kind-20 stock logo whose own number is a sentinel (TEXP kind 20: 239 entries)
  set(5, 7, 3, uint8_t(kKindPaint), 0x00F8);  // planted: another layer of the same part
  set(6, 8, 2, uint8_t(kKindPaint), 0x00F0);  // planted: another part, the same layer
  CHECK(NumberedRecord(recs.data(), 7, 2) == 9);
  CHECK(NumberedRecord(recs.data(), 7, 0x102) == 9);  // the game compares the layer as a byte
  CHECK(NumberedRecord(recs.data(), 0x107, 2) == -1);  // and the part id as a word against the byte: no record matches past 255
  CHECK(NumberedRecord(recs.data(), 12, 0) == -1);
  CHECK(TakesTag(rec(9)));
  CHECK(!TakesTag(rec(4)));  // a stock record keeps its number whatever it is
  set(9, 7, 2, uint8_t(kKindPaint), 3);
  CHECK(!TakesTag(rec(9)));  // a store number is the game's
  set(9, 7, 2, uint8_t(kKindPaint), Tag(kHigh, 40));
  CHECK(!TakesTag(rec(9)));  // a tag already set stays
}

// One index for every arena: two sessions / arenas that never saw each other's edits still give one picture one tag and two pictures two.
static void TestOneIndex() {
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() /
                        ("arena_logo_ext_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root);
  CHECK(lse::SidecarPath(root, kIndexKey, kArenaLayout) == root / "arenas" / "logos" / "4152454E414C4F47.lgx");
  std::string why;
  // session 1, arena A: two side pictures, the index written
  const Picture a = MakePicture(kHigh, 11), b = MakePicture(kHigh, 12), c = MakePicture(kHigh, 13);
  lse::Side s1;
  CHECK(!lse::LoadSidecar(root, kIndexKey, s1, why, kArenaLayout) && why == "no sidecar");
  for (const Picture* p : {&a, &b}) {
    const int32_t k = SideIndex(s1, kHigh, HashOf(kHigh, *p));
    CHECK(k >= int32_t(kSideFirst));
    lse::PutSide(s1, -1, kHigh, uint32_t(k), PicOf(kHigh, uint32_t(k), *p));
  }
  CHECK(lse::SaveSidecar(root, kIndexKey, s1, why, kArenaLayout));
  const int32_t ka = SideIndex(s1, kHigh, HashOf(kHigh, a)), kb = SideIndex(s1, kHigh, HashOf(kHigh, b));
  // session 2, arena B (any store bytes): reads the same index; B reuses picture b (same tag) and adds c, whose home a holds (planted)
  lse::Side s2;
  CHECK(lse::LoadSidecar(root, kIndexKey, s2, why, kArenaLayout) && why.empty() && s2.pics.size() == 2);
  CHECK(SideIndex(s2, kHigh, HashOf(kHigh, b)) == kb);
  const uint32_t home_c = kSideFirst + uint32_t(HashOf(kHigh, c) % kSideSpan);
  if (home_c != uint32_t(ka)) {
    // move a to c's home in a copy of the index, so the planted collision always happens
    lse::Side s3;
    lse::PutSide(s3, -1, kHigh, home_c, PicOf(kHigh, home_c, a));
    const int32_t kc3 = SideIndex(s3, kHigh, HashOf(kHigh, c));
    CHECK(kc3 >= int32_t(kSideFirst) && uint32_t(kc3) != home_c);
  }
  const int32_t kc = SideIndex(s2, kHigh, HashOf(kHigh, c));
  CHECK(kc >= int32_t(kSideFirst) && kc != ka && kc != kb);
  lse::PutSide(s2, -1, kHigh, uint32_t(kc), PicOf(kHigh, uint32_t(kc), c));
  CHECK(lse::SaveSidecar(root, kIndexKey, s2, why, kArenaLayout));
  // session 3: every tag still names the picture it was given
  lse::Side s4;
  CHECK(lse::LoadSidecar(root, kIndexKey, s4, why, kArenaLayout) && why.empty() && s4.pics.size() == 3);
  const lse::Pic* pa = s4.Get(kHigh, uint32_t(ka));
  const lse::Pic* pb = s4.Get(kHigh, uint32_t(kb));
  const lse::Pic* pc = s4.Get(kHigh, uint32_t(kc));
  CHECK(pa && !pa->missing && pa->pixels == a.pixels && pa->palette == a.palette);
  CHECK(pb && !pb->missing && pb->pixels == b.pixels);
  CHECK(pc && !pc->missing && pc->pixels == c.pixels);
  // the twin: a side entry inside the store's 8 (low 3) is refused by the arena layout (it would hide the store's own)
  lse::Side bad;
  lse::PutSide(bad, -1, kLow, 3, PicOf(kLow, 3, MakePicture(kLow, 1)));
  lse::Side wrong;
  std::string why2;
  CHECK(!lse::ParseIndex(lse::SerialiseIndex(bad, kIndexKey), kIndexKey, wrong, why2, kArenaLayout) && why2 == "an entry the block holds");
  // the arena index is not under the superstar or title folders
  lse::Side none;
  CHECK(!lse::LoadSidecar(root, kIndexKey, none, why) && why == "no sidecar");
  std::error_code ec;
  fs::remove_all(root, ec);
}

int main() {
  TestLayout();
  TestTags();
  TestSideIndex();
  TestNumberedRecord();
  TestOneIndex();
  if (g_fail) {
    std::printf("arena_logo_ext_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("arena_logo_ext_test: all passed\n");
  return 0;
}
