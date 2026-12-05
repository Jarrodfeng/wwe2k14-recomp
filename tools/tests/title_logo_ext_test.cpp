// S112 LOGOTITLE: the unit for src\title_logo_ext_core.h (a created title's custom logos past 2 high / 8 low) and the Layout parameter of
// src\logo_store_ext_core.h. 0 game runs.
//   pwsh -NoProfile -File tools\tests\title_logo_ext_test.ps1
// Planted twins: a title within the console's rule (no plan), the block written by this file against the game's own loop (sub_83342020
// +0x15C..+0x240) for every plan with an empty side, a title index read with the Create a Superstar layout (refused), a stamp in a byte a
// header reader takes (refused by the layout check).
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "title_logo_ext_core.h"

using namespace wwe2k14::title_logo_ext;

static int g_fail = 0;
#define CHECK(c)                                                                  \
  do {                                                                            \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), ++g_fail;   \
  } while (0)

struct Picture {
  std::vector<uint8_t> palette, pixels;
};
static Picture MakePicture(Res r, uint8_t seed) {
  Picture p;
  p.palette.assign(lse::kPaletteBytes, uint8_t(seed + 1));
  p.pixels.assign(lse::PixelBytes(r), uint8_t(seed + 2));
  return p;
}
static std::vector<uint8_t> EmptyBlock() { return std::vector<uint8_t>(kBlockBytes, 0); }

// The game's save loop, as the listing writes it: table entries j < mode (r21 = the mode word, 0x83342158), 65535 skipped (+0x164); header
// j (r30 += 12 every entry), the palette and pixels of the u-th used entry (r26 / r24 / r23 move only for a used one, 0x83342228).
static void GameLoop(uint8_t* b, uint32_t mode, const std::vector<std::pair<uint16_t, const Picture*>>& table) {
  uint32_t u = 0;
  for (uint32_t j = 0; j < mode && j < table.size(); ++j) {
    if (table[j].first == 0xFFFF) continue;
    uint8_t* h = b + 12 * j;
    h[0] = 1;
    h[8] = uint8_t(table[j].first & 0x7FFF);
    h[9] = uint8_t(mode);
    std::memcpy(b + 96 + 1024 * u, table[j].second->palette.data(), 1024);
    if (mode == 2) std::memcpy(b + 8288 + 65536 * u, table[j].second->pixels.data(), 65536);
    if (mode == 8) std::memcpy(b + 8288 + 16384 * u, table[j].second->pixels.data(), 16384);
    ++u;
  }
}

static Part P(uint32_t slot, uint16_t idx, Res r, bool loaded = false) {
  Part p;
  p.slot = slot, p.idx = idx, p.res = r, p.loaded = loaded;
  return p;
}

static void TestLayout() {
  CHECK(kBlockBytes == 139360u);
  CHECK(TitlePaletteAt(0) == 96 && TitlePaletteAt(7) == 96 + 7 * 1024);
  CHECK(TitlePixelsAt(kLow, 1) == 8288 + 16384 && TitlePixelsAt(kHigh, 1) == 8288 + 65536);
  CHECK(ModeOf(kHigh) == 2 && ModeOf(kLow) == 8 && TitleCap(kHigh) == 2 && TitleCap(kLow) == 8);
  // the stamp lies in no byte a header reader takes (+0 used, +8 position, +9 mode of each entry)
  for (uint32_t e = 0; e < kHeadEntries; ++e)
    for (uint32_t off : {0u, 8u, 9u}) CHECK(!(12 * e + off >= kStampAt && 12 * e + off < kStampAt + 4));
  CHECK(ResOfWidth(128) == kLow && ResOfWidth(256) == kHigh && ResOfWidth(64) == kHigh);
  uint8_t t[20];
  std::memset(t, 0xAA, sizeof t);
  WriteTgaHeader(t, kLow);
  // sub_8333F688 +0x140..+0x16C: memset 18, [16] = 8, u16 [14] = edge, [7] = 32, u16 [5] = 256, [1] = 1, [2] = 1, u16 [12] = edge
  const uint8_t want[18] = {0, 1, 1, 0, 0, 1, 0, 32, 0, 0, 0, 0, 0, 128, 0, 128, 8, 0};
  CHECK(std::memcmp(t, want, 18) == 0);
  WriteTgaHeader(t, kHigh);
  CHECK(t[12] == 1 && t[13] == 0 && t[14] == 1 && t[15] == 0);
}

