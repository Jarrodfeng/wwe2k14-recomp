// S114 TRONBLACK: host unit of src\yuv_planes_core.h (the Android tron decoder's decode-to-planes rule, src\tron_video_android.h).
// Planted twins: one reference picture (Y / U / V each a different function of the position) packed the ways a decoder hands it back
// (NV12, NV21, I420, padded strides, a crop, P010 16-bit, MediaImage2 and MediaImage v1 blobs, colour format numbers) must come out as the
// SAME tight I420 of the crop; a layout that reads outside its buffer and an unknown colour format are refused. 0 game runs.
//   pwsh -NoProfile -File tools\tests\yuv_planes_test.ps1
#include "yuv_planes_core.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace yp = wwe2k14::yuv_planes;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const std::string& name, const std::string& detail = {}) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s %s\n", name.c_str(), detail.c_str());
}

// The reference picture: W x H luma, (W/2) x (H/2) chroma (W, H even).
constexpr uint32_t W = 40, H = 24;
static uint8_t RY(uint32_t x, uint32_t y) { return uint8_t(16 + (x * 7 + y * 13) % 220); }
static uint8_t RU(uint32_t x, uint32_t y) { return uint8_t(30 + (x * 11 + y * 5) % 200); }   // chroma coordinates
static uint8_t RV(uint32_t x, uint32_t y) { return uint8_t(60 + (x * 3 + y * 17) % 180); }

// The expected tight I420 of crop (x0, y0, cw, ch) (x0 / y0 even).
static void Expect(uint32_t x0, uint32_t y0, uint32_t cw, uint32_t ch, std::vector<uint8_t>& y, std::vector<uint8_t>& u, std::vector<uint8_t>& v) {
  const uint32_t ccw = (cw + 1) / 2, cch = (ch + 1) / 2;
  y.resize(cw * ch), u.resize(ccw * cch), v.resize(ccw * cch);
  for (uint32_t r = 0; r < ch; ++r)
    for (uint32_t c = 0; c < cw; ++c) y[r * cw + c] = RY(x0 + c, y0 + r);
  for (uint32_t r = 0; r < cch; ++r)
    for (uint32_t c = 0; c < ccw; ++c) u[r * ccw + c] = RU(x0 / 2 + c, y0 / 2 + r), v[r * ccw + c] = RV(x0 / 2 + c, y0 / 2 + r);
}

enum class Kind { NV12, NV21, I420, P010 };

// A decoder buffer: the picture packed as `k` with Y rows of `stride` bytes and `slice` rows before the chroma; the plane offsets out.
struct Packed {
  std::vector<uint8_t> buf;
  uint32_t off[3] = {}, col[3] = {}, row[3] = {}, bytes = 1;
};
static Packed Pack(Kind k, uint32_t stride, uint32_t slice) {
  Packed p;
  const uint32_t b = k == Kind::P010 ? 2 : 1;
  p.bytes = b;
  const uint32_t ysize = stride * slice;
  const bool planar = k == Kind::I420;
  const uint32_t cstride = planar ? stride / 2 : stride, csize = cstride * (slice / 2);
  p.buf.assign(ysize + (planar ? 2 * csize : csize) + 64, 0xEE);  // (0xEE: padding a reader must never show)
  auto put = [&](uint32_t at, uint8_t val) {
    if (b == 1) p.buf[at] = val;
    else p.buf[at] = uint8_t(0x3F), p.buf[at + 1] = val;  // 16-bit little-endian, value in the top bits: the high byte is the 8-bit value
  };
  for (uint32_t y = 0; y < H; ++y)
    for (uint32_t x = 0; x < W; ++x) put(y * stride + x * b, RY(x, y));
  p.off[0] = 0, p.col[0] = b, p.row[0] = stride;
  if (planar) {
    p.off[1] = ysize, p.off[2] = ysize + csize, p.col[1] = p.col[2] = 1, p.row[1] = p.row[2] = cstride;
  } else if (k == Kind::NV21) {
    p.off[2] = ysize, p.off[1] = ysize + 1, p.col[1] = p.col[2] = 2, p.row[1] = p.row[2] = stride;
  } else {
    p.off[1] = ysize, p.off[2] = ysize + b, p.col[1] = p.col[2] = 2 * b, p.row[1] = p.row[2] = stride;
  }
  for (uint32_t y = 0; y < H / 2; ++y)
    for (uint32_t x = 0; x < W / 2; ++x) {
      put(p.off[1] + y * p.row[1] + x * p.col[1], RU(x, y));
      put(p.off[2] + y * p.row[2] + x * p.col[2], RV(x, y));
    }
  return p;
}

// The MediaImage2 (104 bytes) or MediaImage (100 bytes, 8-bit only) blob of a packed buffer.
static std::vector<uint8_t> Blob(const Packed& p, bool v2) {
  std::vector<uint32_t> w = {1, 3, W, H, p.bytes == 2 ? 10u : 8u};
  if (v2) w.push_back(p.bytes * 8);
  for (int i = 0; i < 3; ++i) {
    const uint32_t s = i == 0 ? 1 : 2;
    w.insert(w.end(), {p.off[i], p.col[i], p.row[i], s, s});
  }
  w.insert(w.end(), {0u, 0u, 0u, 0u, 0u});  // plane 3 (A): unused
  std::vector<uint8_t> out(w.size() * 4);
  std::memcpy(out.data(), w.data(), out.size());
  return out;
}

