// S111 CARBIND: a created arena's painted pictures go into the built set's images IN PLACE (docs\research\s111\CARBIND.md). Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: std + our pure headers only (no renderer, no game or SDK includes); the unit tools\scene\paint_bind_unit.cpp runs THIS code (with a fake front end and set).
//
// The game paints the stage's own texture objects in place (every writer locks the header, writes, unlock-flushes it: docs\formats\create_an_arena.md "The paint") and its draws keep binding those
// same objects: nothing of the stage is rebuilt by a repaint. Ours: scene_live\car_paint.h reads each object of the stage list [stage+14452] at the latch and again after its flush (guest_tex_dirty);
// the arena set is built once with the pictures bound by name (car_paint.h Apply: the game's own setup rule, the first lowercased match of the list). This file keeps, for every front-end model of the
// set, which of its textures took which picture of the list (a Slot, noted by rf_c_core.cpp Register), and on a new snapshot sends only the pictures whose bytes changed into those images (Sync ->
// FrontEnd::UpdateTextureBlocks). The set's identity (Identity) holds only what the built models depend on: each picture's name, readiness, shape (format, size, levels) and whether its texels hold
// alpha below 255 (the front end's alpha test / blend decision reads Material::diffuse_alpha_clear > 0 when the model is added: S111 CAALOGO2) - never the texels. So a repaint of the same shape costs
// one image upload per model that holds the picture instead of a rebuild of the whole set; another shape or alpha answer still rebuilds (the models' state depends on it).
// The ring pieces' CPU copies (ArenaSet::RingPiece::stored, the source of the CPU-posed ring) take the new pictures too, and the set's ring_gen moves: rf_ring.cpp RingStateFor compares it with the
// generation EACH ModelCache's ring state was posed from (the live and the mirror cache each pose their own ring from the one set), so every cache retires its posed ring models and starts a fresh state,
// exactly as for a new set, and its next frame poses them from the refreshed copy (no frame without them). (Review: a reset of the calling cache's state alone left the other cache's posed ring on the old
// picture: the second cache's Sync returns at once, the snapshot already being the one the images hold.)
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../assets/asset_model.h"
#include "../assets/alpha_share.h"
#include "../scene_live/car_paint.h"

namespace rdr_scene::rf::c::paintbind {

namespace lcp = rdr_scene::live::carpaint;

// Test only (tools\scene\paint_bind_unit.cpp): 1 = texels_in_identity (the identity hashes each picture's bytes: every repaint rebuilds the whole set, the old rule); 2 = alpha_ignored (the alpha answer
// is left out of the identity: a repaint that moves the front end's alpha decision keeps the old models); 3 = send_unchanged (a moved snapshot sends every slot, its picture changed or not);
// 4 = shape_ignored (the shape word is left out of the identity: a picture of another format, size or level count keeps the old models and images); 5 = ring_gen_kept (a refreshed ring piece
// copy leaves ring_gen: every cache's posed ring keeps the old picture).
inline int g_bind_plant = 0;

// One texture of one front-end model of the set that holds a picture of the stage list.
struct Slot {
  int model = -1;          // the front-end model (FamilyModel::model)
  uint32_t texture = 0;    // the texture index in that model
  std::string name;        // lowercased: the list entry it took
  uint64_t hash = 0;       // Pic::hash of the picture its image holds now
};

// A picture car_paint.h Apply binds: read whole, as BC1 / BC2 / BC3.
inline bool Usable(const lcp::Pic& p) { return p.ok && p.data && lcp::FormatOf(p.game_format) != assets::TexFormat::kUnknown; }

// The first entry of each name (the game's rule: the first match wins; car_paint.h Apply's `first`), usable or not.
inline std::unordered_map<std::string, size_t> FirstByName(const lcp::Snapshot& s) {
  std::unordered_map<std::string, size_t> first;
  for (size_t i = 0; i < s.pics.size(); ++i)
    if (!s.pics[i].name.empty()) first.emplace(s.pics[i].name, i);   // (emplace keeps the first)
  return first;
}

// The texture Apply writes for picture `p` (car_paint.h Apply: format, size, levels, one face, the game's bytes, game_levels 0).
inline assets::Texture TextureOf(const lcp::Pic& p, const std::string& name) {
  assets::Texture t;
  t.name = name, t.format = lcp::FormatOf(p.game_format), t.width = p.width, t.height = p.height, t.mips = p.mips, t.faces = 1, t.game_levels = 0;
  if (p.data) t.data = *p.data;
  return t;
}

// Whether the picture's texels hold any alpha below 255 (assets::AlphaClearShare > 0: the one test the front end makes on it). Render thread only: one scan per distinct picture.
inline bool HasAlpha(const lcp::Pic& p) {
  static std::unordered_map<uint64_t, bool> memo;
  const auto it = memo.find(p.hash);
  if (it != memo.end()) return it->second;
  if (memo.size() > 4096) memo.clear();
  const bool a = assets::AlphaClearShare(TextureOf(p, p.name)) > 0.f;
  memo.emplace(p.hash, a);
  return a;
}

// The set's identity of a snapshot (rf_c_core.cpp EnsureArenaImpl's signature): readiness, and per entry its name, whether it binds, its shape and its alpha answer. Not the texels (plant 1).
inline uint64_t Identity(const lcp::Snapshot& s) {
  static uint64_t last_snap = 0, last_id = 0;
  static int last_plant = -1;
  if (last_snap && s.hash == last_snap && last_plant == g_bind_plant) return last_id;
  uint64_t h = lcp::HashWord(1469598103934665603ull, uint64_t(s.list_read) | uint64_t(s.ready) << 1);
  for (const lcp::Pic& p : s.pics) {
    h = lcp::HashBytes(h, reinterpret_cast<const uint8_t*>(p.name.data()), p.name.size());
    if (g_bind_plant == 1) {
      h = lcp::HashWord(h, p.ok ? p.hash : 0);
      continue;
    }
    if (!Usable(p)) {
      h = lcp::HashWord(h, 0);
      continue;
    }
    if (g_bind_plant != 4) h = lcp::HashWord(h, uint64_t(p.game_format & 255u) << 56 | uint64_t(p.mips & 255u) << 48 | uint64_t(p.width & 0xFFFFu) << 32 | uint64_t(p.height & 0xFFFFu) << 16 | 1u);
    if (g_bind_plant != 2) h = lcp::HashWord(h, HasAlpha(p) ? 2u : 3u);
  }
  last_snap = s.hash, last_id = h ? h : 1, last_plant = g_bind_plant;
  return last_id;
}

// ArenaSet::paint: the set's slots and the snapshot its images hold.
struct Bound {
  std::vector<Slot> slots;
  uint64_t snap = 0;                          // Snapshot::hash of the pictures the set's images hold (the build's, then each Sync's)
  uint64_t ring_gen = 0;                      // moves each time Sync refreshes a ring piece's stored copy: every cache's posed ring is posed again (rf_ring.cpp RingStateFor)
  std::shared_ptr<const lcp::Snapshot> src;   // the build's snapshot, only while the set is being built (Begin .. Built)
  std::unordered_map<std::string, size_t> first;

