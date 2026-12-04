// wwe2k14 - S114 TRONBLACK: one YUV 4:2:0 picture in a decoder's memory -> tightly packed I420 planes (Y w x h, U / V (w+1)/2 x (h+1)/2), by
// its strides. The rule the Android tron decoder (src\tron_video_android.h NdkVideo) reads every output frame with; portable, std only, so the
// host unit (tools\tests\yuv_planes_test.cpp) runs THESE functions on planted layouts.
//   A picture is three planes (Y, U = Cb, V = Cr), each: where its first sample is, how many bytes to the sample on its right (`col`) and to
//   the one below (`row`), and its subsampling (1 for Y, 2 for 4:2:0 chroma). NV12 (U V interleaved: col 2, V = U + 1), NV21 (V U: U = V + 1),
//   I420 (col 1, three planes) and padded rows (row > width) are the same description with other numbers; nothing is assumed from a name.
//   Samples are 8-bit, or 16-bit little-endian with the value in the top bits (P010, 10-bit video): the high byte is taken.
// Where the description comes from (MediaCodec, ByteBuffer output):
//   FromMediaImage  the decoder's "image-data" entry (MediaImage2, 104 bytes; the older MediaImage, 100 bytes): per plane offset / col / row /
//                   subsampling and the bit depth, the description the platform hands every flexible-YUV buffer.
//   FromColorFormat the colour format number with its stride and slice height, for a decoder that gives no image-data: 19 / 20 planar (I420),
//                   21 / 39 / 0x7F000100 / 0x7FA30C04 semi-planar (NV12), 54 P010. Anything else is refused by number (the caller logs it).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace wwe2k14::yuv_planes {

struct Plane {
  const uint8_t* data = nullptr;  // the first sample (top left of the picture, before any crop)
  int64_t col = 1, row = 0;       // bytes to the next sample right / below
  uint32_t hsub = 1, vsub = 1;    // subsampling: 1 = every pixel, 2 = every second
};

struct Layout {
  Plane p[3];             // Y, U (Cb), V (Cr)
  uint32_t bytes = 1;     // bytes a sample: 1, or 2 (16-bit, value in the top bits: the high byte is taken)
  uint32_t w = 0, h = 0;  // the picture the planes describe
  const uint8_t* base = nullptr;  // the buffer: every sample read lies in [base, base + len)
  size_t len = 0;
  std::string what;       // for the log: "NV12 8-bit (image-data)", ...
};

// The name of a 3-plane 4:2:0 layout from its numbers (for the log).
inline std::string Describe(const Layout& L, const char* source) {
  std::string n;
  const Plane &u = L.p[1], &v = L.p[2];
  const int64_t pair = int64_t(L.bytes);
  if (u.col == 2 * pair && v.col == 2 * pair && v.data == u.data + pair) n = L.bytes == 2 ? "P010" : "NV12";
  else if (u.col == 2 * pair && v.col == 2 * pair && u.data == v.data + pair) n = L.bytes == 2 ? "P010 (V first)" : "NV21";
  else if (u.col == pair && v.col == pair) n = L.bytes == 2 ? "I420 16-bit" : "I420";
  else n = "YUV 4:2:0 (col " + std::to_string(u.col) + ")";
  return n + " " + std::to_string(L.w) + "x" + std::to_string(L.h) + " row " + std::to_string(L.p[0].row) + " (" + source + ")";
}

// The MediaImage / MediaImage2 blob (native-endian u32 / s32 words) over the buffer [base, base + len).
inline bool FromMediaImage(const uint8_t* blob, size_t n, const uint8_t* base, size_t len, Layout& out) {
  if (!blob || !base || (n != 104 && n != 100)) return false;
  const bool v2 = n == 104;
  auto word = [&](size_t i) {
    uint32_t w;
    std::memcpy(&w, blob + 4 * i, 4);
    return w;
  };
  const uint32_t type = word(0), planes = word(1), w = word(2), h = word(3), depth = word(4);
  const uint32_t alloc = v2 ? word(5) : 8;
  if (type != 1 /* MEDIA_IMAGE_TYPE_YUV */ || planes != 3 || !w || !h || w > 16384 || h > 16384) return false;
  if (!((depth == 8 && alloc == 8) || (depth > 8 && depth <= 16 && alloc == 16))) return false;
  Layout L;
  L.bytes = alloc / 8, L.w = w, L.h = h, L.base = base, L.len = len;
  const size_t first = v2 ? 6 : 5;  // the plane records: offset, col, row, hsub, vsub
  for (uint32_t i = 0; i < 3; ++i) {
    const size_t r = first + 5 * i;
    const uint32_t off = word(r), hs = word(r + 3), vs = word(r + 4);
    int32_t col, row;
    const uint32_t c = word(r + 1), ro = word(r + 2);
    std::memcpy(&col, &c, 4), std::memcpy(&row, &ro, 4);
    if (off >= len || col <= 0 || row <= 0 || hs < 1 || hs > 2 || vs < 1 || vs > 2) return false;
    L.p[i] = Plane{base + off, col, row, hs, vs};
  }
  if (L.p[0].hsub != 1 || L.p[0].vsub != 1) return false;
  L.what = Describe(L, v2 ? "image-data" : "image-data v1");
  out = std::move(L);
  return true;
}

