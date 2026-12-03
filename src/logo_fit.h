// wwe2k14 - S113 LOGOWRITE (docs\research\s113\LOGOWRITE.md): how an imported picture becomes a square logo, for both launchers (the
// writer src\launcher\logo_write.h and the previews of the pictures waiting to be imported). std only. Moved here from the deleted
// logo_decode.h (S113 ANDLOGO), whose in-game decode went with the in-game import route.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace wwe2k14::logo_fit {

// w x h straight-alpha RGBA -> dw x dh RGBA. Each target pixel is the coverage-weighted mean of the source pixels under it (a box over the
// target pixel's footprint), done across then down; enlarging repeats the nearest pixels. An area filter like WIC's Fant scaler; its exact
// weights were not compared. Empty on a bad size.
inline std::vector<uint8_t> FitArea(const uint8_t* rgba, int w, int h, int dw, int dh) {
  if (!rgba || w <= 0 || h <= 0 || dw <= 0 || dh <= 0) return {};
  const double sx = double(w) / dw, sy = double(h) / dh;
  std::vector<float> mid(size_t(dw) * size_t(h) * 4);  // across: w x h -> dw x h
  for (int x = 0; x < dw; ++x) {
    const double a = x * sx, b = std::min(double(w), a + sx);
    for (int y = 0; y < h; ++y) {
      double acc[4] = {0, 0, 0, 0}, total = 0;
      for (int i = int(a); i < w && i < b; ++i) {
        const double wgt = std::min(b, double(i + 1)) - std::max(a, double(i));
        if (wgt <= 0) continue;
        const uint8_t* s = rgba + (size_t(y) * size_t(w) + size_t(i)) * 4;
        for (int c = 0; c < 4; ++c) acc[c] += wgt * s[c];
        total += wgt;
      }
      float* d = &mid[(size_t(y) * size_t(dw) + size_t(x)) * 4];
      for (int c = 0; c < 4; ++c) d[c] = total > 0 ? float(acc[c] / total) : 0.f;
    }
  }
  std::vector<uint8_t> out(size_t(dw) * size_t(dh) * 4);  // down: dw x h -> dw x dh
  for (int y = 0; y < dh; ++y) {
    const double a = y * sy, b = std::min(double(h), a + sy);
    for (int x = 0; x < dw; ++x) {
      double acc[4] = {0, 0, 0, 0}, total = 0;
      for (int i = int(a); i < h && i < b; ++i) {
        const double wgt = std::min(b, double(i + 1)) - std::max(a, double(i));
        if (wgt <= 0) continue;
        const float* s = &mid[(size_t(i) * size_t(dw) + size_t(x)) * 4];
        for (int c = 0; c < 4; ++c) acc[c] += wgt * s[c];
        total += wgt;
      }
      uint8_t* d = &out[(size_t(y) * size_t(dw) + size_t(x)) * 4];
      for (int c = 0; c < 4; ++c) d[c] = uint8_t(std::clamp(total > 0 ? acc[c] / total + 0.5 : 0.0, 0.0, 255.0));
    }
  }
  return out;
}

// ---- Fitting a picture INSIDE the square logo, its own shape kept (Jarrod 2026-12-02: "rather than stretching to fit in a box, I'd much
// rather them fitting them inside of the square, so it's the proper aspect ratio"; the logo can be stretched in the game itself since
// S113 LOGOEDIT / LOGOSCALE). The one rule for every importer and preview: the largest size of the picture's own shape that fits dw x dh,
// centred, the rest transparent.
struct Box {
  int x = 0, y = 0, w = 0, h = 0;
};
inline Box ContainBox(int w, int h, int dw, int dh) {
  if (w <= 0 || h <= 0 || dw <= 0 || dh <= 0) return {};
  Box b{0, 0, dw, dh};
  if (int64_t(w) * dh > int64_t(h) * dw)  // wider than the canvas: full width, height rounded from the picture's shape
    b.h = int(std::clamp<int64_t>((int64_t(h) * dw * 2 + w) / (2 * int64_t(w)), 1, dh));
  else  // taller, or the canvas's own shape: full height
    b.w = int(std::clamp<int64_t>((int64_t(w) * dh * 2 + h) / (2 * int64_t(h)), 1, dw));
  b.x = (dw - b.w) / 2, b.y = (dh - b.h) / 2;
  return b;
}
// b.w x b.h 4-byte pixels into a transparent (all zero) dw x dh canvas at b. Empty on a bad size.
inline std::vector<uint8_t> PadInto(const uint8_t* px, const Box& b, int dw, int dh) {
  if (!px || b.w <= 0 || b.h <= 0 || b.x < 0 || b.y < 0 || b.x + b.w > dw || b.y + b.h > dh) return {};
  std::vector<uint8_t> out(size_t(dw) * size_t(dh) * 4, 0);
  for (int y = 0; y < b.h; ++y)
    std::copy_n(px + size_t(y) * size_t(b.w) * 4, size_t(b.w) * 4, out.begin() + std::ptrdiff_t((size_t(b.y + y) * size_t(dw) + size_t(b.x)) * 4));
  return out;
}
// w x h straight-alpha RGBA -> dw x dh RGBA: the picture fitted inside (ContainBox), scaled by FitArea, transparent around it.
inline std::vector<uint8_t> FitContain(const uint8_t* rgba, int w, int h, int dw, int dh) {
  const Box b = ContainBox(w, h, dw, dh);
  const std::vector<uint8_t> in = b.w > 0 ? FitArea(rgba, w, h, b.w, b.h) : std::vector<uint8_t>();
  return in.empty() ? std::vector<uint8_t>() : PadInto(in.data(), b, dw, dh);
}

}  // namespace wwe2k14::logo_fit
