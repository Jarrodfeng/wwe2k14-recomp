// S115 V3LIGHTPOST: see final_own.h.
#include "final_own.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "stb_image.h"   // (declarations only: pac.h's zlib; the implementation is the seam's)
#include "../dds.h"      // assets::ParseDds, MipBytes (and pac.h)
#include "display_curve.h"
#include "loader_seam.h"   // ViewerReadFile
#include "retro_look.h"

namespace view {

FinalSteps::FinalSteps(rdr::Renderer& renderer) : r_(renderer) {}

FinalSteps::~FinalSteps() {
  for (const auto& kv : pictures_)
    if (kv.second != rdr::kNoImage) r_.DestroyImage(kv.second);
}

void FinalSteps::InstallCurve() {
  uint8_t table[1024];
  display_curve::Table(table);
  r_.SetDisplayCurve(table);
}

void FinalSteps::Curve(std::vector<uint8_t>& px) {
  static const std::vector<uint8_t> lut = [] {
    uint8_t t[1024];
    display_curve::Table(t);
    std::vector<uint8_t> v(256);
    for (int i = 0; i < 256; ++i) v[size_t(i)] = t[4 * i];
    return v;
  }();
  for (size_t i = 0; i + 3 < px.size(); i += 4) px[i] = lut[px[i]], px[i + 1] = lut[px[i + 1]], px[i + 2] = lut[px[i + 2]];
}

// The overlay's four pictures from the player's bgEtc.pac (VTG.md "VTG2", [C file]: PACH 66 entries 0..2 = three 64 x 64 DXT5 grain frames, PACH 67 entry 0 = one 128 x 64 DXT5 corner),
// uploaded as the files hold them (BC3, every stored level). One try per drawer: a missing picture leaves its rows refused (counted), never a stand-in.
void FinalSteps::LoadPictures() {
  pictures_tried_ = true;
  std::vector<uint8_t> raw;
  std::string err;
  assets::pac::Pac p;
  if (!ViewerReadFile("pac\\bg\\bgEtc.pac", raw, err) || !assets::pac::OpenBytes(std::move(raw), "pac\\bg\\bgEtc.pac", p, err) || p.pachs.size() <= 67) {
    std::fprintf(stderr, "[own][final] the retro overlay's pictures are not readable (pac\\bg\\bgEtc.pac: %s): its sprite rows are refused\n", err.empty() ? "too few PACHs" : err.c_str());
    return;
  }
  const auto upload = [&](uint32_t key, size_t pach, uint32_t entry) {
    const assets::Bytes b = assets::pac::Get(p.bytes, p.pachs[pach], entry);
    assets::Texture t;
    std::string why;
    if (b.empty() || !assets::ParseDds(b.data(), b.size(), t, why) || t.format != assets::TexFormat::kBC3 || (t.width % 4) || (t.height % 4)) {
      std::fprintf(stderr, "[own][final] bgEtc PACH %zu entry %u is not the DXT5 picture it should be (%s)\n", pach, entry, why.c_str());
      return;
    }
    rdr::ImageDesc d;
    d.width = uint16_t(t.width), d.height = uint16_t(t.height), d.mips = uint8_t(t.mips), d.format = rdr::Format::BC3, d.usage = rdr::kUsageSampled;
    const rdr::ImageId id = r_.CreateImage(d);
    if (id == rdr::kNoImage) return;
    size_t at = 0;
    for (uint32_t m = 0; m < t.mips; ++m) {
      const size_t n = assets::MipBytes(t.format, std::max(1u, t.width >> m), std::max(1u, t.height >> m));
      r_.UpdateImage(id, m, 0, t.data.data() + at, n);
      at += n;
    }
    pictures_[key] = id;
  };
  for (uint32_t f = 0; f < 3; ++f) upload(retro::kGrainKey + f, 66, f);
  upload(retro::kCornerKey, 67, 0);
}

rdr::TextureSlot FinalSteps::Picture(const rdr_scene::Quad2D& row) {
  rdr::TextureSlot t{};
  const auto it = pictures_.find(row.tex_key[0]);
  if (it != pictures_.end()) t.image = it->second;
  return t;   // kNoImage: the drawer refuses the row (Refuse::Picture)
}

uint32_t FinalSteps::DrawRows(rdr::FrameBuilder& fb, const rdr_scene::SceneTables& rec, rdr::ImageId target, uint32_t w, uint32_t h) {
  rows_.clear();
  for (const rdr_scene::Quad2D& q : rec.quads2d)
    if (q.pass == rdr_scene::kQpFinal) rows_.push_back(q);
  if (rows_.empty() || target == rdr::kNoImage || !w || !h) return 0;
  if (!registered_) programs_ = rdr_scene::q2d::Register(r_, true), registered_ = true;
  if (!pictures_tried_) LoadPictures();
  rdr_scene::q2d::Context ctx;
  ctx.width = w, ctx.height = h;   // the rows' 1280 x 720 root fills the frame (their PosScale places them)
  ctx.picture = [this](const rdr_scene::Quad2D& row) { return Picture(row); };
  rdr::TargetsOp t{};
  t.color[0].image = target;
  t.color_count = 1;
  fb.SetTargets(t);
  const rdr_scene::q2d::Report rep = rdr_scene::q2d::Append(fb, programs_, ctx, rows_.data(), rows_.size());
  if (rep.refused_total()) {
    static bool said = false;
    if (!said) std::fprintf(stderr, "[own][final] %u of %zu final 2D rows refused (first: %s)\n", rep.refused_total(), rows_.size(), rdr_scene::q2d::RefuseName(rep.first_why)), said = true;
  }
  return rep.drawn;
}

}  // namespace view
