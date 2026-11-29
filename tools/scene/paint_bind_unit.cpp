// paint_bind_unit: the offline proof of S111 lane CARBIND (docs\research\s111\CARBIND.md): a created arena's repaint goes into the built set's images in place (src\renderer_scene\paint_bind.h),
// and only a new shape or a new alpha answer rebuilds the set. Pure: snapshots are built here as car_paint.h publishes them (no guest memory: car_paint_unit.cpp proves the reads), the front end,
// and the arena set are fakes with the members paint_bind.h uses.
//   paint_bind_unit [--plant NAME]
// A plant is a FAULT in the thing under test; each must make a NAMED check fail (exit 1):
//   texels_in_identity   the identity hashes the pictures' bytes (every repaint rebuilds the set: the old rule) -> "identity.same_shape_repaint"
//   alpha_ignored        the alpha answer is left out of the identity                                         -> "identity.alpha_moves"
//   send_unchanged       a moved snapshot sends every slot, its picture changed or not                        -> "push.only_changed_pictures"
//   shape_ignored        the shape word (format, size, levels) is left out of the identity                    -> "identity.shape_moves"
//   ring_gen_kept        a refreshed ring piece copy leaves ring_gen (no cache poses its ring again)          -> "ring.stored_refreshed_gen_moved"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../src/renderer_scene/paint_bind.h"

namespace pb = rdr_scene::rf::c::paintbind;
namespace lcp = rdr_scene::live::carpaint;

static int g_fail = 0, g_checks = 0;
static void Check(bool ok, const char* name, const std::string& why = "") {
  ++g_checks;
  std::printf("%s  %-34s %s\n", ok ? "PASS" : "FAIL", name, why.c_str());
  if (!ok) ++g_fail;
}
static std::string Fmt(const char* f, ...) {
  char b[512];
  va_list a;
  va_start(a, f);
  std::vsnprintf(b, sizeof b, f, a);
  va_end(a);
  return b;
}

// A BC3 chain of `mips` levels (w x h at level 0), every block opaque (alpha 255) unless `clear`, colour bytes from `seed`.
static std::vector<uint8_t> Bc3(uint32_t w, uint32_t h, uint32_t mips, uint8_t seed, bool clear = false) {
  std::vector<uint8_t> d;
  for (uint32_t l = 0; l < mips; ++l) {
    const uint32_t bw = (std::max(w >> l, 1u) + 3) / 4, bh = (std::max(h >> l, 1u) + 3) / 4;
    for (uint32_t b = 0; b < bw * bh; ++b) {
      uint8_t blk[16] = {255, 255, 0, 0, 0, 0, 0, 0, seed, uint8_t(seed + 1), uint8_t(seed + 2), uint8_t(seed + 3), 0, 0, 0, 0};
      if (clear) blk[0] = 0, blk[1] = 0;   // a0 = a1 = 0: every texel's alpha 0
      d.insert(d.end(), blk, blk + 16);
    }
  }
  return d;
}
static lcp::Pic MakePic(const std::string& name, uint32_t w, uint32_t h, uint32_t mips, uint8_t seed, bool clear = false) {
  lcp::Pic p;
  p.name = name, p.width = w, p.height = h, p.mips = mips, p.game_format = 20, p.ok = true, p.tried = true;
  p.data = std::make_shared<const std::vector<uint8_t>>(Bc3(w, h, mips, seed, clear));
  p.hash = lcp::HashBytes(lcp::HashWord(1469598103934665603ull, uint64_t(w) << 32 | h), p.data->data(), p.data->size()) ^ (uint64_t(mips) << 56);
  return p;
}
static std::shared_ptr<const lcp::Snapshot> Snap(std::vector<lcp::Pic> pics) {
  auto s = std::make_shared<lcp::Snapshot>();
  s->list_read = s->complete = s->ready = true;
  s->pics = std::move(pics);
  uint64_t h = lcp::HashWord(1469598103934665603ull, 3);
  for (const lcp::Pic& p : s->pics) h = lcp::HashWord(lcp::HashBytes(h, reinterpret_cast<const uint8_t*>(p.name.data()), p.name.size()), p.ok ? p.hash : 0);
  s->hash = h ? h : 1;
  return s;
}
// The texture car_paint.h Apply leaves in the model for `p` (the build's bind).
static assets::Texture BoundTex(const lcp::Pic& p, const std::string& name) { return pb::TextureOf(p, name); }