static void TestConsoleRule() {
  CHECK(MakePlan({}, 0).console);
  CHECK(MakePlan({P(0, 3, kHigh), P(4, 5, kHigh)}, 2).console);  // two 256x256
  std::vector<Part> eight;
  for (uint32_t i = 0; i < 8; ++i) eight.push_back(P(i, uint16_t(i), kLow));
  CHECK(MakePlan(eight, 8).console);                                 // eight 128x128
  CHECK(!MakePlan({P(0, 1, kHigh), P(1, 2, kHigh), P(2, 3, kHigh)}, 2).console);  // a third 256x256
  CHECK(!MakePlan({P(0, 1, kHigh), P(1, 2, kLow)}, 2).console);     // mixed
  CHECK(!MakePlan({P(0, 1, kHigh)}, 8).console);                    // the mode word names the other resolution: the game's loop would size it wrong
  CHECK(!MakePlan({P(0, 9, kLow, true)}, 8).console);               // a loaded part numbered past the manager's 8 words
  CHECK(MakePlan({P(0, 7, kLow, true)}, 8).console);
  // a part with no picture (a loaded part numbered past the block's count when its sidecar is gone: the manager's word is 0) is not the
  // console's: the game's loop would copy from guest 0 + 20 (sub_83342020 +0x188 / +0x1C4); the plan writes it as a blank instead
  Part nopic = P(3, 3, kLow, true);
  nopic.pic = false;
  CHECK(!MakePlan({P(0, 0, kLow, true), P(1, 1, kLow, true), P(2, 2, kLow, true), nopic}, 8).console);
  CHECK(MakePlan({P(0, 0, kLow, true), P(1, 1, kLow, true), P(2, 2, kLow, true), P(3, 3, kLow, true)}, 8).console);
}

static void TestPlan() {
  // 3 high, 2 low: owner high (min(3,2) = 2 vs min(2,8) = 2: a tie goes high), high parts first in slot order, block 2
  Plan pl = MakePlan({P(0, 1, kLow), P(2, 4, kHigh), P(5, 6, kHigh), P(7, 8, kLow), P(9, 10, kHigh)}, 2);
  CHECK(!pl.console && pl.owner == int(kHigh) && pl.block == 2 && pl.placed.size() == 5);
  if (pl.placed.size() == 5) {
    CHECK(pl.placed[0].part.slot == 2 && pl.placed[0].pos == 0);
    CHECK(pl.placed[1].part.slot == 5 && pl.placed[2].part.slot == 9);
    CHECK(pl.placed[3].part.slot == 0 && pl.placed[4].part.slot == 7 && pl.placed[4].pos == 4);
  }
  // 1 high, 3 low: owner low (3 > 1), block 3
  pl = MakePlan({P(0, 1, kHigh), P(1, 2, kLow), P(2, 3, kLow), P(3, 4, kLow)}, 2);
  CHECK(pl.owner == int(kLow) && pl.block == 3 && pl.placed.back().part.res == kHigh && pl.placed.back().pos == 3);
  // 12 low: block 8, positions 8..11 in the side
  std::vector<Part> twelve;
  for (uint32_t i = 0; i < 12; ++i) twelve.push_back(P(i, uint16_t(i), kLow));
  pl = MakePlan(twelve, 8);
  CHECK(pl.owner == int(kLow) && pl.block == 8 && pl.placed.size() == 12 && pl.placed[11].pos == 11);
}

// Every plan whose side is empty writes the block the game's own loop writes for the same table.
static void TestTwin() {
  const Picture h0 = MakePicture(kHigh, 10), h1 = MakePicture(kHigh, 20);
  // two 256x256 with the mode word stale (8): the plan renumbers nothing new and writes the console's block for mode 2
  Plan pl = MakePlan({P(1, 3, kHigh), P(4, 5, kHigh)}, 8);
  CHECK(!pl.console && pl.block == 2);
  auto a = EmptyBlock(), g = EmptyBlock();
  const Picture* pics[] = {&h0, &h1};
  for (const Placed& p : pl.placed) WriteTitleEntry(a.data(), p.pos, p.part.idx, Res(pl.owner), pics[p.pos]->palette.data(), pics[p.pos]->pixels.data());
  GameLoop(g.data(), 2, {{3, &h0}, {5, &h1}});
  CHECK(a == g);
  // eight 128x128, one loaded as position 9 (past the manager's words): the block is the game's for mode 8
  std::vector<Part> parts;
  std::vector<Picture> lows;
  for (uint32_t i = 0; i < 8; ++i) parts.push_back(P(i, uint16_t(i == 3 ? 9 : i), kLow, i == 3)), lows.push_back(MakePicture(kLow, uint8_t(i)));
  pl = MakePlan(parts, 8);
  CHECK(!pl.console && pl.block == 8);
  auto a2 = EmptyBlock(), g2 = EmptyBlock();
  std::vector<std::pair<uint16_t, const Picture*>> table;
  for (const Placed& p : pl.placed) {
    WriteTitleEntry(a2.data(), p.pos, p.part.idx, kLow, lows[p.part.slot].palette.data(), lows[p.part.slot].pixels.data());
    table.push_back({p.part.idx, &lows[p.part.slot]});
  }
  GameLoop(g2.data(), 8, table);
  CHECK(a2 == g2);
}

