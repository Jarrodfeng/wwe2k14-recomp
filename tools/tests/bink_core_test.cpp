// S112 BINKSERVE1: host unit of src\bink_core.h (the pure part of the game's-own-Bink decoder: the tron / stage-movie picks, the evtmov pac
// directory, the word swap, the pitched-plane copy and the planes -> RGBA through the game's movie matrix). 0 game runs.
// Planted twins: a chroma swap (cB / cR exchanged) must change the colour test; a pitch ignored must change the copy; an odd size and a
// short plane are refused; a header that is not "EPAC" lists nothing.
//   pwsh -NoProfile -File tools\tests\bink_core_test.ps1
#include "bink_core.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace bk = wwe2k14::bink;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const std::string& name, const std::string& detail = {}) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s %s\n", name.c_str(), detail.c_str());
}

static bk::Planes Solid(uint32_t w, uint32_t h, uint8_t y, uint8_t cb, uint8_t cr) {
  bk::Planes f;
  f.w = w, f.h = h;
  f.y.assign(size_t(w) * h, y), f.u.assign(size_t(w / 2) * (h / 2), cb), f.v.assign(f.u.size(), cr);
  return f;
}
static bool Near(int a, int b, int tol = 2) { return std::abs(a - b) <= tol; }

static void Rgba() {
  std::vector<uint8_t> o;
  Check(bk::ToRgba(Solid(4, 2, 235, 128, 128), o) && o.size() == 4 * 2 * 4, "rgba white size");
  Check(Near(o[0], 255) && Near(o[1], 255) && Near(o[2], 255) && o[3] == 255, "rgba white", std::to_string(o[0]) + "," + std::to_string(o[1]) + "," + std::to_string(o[2]));
  Check(bk::ToRgba(Solid(4, 2, 16, 128, 128), o) && Near(o[0], 0) && Near(o[1], 0) && Near(o[2], 0), "rgba black");
  // BT.601 limited red: Y 81, Cb 90, Cr 240 -> (255, 0, 0). The twin with cB / cR exchanged is blue-ish, not red.
  Check(bk::ToRgba(Solid(4, 2, 81, 90, 240), o) && Near(o[0], 255, 3) && Near(o[1], 0, 3) && Near(o[2], 0, 3), "rgba red (u = cB, v = cR)",
        std::to_string(o[0]) + "," + std::to_string(o[1]) + "," + std::to_string(o[2]));
  Check(bk::ToRgba(Solid(4, 2, 81, 240, 90), o) && !(Near(o[0], 255, 3) && Near(o[2], 0, 3)), "twin: chroma exchanged is not red");
  // per-pixel chroma: the chroma texel of pixel (x, y) is (x / 2, y / 2)
  bk::Planes f = Solid(4, 2, 128, 128, 128);
  f.v[1] = 240;  // the right 2x2 block red-shifted
  Check(bk::ToRgba(f, o) && o[0] == o[4] && o[8] > o[0] + 50 && o[8] == o[12] && o[16 + 8] == o[8], "rgba chroma blocks");
  // alpha passes through
  f = Solid(4, 2, 128, 128, 128);
  f.a.assign(8, 0), f.a[5] = 200;
  Check(bk::ToRgba(f, o) && o[3] == 0 && o[5 * 4 + 3] == 200, "rgba alpha");
  // refused: odd size, empty, short plane
  Check(!bk::ToRgba(Solid(3, 2, 128, 128, 128), o), "rgba odd width refused");
  Check(!bk::ToRgba(bk::Planes{}, o), "rgba empty refused");
  f = Solid(4, 2, 128, 128, 128);
  f.v.pop_back();
  Check(!bk::ToRgba(f, o), "rgba short plane refused");
  f = Solid(4, 2, 128, 128, 128);
  f.a.assign(3, 255);
  Check(!bk::ToRgba(f, o), "rgba short alpha refused");
}