struct FakeFe {
  struct Sent { int model; size_t texture; std::vector<uint8_t> data; };
  std::vector<Sent> sent;
  bool refuse = false;
  bool UpdateTextureBlocks(int model, size_t texture, const assets::Texture& t) {
    if (refuse) return false;
    sent.push_back({model, texture, t.data});
    return true;
  }
};
struct FakeSet {
  struct Piece { assets::Model stored; };
  pb::Bound paint;
  std::string key = "c:arena:200:0000000000000001";
  std::map<int, Piece> ring_piece;
};

int main(int argc, char** argv) {
  std::string plant;
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) plant = argv[++i];
  const std::map<std::string, int> plants = {{"texels_in_identity", 1}, {"alpha_ignored", 2}, {"send_unchanged", 3}, {"shape_ignored", 4}, {"ring_gen_kept", 5}};
  if (!plant.empty()) {
    if (!plants.count(plant)) return std::printf("unknown plant %s\n", plant.c_str()), 2;
    pb::g_bind_plant = plants.at(plant);
  }

  // The stage list as built (A), the game's repaint of the skirt in place (B: same shape, new bytes), a repaint that gives the skirt alpha (C), a new level count (D).
  const lcp::Pic ep_a = MakePic("rin_ep01", 256, 64, 7, 10), mat = MakePic("rin_mat00", 128, 128, 8, 20), dup = MakePic("rin_ep01", 256, 64, 7, 90);
  const lcp::Pic ep_b = MakePic("rin_ep01", 256, 64, 7, 11), ep_c = MakePic("rin_ep01", 256, 64, 7, 12, true), ep_d = MakePic("rin_ep01", 256, 64, 1, 11);
  const auto A = Snap({ep_a, mat, dup}), B = Snap({ep_b, mat, dup}), C = Snap({ep_c, mat, dup}), D = Snap({ep_d, mat, dup});

  // 1. the identity: what the built models depend on, never the texels
  Check(pb::Identity(*A) == pb::Identity(*B) && A->hash != B->hash, "identity.same_shape_repaint", "a repaint of the same shape and alpha keeps the set (the snapshot's own hash moves)");
  lcp::Pic ep_f = ep_b, ep_w = MakePic("rin_ep01", 128, 64, 7, 11);
  ep_f.game_format = 18, ep_f.hash ^= 0x55;   // the same size and levels held as DXT1 (the bytes stand in: only the shape word is under test)
  const auto F = Snap({ep_f, mat, dup}), W = Snap({ep_w, mat, dup});
  Check(pb::Identity(*A) != pb::Identity(*D) && pb::Identity(*A) != pb::Identity(*F) && pb::Identity(*A) != pb::Identity(*W), "identity.shape_moves",
        "a new level count, format or size rebuilds (the image is made of that shape)");
  Check(pb::Identity(*A) != pb::Identity(*C), "identity.alpha_moves", "texels that now hold alpha below 255 rebuild (the front end's alpha decision is made when a model is added)");

  // 2. the slots: by lowercased name, the FIRST entry of the list, only textures holding the bound shape; never a live one
  FakeSet set;
  set.paint.Begin(A);
  assets::Model fam;
  fam.textures.push_back(BoundTex(ep_a, "RIN_EP01"));
  fam.textures.push_back(BoundTex(mat, "rin_mat00"));
  {
    assets::Texture other;
    other.name = "ar_curtain", other.format = assets::TexFormat::kBC1, other.width = other.height = 64, other.mips = 1;
    fam.textures.push_back(other);
  }
  {
    assets::Texture live = BoundTex(ep_a, "rin_ep01");
    live.live = true;
    fam.textures.push_back(live);
  }
  {
    assets::Texture file = BoundTex(ep_a, "rin_ep01");
    file.mips = 3;   // (a texture Apply did not bind: the file's shape)
    fam.textures.push_back(file);
  }
  set.paint.Note(7, fam);
  assets::Model rest;
  rest.textures.push_back(BoundTex(ep_a, "rin_ep01"));
  set.paint.Note(9, rest);
  set.ring_piece[1064].stored = rest;
  set.ring_piece[1017].stored.textures.push_back(BoundTex(mat, "rin_mat00"));
  set.paint.Built();
  std::string sl;
  for (const pb::Slot& s : set.paint.slots) sl += Fmt("(%d,%u,%s) ", s.model, s.texture, s.name.c_str());
  Check(set.paint.slots.size() == 3 && set.paint.slots[0].model == 7 && set.paint.slots[0].texture == 0 && set.paint.slots[0].hash == ep_a.hash && set.paint.slots[1].texture == 1 &&
            set.paint.slots[2].model == 9 && !set.paint.src,
        "note.first_match_by_name", sl);

  // 3. nothing moved: nothing sent
  FakeFe fe;
  Check(pb::Sync(fe, set, *A) && fe.sent.empty() && set.paint.ring_gen == 0, "sync.no_change_no_work", Fmt("sent %zu", fe.sent.size()));

  // 4. the repaint: the skirt's two images take the new bytes once; the canvas (unchanged) is not sent; the skirt's ring piece copy takes them and the set's ring_gen moves (EVERY cache's ring
  //    state compares it: rf_ring.cpp RingStateFor; the live and the mirror cache each pose their own ring from this one set)
  uint32_t n = 0;
  const bool ok = pb::Sync(fe, set, *B, &n);
  bool bytes = fe.sent.size() == 2;
  for (const FakeFe::Sent& s : fe.sent) bytes = bytes && s.data == *ep_b.data && s.texture == 0 && (s.model == 7 || s.model == 9);
  Check(ok && n == 2 && bytes, "push.only_changed_pictures", Fmt("sent %zu (n %u)", fe.sent.size(), n));
  Check(set.ring_piece[1064].stored.textures[0].data == *ep_b.data && set.ring_piece[1017].stored.textures[0].data == *mat.data && set.paint.ring_gen == 1,
        "ring.stored_refreshed_gen_moved", Fmt("ring_gen %llu", static_cast<unsigned long long>(set.paint.ring_gen)));
  fe.sent.clear();
  Check(pb::Sync(fe, set, *B) && fe.sent.empty() && set.paint.ring_gen == 1, "push.once", "the same snapshot again (the other cache's call in the same frame) sends nothing and keeps ring_gen");
  {  // a moved snapshot whose changed picture no model and no ring piece holds: nothing sent, the posed rings stay (ring_gen kept)
    fe.sent.clear();
    Check(pb::Sync(fe, set, *Snap({ep_b, mat, dup, MakePic("ar_flag", 64, 64, 1, 5)})) && fe.sent.empty() && set.paint.ring_gen == 1, "ring.gen_follows_stored",
          Fmt("sent %zu ring_gen %llu", fe.sent.size(), static_cast<unsigned long long>(set.paint.ring_gen)));
  }

  // 5. the front end refuses (another shape behind the image): Sync says so, the caller rebuilds
  fe.refuse = true;
  const auto E = Snap({MakePic("rin_ep01", 256, 64, 7, 13), mat, dup});
  Check(!pb::Sync(fe, set, *E), "push.refused_rebuilds", "a refused picture is never left silent");

  std::printf("RESULT %s (%d checks, %d failed)\n", g_fail ? "FAIL" : "OK", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