static lse::Side SideOf(Res owner, std::vector<std::pair<Res, uint32_t>> entries, uint8_t seed) {
  static const std::array<uint8_t, lse::kHeaderBytes> no_header{};
  lse::Side s;
  s.owner = int(owner);
  for (auto [r, k] : entries) {
    const Picture p = MakePicture(r, uint8_t(seed + k));
    lse::PutSide(s, int(owner), r, k, lse::MakePic(r, 0, no_header.data(), p.palette.data(), p.pixels.data()));
  }
  return s;
}

static void TestStamp() {
  const lse::Side a = SideOf(kHigh, {{kHigh, 2}, {kLow, 3}}, 1), b = SideOf(kHigh, {{kHigh, 2}, {kLow, 3}}, 50);
  CHECK(SideStamp(a) != 0 && SideStamp(a) == SideStamp(SideOf(kHigh, {{kHigh, 2}, {kLow, 3}}, 1)));
  CHECK(SideStamp(a) != SideStamp(b));
  // two titles whose block bytes are equal and whose sides differ get two names once stamped
  auto x = EmptyBlock(), y = EmptyBlock();
  CHECK(BlockHash(x.data()) == BlockHash(y.data()));
  lse::PutBe32(x.data() + kStampAt, SideStamp(a));
  lse::PutBe32(y.data() + kStampAt, SideStamp(b));
  CHECK(BlockHash(x.data()) != BlockHash(y.data()));
  CHECK(SideExtent(a, 2) == 4 && SideExtent(lse::Side{}, 2) == 2);
}

static void TestSidecarLayout() {
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() /
                        ("title_logo_ext_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root);
  // the Create a Superstar default is unchanged
  CHECK(lse::SidecarPath(root, 0x1234) == root / "superstars" / "logos" / "0000000000001234.lgx");
  CHECK(lse::SidecarPath(root, 0x1234, kTitleLayout) == root / "titles" / "logos" / "0000000000001234.lgx");
  // 12 low: the side holds low positions 8..11 (owner low): a title entry the Create a Superstar layout would call the block's (k < 10)
  const lse::Side s = SideOf(kLow, {{kLow, 8}, {kLow, 9}, {kLow, 10}, {kLow, 11}, {kHigh, 12}}, 7);
  std::string why;
  CHECK(lse::SaveSidecar(root, 0xABCDEF, s, why, kTitleLayout));
  CHECK(fs::exists(root / "titles" / "logos" / "0000000000ABCDEF.lgx"));
  lse::Side back;
  CHECK(lse::LoadSidecar(root, 0xABCDEF, back, why, kTitleLayout) && why.empty());
  CHECK(back.owner == int(kLow) && back.pics.size() == 5);
  for (const auto& [key, p] : s.pics) {
    const lse::Pic* q = back.Get(Res(key.first), key.second);
    CHECK(q && !q->missing && q->palette == p->palette && q->pixels == p->pixels);
  }
  // the twin: the same index parsed with the superstar layout is refused (low 8 and 9 are inside a 10-entry bank)
  std::string bytes;
  CHECK(wwe2k14::seat_card::detail::ReadAll(root / "titles" / "logos" / "0000000000ABCDEF.lgx", bytes));
  lse::Side wrong;
  std::string why2;
  CHECK(!lse::ParseIndex(bytes, 0xABCDEF, wrong, why2) && why2 == "an entry the block holds");
  CHECK(lse::ParseIndex(bytes, 0xABCDEF, wrong, why2, kTitleLayout));
  // a title index is not found under the superstar folder
  lse::Side none;
  CHECK(!lse::LoadSidecar(root, 0xABCDEF, none, why) && why == "no sidecar");
  // an entry the title block holds (owner low, low 7) is refused with the title layout
  const lse::Side bad = SideOf(kLow, {{kLow, 7}}, 3);
  CHECK(!lse::ParseIndex(lse::SerialiseIndex(bad, 0x77), 0x77, wrong, why2, kTitleLayout) && why2 == "an entry the block holds");
  std::error_code ec;
  fs::remove_all(root, ec);
}

int main() {
  TestLayout();
  TestConsoleRule();
  TestPlan();
  TestTwin();
  TestStamp();
  TestSidecarLayout();
  if (g_fail) {
    std::printf("title_logo_ext_test: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("title_logo_ext_test: all passed\n");
  return 0;
}