static void Run(const std::string& name, const yp::Layout& L, uint32_t x0, uint32_t y0, uint32_t cw, uint32_t ch) {
  std::vector<uint8_t> y, u, v, ey, eu, ev;
  uint32_t ow = 0, oh = 0;
  const bool ok = yp::ToI420(L, x0, y0, cw, ch, y, u, v, ow, oh);
  Expect(x0 & ~1u, y0 & ~1u, ow, oh, ey, eu, ev);
  Check(ok && ow == cw && oh == ch, name + ".size", "ok " + std::to_string(ok) + " " + std::to_string(ow) + "x" + std::to_string(oh));
  Check(y == ey, name + ".y"), Check(u == eu, name + ".u"), Check(v == ev, name + ".v");
}

int main() {
  struct Case { const char* name; Kind k; uint32_t stride, slice; };
  const Case cases[] = {
      {"nv12.tight", Kind::NV12, W, H},     {"nv12.padded", Kind::NV12, 64, H + 8}, {"nv21.tight", Kind::NV21, W, H},
      {"nv21.padded", Kind::NV21, 48, H + 2}, {"i420.tight", Kind::I420, W, H},   {"i420.padded", Kind::I420, 64, H + 8},
      {"p010.tight", Kind::P010, W * 2, H}, {"p010.padded", Kind::P010, 128, H + 8},
  };
  for (const Case& c : cases) {
    const Packed p = Pack(c.k, c.stride, c.slice);
    const std::vector<uint8_t> b2 = Blob(p, true);
    yp::Layout L;
    const bool parsed = yp::FromMediaImage(b2.data(), b2.size(), p.buf.data(), p.buf.size(), L);
    Check(parsed, std::string(c.name) + ".image-data");
    if (!parsed) continue;
    Run(std::string(c.name) + ".whole", L, 0, 0, W, H);
    Run(std::string(c.name) + ".crop", L, 6, 4, 20, 14);
    Run(std::string(c.name) + ".crop_odd", L, 2, 2, 17, 11);  // an odd crop size: chroma rounds up
    std::printf("  %s: %s\n", c.name, L.what.c_str());
    if (c.k != Kind::P010) {  // MediaImage v1 is 8-bit only
      const std::vector<uint8_t> b1 = Blob(p, false);
      yp::Layout L1;
      Check(yp::FromMediaImage(b1.data(), b1.size(), p.buf.data(), p.buf.size(), L1), std::string(c.name) + ".image-data_v1");
      Run(std::string(c.name) + ".v1", L1, 0, 0, W, H);
    }
  }
  // Colour format numbers (no image-data): 21 = NV12, 19 = I420, 54 = P010, with stride and slice height.
  {
    const Packed p = Pack(Kind::NV12, 64, H + 8);
    yp::Layout L;
    Check(yp::FromColorFormat(21, W, H, 64, H + 8, p.buf.data(), p.buf.size(), L), "color21.parse");
    Run("color21", L, 0, 0, W, H);
    yp::Layout Lq;
    Check(yp::FromColorFormat(0x7FA30C04, W, H, 64, H + 8, p.buf.data(), p.buf.size(), Lq), "color_qcom_nv12.parse");
    Run("color_qcom_nv12", Lq, 4, 2, 30, 20);
  }
  {
    const Packed p = Pack(Kind::I420, 64, H + 8);
    yp::Layout L;
    Check(yp::FromColorFormat(19, W, H, 64, H + 8, p.buf.data(), p.buf.size(), L), "color19.parse");
    Run("color19", L, 0, 0, W, H);
  }
  {
    const Packed p = Pack(Kind::P010, 128, H);
    yp::Layout L;
    Check(yp::FromColorFormat(54, W, H, 128, H, p.buf.data(), p.buf.size(), L), "color54.parse");
    Run("color54", L, 0, 0, W, H);
  }
  {
    const Packed p = Pack(Kind::NV12, W, H);  // stride / slice not given: the width / height
    yp::Layout L;
    Check(yp::FromColorFormat(21, W, H, 0, 0, p.buf.data(), p.buf.size(), L), "color21.defaults.parse");
    Run("color21.defaults", L, 0, 0, W, H);
  }
  // Refusals.
  {
    const Packed p = Pack(Kind::NV12, W, H);
    yp::Layout L;
    Check(!yp::FromColorFormat(0x7F420888, W, H, W, H, p.buf.data(), p.buf.size(), L), "refuse.flexible_without_image_data");
    Check(!yp::FromColorFormat(0x7FA30C03, W, H, W, H, p.buf.data(), p.buf.size(), L), "refuse.unknown_color");
    const std::vector<uint8_t> b = Blob(p, true);
    Check(!yp::FromMediaImage(b.data(), 96, p.buf.data(), p.buf.size(), L), "refuse.blob_size");
    yp::Layout ok;
    Check(yp::FromMediaImage(b.data(), b.size(), p.buf.data(), p.buf.size(), ok), "short.parse");
    ok.len = W * H + (W * H) / 2 - 2;  // the buffer ends before the last chroma pair
    std::vector<uint8_t> y, u, v;
    uint32_t ow = 0, oh = 0;
    Check(!yp::ToI420(ok, 0, 0, W, H, y, u, v, ow, oh) && y.empty(), "refuse.reads_outside");
    Check(!yp::ToI420(ok, W, 0, 4, 4, y, u, v, ow, oh), "refuse.crop_outside");
    ok.len = p.buf.size();
    Check(yp::ToI420(ok, 0, 0, 1000, 1000, y, u, v, ow, oh) && ow == W && oh == H, "crop.clamped_to_picture");
  }
  std::printf("%s: %d passed, %d failed\n", g_fail ? "FAIL" : "PASS", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