static void Copy() {
  // 3 rows of 5 bytes at pitch 8; the padding bytes must not reach the tight copy
  std::vector<uint8_t> src(24, 0xEE), dst(15, 0);
  for (uint32_t r = 0; r < 3; ++r)
    for (uint32_t x = 0; x < 5; ++x) src[r * 8 + x] = uint8_t(r * 10 + x);
  bk::CopyRows(dst.data(), src.data(), 5, 3, 8);
  bool ok = true;
  for (uint32_t r = 0; r < 3; ++r)
    for (uint32_t x = 0; x < 5; ++x) ok = ok && dst[r * 5 + x] == uint8_t(r * 10 + x);
  Check(ok, "copy pitched rows");
  std::vector<uint8_t> twin(15, 0);
  bk::CopyRows(twin.data(), src.data(), 5, 3, 5);  // twin: the pitch ignored reads the padding
  Check(twin != dst, "twin: pitch ignored differs");
  bk::Planes f = Solid(4, 2, 20, 128, 128);
  f.y[0] = 100;
  Check(Near(int(bk::MeanLuma(f) * 8 + 0.5), 20 * 7 + 100, 0), "mean luma");
  // the self-test's "Bink wrote nothing" test: our plane buffers start zeroed (SystemHeapAlloc), a decoded black is Y 16
  Check(bk::NoPicture(Solid(4, 2, 0, 0, 0)), "no picture: an all-zero Y plane");
  Check(!bk::NoPicture(Solid(4, 2, 16, 128, 128)), "twin: a decoded black frame is a picture");
  f = Solid(4, 2, 0, 0, 0);
  f.y[7] = 1;
  Check(!bk::NoPicture(f), "twin: one written luma byte is a picture");
  Check(bk::NoPicture(bk::Planes{}), "no picture: empty");
}

static void Trons() {
  const std::vector<std::string> names = {"343.bik2", "12.BIK2", "343.mp4", "abc.bik2", "7.bik", "12a.bik2", "500.Bik2"};
  const std::set<int> t = bk::TronNumbers(names);
  Check(t == std::set<int>{12, 343, 500}, "tron numbers", std::to_string(t.size()));
  Check(bk::PickTron(t, -1) == 12, "pick lowest");
  Check(bk::PickTron(t, 343) == 343, "pick asked");
  Check(bk::PickTron(t, 5) == -1, "pick missing");
  Check(bk::PickTron({}, -1) == -1, "pick none");
  Check(bk::TronPath(343) == "GAME:\\movies\\titantron\\343.bik2", "tron path");
  Check(bk::MediaPacPath(bk::kMediaPacs[2]) == "game:\\pac\\evt\\evtmov2_2.pac", "media pac path");
}

static void Put32(std::vector<uint8_t>& b, size_t o, uint32_t v) { std::memcpy(&b[o], &v, 4); }

static void Media() {
  // a synthetic pac header: group "MOV " with 2 records, group "MVSW" with 1, then a non-'M' byte ends the list
  std::vector<uint8_t> hd(bk::kMediaDirBytes, 0);
  std::memcpy(hd.data(), "EPAC", 4);
  size_t p = 0x800;
  std::memcpy(&hd[p], "MOV ", 4), Put32(hd, p + 4, 6), p += 12;
  std::memcpy(&hd[p], "M005", 4), Put32(hd, p + 4, 3), p += 12;
  std::memcpy(&hd[p], "M007", 4), Put32(hd, p + 4, 10), p += 12;
  std::memcpy(&hd[p], "MVSW", 4), Put32(hd, p + 4, 3), p += 12;
  std::memcpy(&hd[p], "M001", 4), Put32(hd, p + 4, 0), p += 12;
  std::vector<bk::MediaEntry> list;
  bk::ParseMediaDir(hd.data(), hd.size(), "game:\\pac\\evt\\evtmov.pac", list);
  Check(list.size() == 3, "media count", std::to_string(list.size()));
  if (list.size() == 3) {
    Check(bk::MediaStem(list[0]) == "MOV_M005" && list[0].offset == 0x4000 + 3 * 2048, "media first");
    Check(bk::MediaStem(list[1]) == "MOV_M007" && list[1].offset == 0x4000 + 10 * 2048, "media second");
    Check(bk::MediaStem(list[2]) == "MVSW_M001" && list[2].offset == 0x4000 && list[2].pac == "game:\\pac\\evt\\evtmov.pac", "media group two");
  }
  Check(bk::PickMedia(list, "") == 0, "pick media first");
  Check(bk::PickMedia(list, "MVSW_M001") == 2, "pick media asked");
  Check(bk::PickMedia(list, "MOVT_M001") == -1, "pick media missing");
  Check(bk::PickMedia({}, "") == -1, "pick media none");
  std::vector<bk::MediaEntry> none;
  hd[0] = 'X';
  bk::ParseMediaDir(hd.data(), hd.size(), "x", none);
  Check(none.empty(), "media: not EPAC lists nothing");
  const uint8_t src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  uint8_t dst[8] = {};
  bk::SwapWords(src, dst, 8);
  Check(dst[0] == 4 && dst[1] == 3 && dst[2] == 2 && dst[3] == 1 && dst[4] == 8 && dst[7] == 5, "swap words");
  Check(bk::IsBinkTag("KB2j") && bk::IsBinkTag("BIKi") && !bk::IsBinkTag("RIFF"), "bink tag");
}

int main() {
  Rgba();
  Copy();
  Trons();
  Media();
  std::printf("bink_core_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
