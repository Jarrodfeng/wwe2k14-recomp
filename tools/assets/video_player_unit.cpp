// S112 R100MOVIE review: host unit of the PC TRONS / viewer player (src\assets\view\video_player.cpp, Media Foundation NV12 -> YuvaToRgba).
// Two modes:
//   video_player_unit.exe --write-yuv W H FILE   writes 15 frames of raw yuv420p: four flat quadrants with known (Y, Cb, Cr)
//   video_player_unit.exe CLIP.mp4 ...           plays each clip (the H.264 encode of such a file) through view::VideoPlayer and checks
//                                                pixels against the game's movie matrix (rdr_scene::rf::c::YuvaToRgba of the known YUV)
// The points: each quadrant's centre (the matrix), the top rows (the chroma plane's start) and a row 6 pixels above the horizontal split
// (a chroma plane read from the wrong row moves the split: S112 review, the decoder's padded 1920x1088 / 656x368 output after its first
// sample, MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED). The build script makes the clips with ffmpeg (tools\assets\video_player_unit.ps1).
#include "video_player.h"
#include "renderer_scene/yuv_rgba.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

// TL, TR, BL, BR (Y, Cb, Cr): red, green, blue, cyan in the game's matrix
constexpr int kQuad[4][3] = {{81, 90, 240}, {145, 54, 34}, {41, 240, 110}, {170, 166, 16}};

int QuadAt(int x, int y, int w, int h) { return (x >= w / 2 ? 1 : 0) + (y >= h / 2 ? 2 : 0); }

bool WriteYuv(int w, int h, const char* path) {
  const int cw = (w + 1) / 2, ch = (h + 1) / 2;
  std::vector<uint8_t> frame(size_t(w) * h + 2 * size_t(cw) * ch);
  uint8_t* y = frame.data();
  uint8_t* u = y + size_t(w) * h;
  uint8_t* v = u + size_t(cw) * ch;
  for (int r = 0; r < h; ++r)
    for (int c = 0; c < w; ++c) y[size_t(r) * w + c] = uint8_t(kQuad[QuadAt(c, r, w, h)][0]);
  for (int r = 0; r < ch; ++r)
    for (int c = 0; c < cw; ++c) {
      const int q = QuadAt(2 * c, 2 * r, w, h);
      u[size_t(r) * cw + c] = uint8_t(kQuad[q][1]), v[size_t(r) * cw + c] = uint8_t(kQuad[q][2]);
    }
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  for (int i = 0; i < 15; ++i) std::fwrite(frame.data(), 1, frame.size(), f);
  return std::fclose(f) == 0;
}

std::vector<uint8_t> Want(int q) {
  uint8_t yv = uint8_t(kQuad[q][0]), cb = uint8_t(kQuad[q][1]), cr = uint8_t(kQuad[q][2]);
  rdr_scene::rf::c::YuvPlanes p;
  p.w = 1, p.h = 1, p.y = &yv, p.y_pitch = 1, p.cb = &cb, p.cb_pitch = 1, p.cr = &cr, p.cr_pitch = 1;
  std::vector<uint8_t> out;
  rdr_scene::rf::c::YuvaToRgba(p, out);
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 5 && std::string(argv[1]) == "--write-yuv") return WriteYuv(std::atoi(argv[2]), std::atoi(argv[3]), argv[4]) ? 0 : 1;
  if (argc < 2) return std::printf("usage: video_player_unit --write-yuv W H FILE | CLIP.mp4 ...\n"), 2;
  int fails = 0;
  for (int a = 1; a < argc; ++a) {
    view::VideoPlayer vp;
    std::string err;
    view::VideoFrame f;
    if (!vp.Open(argv[a], err) || !vp.FrameAt(0.2, f, err)) {
      std::printf("FAIL %s: %s\n", argv[a], err.c_str());
      ++fails;
      continue;
    }
    const int pts[][2] = {{f.w / 4, f.h / 4}, {f.w * 3 / 4, f.h / 4}, {f.w / 4, f.h * 3 / 4}, {f.w * 3 / 4, f.h * 3 / 4},
                          {f.w / 4, 1}, {f.w * 3 / 4, 2}, {f.w / 4, f.h / 2 - 6}, {f.w * 3 / 4, f.h / 2 - 6}};
    int worst = 0;
    for (const auto& pt : pts) {
      const int q = QuadAt(pt[0], pt[1], f.w, f.h);
      const std::vector<uint8_t> want = Want(q);
      const uint8_t* g = &f.rgba[(size_t(pt[1]) * f.w + pt[0]) * 4];
      int d = 0;
      for (int c = 0; c < 3; ++c) d = std::max(d, std::abs(int(g[c]) - int(want[c])));
      worst = std::max(worst, d);
      if (d > 3)
        std::printf("  %s at %d,%d: got %d %d %d, the game's matrix gives %d %d %d\n", argv[a], pt[0], pt[1], g[0], g[1], g[2], want[0], want[1], want[2]);
    }
    const bool ok = worst <= 3;  // H.264 at qp 4 over flat areas
    std::printf("%s %s: %dx%d, worst channel difference %d\n", ok ? "PASS" : "FAIL", argv[a], f.w, f.h, worst);
    fails += !ok;
  }
  std::printf("video_player_unit: %d clip(s) failed\n", fails);
  return fails ? 1 : 0;
}
