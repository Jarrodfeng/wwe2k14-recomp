// S112 MOVIEYUV review: rplay --yuv-selftest. The stage screens' GPU conversion (Renderer::UpdateImageYuv -> rdr_yuv_rgba.comp, recorded by ApplyUploads' RecordYuvConvert)
// against the CPU reference it replaces (renderer_scene\yuv_rgba.h YuvaToRgba), byte for byte, read back from the image the screens sample.
// Picture A: 4096 x 4096 with an alpha plane, every (Y, Cb, Cr) triple exactly once: chroma texel (cx, cy) has Cb = cx & 255, Cr = cy & 255, and its four Y texels take
// 4 x ((cy >> 8) * 8 + (cx >> 8)) + 0..3. Picture B: 37 x 23 (odd: chroma 19 x 12), every plane's rows padded, no alpha plane (opaque), staged in the SAME frame (the slot
// buffers' second picture: its offsets and its own dispatch). Prints PASS / FAIL lines; exit 0 only when every line passes.
// Planted twin `--yuv-plant 1`: the GPU gets picture A's matrix with the two green factors exchanged (a push-block mapping slip in UpdateImageYuv); the A line must FAIL, and
// the run exits 0 only when it did and nothing else failed. (Measured in review, not kept as twins because nothing fails: over every triple the bytes do not move with the
// green offset one float step off, nor against a reference with every a * b + c fused: the bytes do not hinge on a single rounding, so NoContraction is a safety margin.)
#include <cmath>
#include <cstdint>
#include "../../renderer_scene/yuv_rgba.h"

bool g_yuv_selftest = false;
int g_yuv_plant = 0;