// A colour format number with its stride / slice height (bytes / rows of the Y plane; <= 0 = the width / height).
inline bool FromColorFormat(int32_t color, int32_t width, int32_t height, int32_t stride, int32_t slice, const uint8_t* base, size_t len,
                            Layout& out) {
  if (!base || width <= 0 || height <= 0 || width > 16384 || height > 16384) return false;
  Layout L;
  L.w = uint32_t(width), L.h = uint32_t(height), L.base = base, L.len = len;
  const bool p010 = color == 54;
  L.bytes = p010 ? 2 : 1;
  const int64_t s = stride > 0 ? stride : int64_t(width) * L.bytes, sh = slice > 0 ? slice : height;
  const int64_t ysize = s * sh;
  const char* name = nullptr;
  if (color == 19 || color == 20) {  // planar: Y, then U (half rows at half stride), then V
    const int64_t cs = s / 2, csize = cs * ((sh + 1) / 2);
    L.p[0] = Plane{base, 1, s, 1, 1};
    L.p[1] = Plane{base + ysize, 1, cs, 2, 2};
    L.p[2] = Plane{base + ysize + csize, 1, cs, 2, 2};
    name = "colour format I420";
  } else if (color == 21 || color == 39 || color == 0x7F000100 || color == 0x7FA30C04 || p010) {  // semi-planar: Y, then U V pairs
    const int64_t b = L.bytes;
    L.p[0] = Plane{base, b, s, 1, 1};
    L.p[1] = Plane{base + ysize, 2 * b, s, 2, 2};
    L.p[2] = Plane{base + ysize + b, 2 * b, s, 2, 2};
    name = p010 ? "colour format P010" : "colour format NV12";
  } else {
    return false;
  }
  if (ysize <= 0 || size_t(ysize) >= len) return false;
  L.what = Describe(L, name);
  out = std::move(L);
  return true;
}

// The crop (x0, y0, cw, ch; x0 / y0 taken down to even so chroma pairs line up, the size kept inside the picture) into tight I420.
// False (nothing written) when the crop is empty or a sample it reads would lie outside [base, base + len).
inline bool ToI420(const Layout& L, uint32_t x0, uint32_t y0, uint32_t cw, uint32_t ch, std::vector<uint8_t>& y, std::vector<uint8_t>& u,
                   std::vector<uint8_t>& v, uint32_t& ow, uint32_t& oh) {
  x0 &= ~1u, y0 &= ~1u;
  if (x0 >= L.w || y0 >= L.h) return false;
  if (cw > L.w - x0) cw = L.w - x0;
  if (ch > L.h - y0) ch = L.h - y0;
  if (!cw || !ch || !L.base) return false;
  const uint32_t ccw = (cw + 1) / 2, cch = (ch + 1) / 2;
  const int hi = L.bytes == 2 ? 1 : 0;  // 16-bit little-endian: the high byte
  // The source position of output sample (c, r) of plane i (Y: the pixel; chroma: the pixel pair's top left, scaled by its subsampling).
  auto at = [&](int i, uint32_t c, uint32_t r) -> const uint8_t* {
    const Plane& p = L.p[i];
    const uint32_t px = i == 0 ? x0 + c : x0 + 2 * c, py = i == 0 ? y0 + r : y0 + 2 * r;
    return p.data + int64_t(py / p.vsub) * p.row + int64_t(px / p.hsub) * p.col;
  };
  auto inside = [&](const uint8_t* s) { return s >= L.base && s + L.bytes <= L.base + L.len; };
  // (bounds: the first and last sample each plane read touches; col and row are positive, so every other one lies between)
  if (!inside(at(0, 0, 0)) || !inside(at(0, cw - 1, ch - 1))) return false;
  for (int i = 1; i < 3; ++i)
    if (!inside(at(i, 0, 0)) || !inside(at(i, ccw - 1, cch - 1))) return false;
  ow = cw, oh = ch;
  y.resize(size_t(cw) * ch), u.resize(size_t(ccw) * cch), v.resize(size_t(ccw) * cch);
  for (uint32_t r = 0; r < ch; ++r) {
    const uint8_t* s = at(0, 0, r);
    uint8_t* d = &y[size_t(r) * cw];
    if (L.bytes == 1 && L.p[0].col == 1) std::memcpy(d, s, cw);
    else for (uint32_t c = 0; c < cw; ++c) d[c] = s[int64_t(c) * L.p[0].col + hi];
  }
  for (int i = 1; i < 3; ++i) {
    std::vector<uint8_t>& out = i == 1 ? u : v;
    const Plane& p = L.p[i];
    const int64_t step = p.hsub == 2 ? p.col : 2 * p.col;  // the next output sample is 2 pixels right
    for (uint32_t r = 0; r < cch; ++r) {
      const uint8_t* s = at(i, 0, r);
      uint8_t* d = &out[size_t(r) * ccw];
      if (L.bytes == 1 && step == 1) std::memcpy(d, s, ccw);
      else for (uint32_t c = 0; c < ccw; ++c) d[c] = s[int64_t(c) * step + hi];
    }
  }
  return true;
}

}  // namespace wwe2k14::yuv_planes