  void Begin(std::shared_ptr<const lcp::Snapshot> s) {
    slots.clear();
    snap = s ? s->hash : 0;
    first = s ? FirstByName(*s) : std::unordered_map<std::string, size_t>();
    src = std::move(s);
  }
  // A front-end model of the set was made from `m` (rf_c_core.cpp Register, after Put): every texture that holds a picture of the build's snapshot (the shape Apply gave it) becomes a slot.
  void Note(int model, const assets::Model& m) {
    if (!src || model < 0) return;
    for (size_t i = 0; i < m.textures.size(); ++i) {
      const assets::Texture& t = m.textures[i];
      if (t.live || t.faces != 1 || t.game_levels != 0) continue;
      const std::string n = lcp::Lower(t.name);
      const auto it = first.find(n);
      if (it == first.end()) continue;
      const lcp::Pic& p = src->pics[it->second];
      if (!Usable(p) || t.format != lcp::FormatOf(p.game_format) || t.width != p.width || t.height != p.height || t.mips != p.mips) continue;   // (Apply left the file's picture)
      Slot sl;
      sl.model = model, sl.texture = uint32_t(i), sl.name = n, sl.hash = p.hash;
      slots.push_back(std::move(sl));
    }
  }
  void Built() { src.reset(), first.clear(); }
};

// A CPU copy of the set (a ring piece's stored model) holds an older picture than `s` for one of its bound textures.
inline bool Stale(const assets::Model& m, const lcp::Snapshot& s, const std::unordered_map<std::string, size_t>& first) {
  for (const assets::Texture& t : m.textures) {
    if (t.live || t.faces != 1) continue;
    const auto it = first.find(lcp::Lower(t.name));
    if (it == first.end()) continue;
    const lcp::Pic& p = s.pics[it->second];
    if (!Usable(p)) continue;
    if (t.data.size() != p.data->size() || std::memcmp(t.data.data(), p.data->data(), t.data.size()) != 0) return true;
  }
  return false;
}

// Every slot whose picture changed gets the new bytes (one texture made per picture). False = the front end refused one (its image is not of that shape): the caller rebuilds the set.
template <class FE>
inline bool Push(FE& fe, std::vector<Slot>& slots, const lcp::Snapshot& s, const std::unordered_map<std::string, size_t>& first, uint32_t* sent = nullptr) {
  std::unordered_map<size_t, assets::Texture> made;
  bool ok = true;
  for (Slot& sl : slots) {
    const auto it = first.find(sl.name);
    if (it == first.end()) continue;   // (the list lost the name: the identity moved, the set is rebuilt)
    const lcp::Pic& p = s.pics[it->second];
    if (!Usable(p) || (p.hash == sl.hash && g_bind_plant != 3)) continue;
    auto mt = made.find(it->second);
    if (mt == made.end()) mt = made.emplace(it->second, TextureOf(p, sl.name)).first;
    if (fe.UpdateTextureBlocks(sl.model, sl.texture, mt->second)) {
      sl.hash = p.hash;
      if (sent) ++*sent;
    } else {
      ok = false;
    }
  }
  return ok;
}

// The render thread, every frame the built set's signature still matches (rf_c_core.cpp EnsureArenaImpl): nothing when the snapshot is the one the images hold; else the changed pictures go into the
// images, the ring pieces' stored copies take them (car_paint.h Apply) and ring_gen moves (rf_ring.cpp RingStateFor: every cache retires its posed ring models and rebuilds them from the stored
// copy). False = refused: rebuild.
template <class FE, class Set>
inline bool Sync(FE& fe, Set& as, const lcp::Snapshot& s, uint32_t* sent = nullptr) {
  Bound& b = as.paint;
  if (s.hash == b.snap) return true;
  const std::unordered_map<std::string, size_t> first = FirstByName(s);
  const bool ok = Push(fe, b.slots, s, first, sent);
  bool ring = false;
  for (auto& kv : as.ring_piece)
    if (Stale(kv.second.stored, s, first)) {
      lcp::ApplyResult ar;
      lcp::Apply(kv.second.stored, s, ar);
      ring = true;
    }
  if (ring && g_bind_plant != 5) ++b.ring_gen;
  b.snap = s.hash;
  return ok;
}

}  // namespace rdr_scene::rf::c::paintbind