static int YuvSelfTest(Renderer& renderer) {
  namespace yc = rdr_scene::rf::c;
  int fails = 0;
  bool a_failed = false;
  const auto say = [&](bool ok, const std::string& text) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", text.c_str()), fails += ok ? 0 : 1; return ok; };
  struct Pic {
    uint32_t w, h, pad;
    bool alpha;
    std::vector<uint8_t> y, cb, cr, a;
    yc::YuvPlanes planes;
    ImageId image = kNoImage;
  };
  const auto make = [&](Pic& p) {
    const uint32_t cw = (p.w + 1) / 2, ch = (p.h + 1) / 2;
    const uint32_t yp = p.w + p.pad, cp = cw + p.pad;
    p.y.assign(size_t(yp) * p.h, 0xEE), p.cb.assign(size_t(cp) * ch, 0xEE), p.cr.assign(size_t(cp) * ch, 0xEE);   // 0xEE in the padding: a pitch error shows
    if (p.alpha) p.a.assign(size_t(yp) * p.h, 0xEE);
    const bool every = p.w == 4096 && p.h == 4096;
    for (uint32_t cy = 0; cy < ch; ++cy)
      for (uint32_t cx = 0; cx < cw; ++cx) {
        p.cb[size_t(cy) * cp + cx] = every ? uint8_t(cx & 255u) : uint8_t(cx * 37u + cy);
        p.cr[size_t(cy) * cp + cx] = every ? uint8_t(cy & 255u) : uint8_t(cy * 53u + cx * 3u);
      }
    for (uint32_t y = 0; y < p.h; ++y)
      for (uint32_t x = 0; x < p.w; ++x) {
        p.y[size_t(y) * yp + x] = every ? uint8_t(4u * (((y >> 1) >> 8) * 8u + ((x >> 1) >> 8)) + (y & 1u) * 2u + (x & 1u)) : uint8_t(x * 11u + y * 7u);
        if (p.alpha) p.a[size_t(y) * yp + x] = uint8_t(x * 5u + y * 13u);
      }
    p.planes.w = p.w, p.planes.h = p.h;
    p.planes.y = p.y.data(), p.planes.y_pitch = yp;
    p.planes.cb = p.cb.data(), p.planes.cb_pitch = cp;
    p.planes.cr = p.cr.data(), p.planes.cr_pitch = cp;
    p.planes.a = p.alpha ? p.a.data() : nullptr, p.planes.a_pitch = p.alpha ? yp : 0;
    ImageDesc desc;
    desc.width = uint16_t(p.w), desc.height = uint16_t(p.h), desc.format = Format::RGBA8, desc.usage = kUsageSampled;
    p.image = renderer.CreateImage(desc);
  };
  Pic A{4096, 4096, 0, true, {}, {}, {}, {}, {}, kNoImage}, B{37, 23, 5, false, {}, {}, {}, {}, {}, kNoImage};
  make(A), make(B);
  const auto send = [&](const Pic& p, bool plant) {
    YuvImageSource s;
    s.w = p.w, s.h = p.h;
    s.y = p.planes.y, s.y_pitch = p.planes.y_pitch, s.cb = p.planes.cb, s.cb_pitch = p.planes.cb_pitch, s.cr = p.planes.cr, s.cr_pitch = p.planes.cr_pitch, s.a = p.planes.a, s.a_pitch = p.planes.a_pitch;
    std::memcpy(s.matrix, yc::kMovieMatrix, sizeof s.matrix);
    if (plant) std::swap(s.matrix[1][1], s.matrix[1][2]);
    return renderer.UpdateImageYuv(p.image, s);
  };
  const size_t sa = send(A, g_yuv_plant == 1), sb = send(B, false);
  const size_t a_planes = size_t(4096) * 4096 * 2 + size_t(2048) * 2048 * 2;   // Y + A + Cb + Cr
  say(sa == a_planes, "A staged as planes (" + std::to_string(sa) + " bytes, expected " + std::to_string(a_planes) + "; " + std::to_string(size_t(4096) * 4096 * 4) + " as RGBA)");
  say(sb != 0, "B staged (" + std::to_string(sb) + " bytes)");
  FrameBuilder builder;
  builder.Begin(1);
  const Frame empty = builder.Finish();
  renderer.RenderFrame(empty, RenderMode::Full);   // ApplyUploads: the planes into the slot's input buffer, one dispatch a picture, the copies into the images
  renderer.WaitIdle();
  const uint32_t dispatched = renderer.LastFrameCounts().total.dispatches;
  say(dispatched == 2, "one dispatch per picture (" + std::to_string(dispatched) + ", expected 2)");
  const auto compare = [&](const Pic& p, const char* name) {
    std::vector<uint8_t> want, got;
    uint32_t w = 0, h = 0;
    const bool ref = yc::YuvaToRgba(p.planes, want);
    const bool read = renderer.ReadImage(ImageRef{p.image, 0, 0, 0}, got, w, h);
    size_t diff = 0, first = SIZE_MAX;
    if (ref && read && got.size() == want.size())
      for (size_t i = 0; i < want.size(); ++i)
        if (got[i] != want[i]) ++diff, first = first == SIZE_MAX ? i : first;
    std::string where;
    if (first != SIZE_MAX) {
      const size_t px = first / 4, x = px % p.w, y = px / p.w;
      where = "; first at (" + std::to_string(x) + ", " + std::to_string(y) + ") channel " + std::to_string(first % 4) + ", Y " + std::to_string(p.planes.y[y * p.planes.y_pitch + x]) + " Cb " +
              std::to_string(p.planes.cb[(y / 2) * p.planes.cb_pitch + x / 2]) + " Cr " + std::to_string(p.planes.cr[(y / 2) * p.planes.cr_pitch + x / 2]) + ": GPU " + std::to_string(got[first]) + ", CPU " + std::to_string(want[first]);
    }
    return say(ref && read && w == p.w && h == p.h && got.size() == want.size() && diff == 0,
               std::string(name) + " equals YuvaToRgba byte for byte (" + std::to_string(p.w) + "x" + std::to_string(p.h) + ", " + std::to_string(diff) + " bytes differ" + where + ")");
  };
  a_failed = !compare(A, "A (every Y, Cb, Cr triple, an alpha plane)");
  compare(B, "B (odd size, padded rows, opaque)");
  say(renderer.validation_errors() == 0, "no validation errors (" + std::to_string(renderer.validation_errors()) + ")");
  if (g_yuv_plant == 1) {   // the twin: only the A line may fail, and it must
    const bool caught = a_failed && fails == 1;
    std::printf("[rplay][yuv_selftest] plant 1 (green factors exchanged): %s\n", caught ? "PASS (the A comparison caught it)" : "FAIL (not caught)");
    return caught ? 0 : 1;
  }
  std::printf("[rplay][yuv_selftest] %s\n", fails ? "FAIL" : "PASS");   // (an unknown plant number runs the plain test)
  return fails ? 1 : 0;
}
