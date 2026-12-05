// S112 PLATEEVID (diagnostics only: log lines and a dev-only dump; changes no draw): how an ENTRANCE (event) PROP mesh is really drawn. Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
// Pure: std + assets::Model + tex_dump.h; the unit tools\scene\prop_draw_census_unit.cpp runs THIS code (tools\scene\prop_draw_census_check.py builds it, runs the plants, checks the hooks).
//
// Why (docs\research\s112\NAMEPLATE.md): the belt's nameplate quad shows the metal with no letters while `[wwe2k14][belt_plate] ... plate bound (... ink 3634 texels ...)` says our bound copy
// holds them. The `[scene][blended]` census names arena parts only, and TEXDUMP took only the desk's keys, so nothing recorded how the plate quad is drawn or what picture it holds.
//
// Three hooks feed it:
//   live_assets.cpp (the event prop's load: "evtprop:<id>/<k>")   NotePach: prop id -> the PACH the game's directory gives it
//   rf_props.cpp ApplyWeaponRows (each event-prop call)            DumpKeys: with --wwe2k14_tex_dump naming the key's texture (`nameplate`), the model's live KEY picture (the key set the
//                                                                  bound copy is bound from) as NAME_evt<prop>_key.png, once per holder and picture hash (texdump::FirstKey), in the
//                                                                  TEXDUMP folder (<captures>\NNN_pPID\texdump\, tex_dump.h); NoteModel: the posed model's front-end id -> prop id, entry,
//                                                                  holder, pool, the per-mesh UV range of the bound copy and every material's key (t, plate hash)
// The census (NotePach, NoteModel, Line, the front end's block) runs only under --wwe2k14_prop_census=true (src\prop_census_cvars.h, default off: one atomic load); the key dump only under
// --wwe2k14_tex_dump (its own switch).
//   front_end.cpp FrontEnd::Record (emit, the FINAL draw state)    Line: one `[scene][prop_draw]` line per (prop, entry, mesh, pass) the first time it is drawn and whenever what it draws
//                                                                  with changes (texture, image, blend, alpha test, depth, cull, list, MdlAlpha): at most kMaxLinesPerKey a key, kMaxLines a run
// The line:
//   [scene][prop_draw] first|changed prop P PACH N entry K mesh M rec R part=PART pass S inst I holder 0xH: shader=SH ps=PS | mat X tex T 'NAME' key t KT plate HASH -> image IMG
//     (WxH fmt F, alpha-clear share A) slot0 image IMG0 KIND | blend E src S dst D | atest E ref N/255 func F | depth test E write E cmp C | cull C | MdlAlpha A | list L pos/size, draw Q |
//     uv u U0..U1 v V0..V1 (N verts) | instances N | dump FILE|why | frame F pool=POOL
// (plate = the key's picture hash as `[wwe2k14][belt_plate] ... plate bound (hash ...)` prints it; 0 = the material reads no key; slot0 image KIND = map / white / black / grey / none: the picture the
// draw's sampler slot 0 really holds; list = opaque / blended / rekeyed (the blended list's re-keyed tail, front_end.cpp FirstRekeyed); draw = this Record's emit order)
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

#include "../assets/asset_model.h"
#include "tex_dump.h"

namespace rdr_scene::prop_census {

// Test only (tools\scene\prop_draw_census_unit.cpp): 1 change_blind (a draw whose state changed prints no line: first-draw only), 2 dump_unnamed (the line never names the key's dump file),
// 3 uv_first_vertex (the UV range is taken from the first vertex only), 4 ungated (NoteModel / NotePach ignore the switch: the off path does the work).
inline int g_plant = 0;
// The switch (dev / test only, DEFAULT OFF): src\prop_census_cvars.h registers the reader of --wwe2k14_prop_census; called once, lazily. No reader (a tool build) = off.
using SourceFn = bool (*)();
inline std::atomic<SourceFn> g_source{nullptr};
inline constexpr int kMaxLines = 400;          // a run
inline constexpr int kMaxLinesPerKey = 8;      // a (prop, entry, mesh, pass)

struct MeshUv {
  int src_record = -1;
  float lo[2] = {0, 0}, hi[2] = {0, 0};
  uint32_t verts = 0;
};
struct MatKey {
  int key_t = -1;           // Material::key_diffuse (-1 = the file's own texture)
  uint64_t plate_hash = 0;  // the key set's picture of key_t (0 = not read)
};
struct ModelInfo {
  std::string pool;
  int32_t prop = -1;
  uint32_t entry = 0, holder = 0;
  std::vector<MeshUv> meshes;   // by the bound copy's mesh ordinal
  std::vector<MatKey> mats;     // by material index
};

// What the front end's emit knows at the final draw state (front_end.cpp FrontEnd::Record).
struct Draw {
  int asset = -1;            // the front-end model id (Object::asset)
  int mesh = -1;             // ModelData::Mesh::src (the source mesh ordinal)
  int src_record = -1;
  int pass = 0;
  uint32_t inst = 0;
  std::string part, shader, ps;
  int material = -1, tex = -1;
  std::string tex_name;
  uint32_t image = 0, slot0_image = 0;
  const char* slot0_kind = "none";
  uint32_t w = 0, h = 0;
  int fmt = -1;
  float alpha_clear = 0.f;
  int blend = 0, src = 0, dst = 0;
  int atest = 0, aref255 = 0, afunc = 7;
  int depth_test = 0, depth_write = 0, depth_cmp = 0, cull = 0;
  float alpha = 1.f;
  const char* list = "opaque";
  uint32_t list_pos = 0, list_size = 0, seq = 0, instances = 1;
};

namespace detail {
struct State {
  std::mutex mu;
  std::map<int32_t, int> pach;                  // prop id -> PACH
  std::map<int, ModelInfo> models;              // front-end model id -> its event prop
  std::map<uint64_t, std::string> dumps;        // plate hash -> the PNG DumpKeys wrote
  std::map<std::tuple<int32_t, uint32_t, int, int>, std::pair<std::string, int>> seen;   // (prop, entry, mesh, pass) -> (last signature, lines)
  int lines = 0;
  std::atomic<bool> any{false};
  std::atomic<int> state{0};   // 0 not read, 1 off, 2 on
};
inline State& S() {
  static State s;
  return s;
}
}  // namespace detail

// The switch: one atomic load once read (off = every entry point returns here, before any lock or scan).
inline bool Enabled() {
  detail::State& s = detail::S();
  int st = s.state.load(std::memory_order_acquire);
  if (st == 0) {
    const SourceFn f = g_source.load();
    st = f && f() ? 2 : 1;
    s.state.store(st, std::memory_order_release);
  }
  return st == 2;
}
// On, and an event prop was noted.
inline bool Active() { return Enabled() && detail::S().any.load(std::memory_order_acquire); }

inline void NotePach(int32_t prop, int pach) {
  if (!Enabled() && g_plant != 4) return;
  detail::State& s = detail::S();
  std::lock_guard<std::mutex> lk(s.mu);
  s.pach[prop] = pach;
}

// The posed model `asset` draws event prop `prop` entry `entry` from the bound copy `bound` (its materials' keys bound from `set`). Recomputed only when the asset's pool changes (a new
// bound copy, or a front-end id reused by another prop).
template <class SetT>
inline void NoteModel(int asset, const std::string& pool, int32_t prop, uint32_t entry, uint32_t holder, const SetT* set, const assets::Model& bound) {
  if (asset < 0 || (!Enabled() && g_plant != 4)) return;
  detail::State& s = detail::S();
  std::lock_guard<std::mutex> lk(s.mu);
  auto it = s.models.find(asset);
  if (it != s.models.end() && it->second.pool == pool && it->second.holder == holder) return;
  ModelInfo mi;
  mi.pool = pool, mi.prop = prop, mi.entry = entry, mi.holder = holder;
  for (const assets::Mesh& me : bound.meshes) {
    MeshUv u;
    u.src_record = me.src_record;
    u.verts = uint32_t(me.vertices.size());
    for (size_t i = 0; i < me.vertices.size(); ++i) {
      const float* uv = me.vertices[i].uv0;
      if (i == 0) u.lo[0] = u.hi[0] = uv[0], u.lo[1] = u.hi[1] = uv[1];
      if (g_plant == 3) break;
      for (int a = 0; a < 2; ++a) u.lo[a] = std::min(u.lo[a], uv[a]), u.hi[a] = std::max(u.hi[a], uv[a]);
    }
    mi.meshes.push_back(u);
  }
  for (const assets::Material& m : bound.materials) {
    MatKey k;
    k.key_t = m.key_diffuse;
    if (set && m.key_diffuse >= 0)
      if (const auto* p = set->Find(uint32_t(m.key_diffuse)); p && p->blocks) k.plate_hash = p->hash;
    mi.mats.push_back(k);
  }
  s.models[asset] = std::move(mi);
  s.any.store(true, std::memory_order_release);
}

// S112 RELEASEFULL: the front-end released `asset` (FrontEnd::ReleaseModel) and may reuse the id for another model: its entry goes. Nothing noted yet = one atomic load.
inline void ForgetAsset(int asset) {
  detail::State& s = detail::S();
  if (!s.any.load(std::memory_order_acquire)) return;
  std::lock_guard<std::mutex> lk(s.mu);
  s.models.erase(asset);
}

// The model's live key pictures (the set the bound copy binds from), for every material whose key texture name TEXDUMP wants (--wwe2k14_tex_dump=nameplate), once per holder and picture:
// NAME_evt<prop>_key.png. `stored` = the file model (its materials name the key slots). Off (no --wwe2k14_tex_dump) = one atomic load.
template <class SetT>
inline void DumpKeys(const SetT* set, const assets::Model& stored, uint32_t holder, int32_t prop) {
  if (!set || !texdump::Active()) return;
  for (const assets::Material& dm : stored.materials) {
    if (dm.key_diffuse < 0 || dm.diffuse_name.empty() || !texdump::Wanted(dm.diffuse_name)) continue;
    const auto* kp = set->Find(uint32_t(dm.key_diffuse));
    if (!kp || !kp->blocks || !texdump::FirstKey(holder, kp->hash)) continue;
    assets::Texture kt;
    kt.name = dm.diffuse_name, kt.format = kp->format, kt.width = kp->width, kt.height = kp->height, kt.mips = kp->mips, kt.faces = 1, kt.data = *kp->blocks;
    char note[200];
    std::snprintf(note, sizeof note, "event prop %d holder 0x%08X key t %u plate %016llx: the LIVE KEY the bound copy binds (rf_props.cpp ApplyWeaponRows)", int(prop), unsigned(holder), unsigned(kp->t),
                  static_cast<unsigned long long>(kp->hash));
    const std::string side = "evt" + std::to_string(prop) + "_key";
    std::string file;
    if (texdump::Dump(side.c_str(), kt, note, &file) && g_plant != 2) {
      detail::State& s = detail::S();
      std::lock_guard<std::mutex> lk(s.mu);
      s.dumps[kp->hash] = file;
    }
  }
}

// The census line of one draw, or false (not an event prop, or nothing new for its key, or the cap reached).
inline bool Line(const Draw& d, std::string& out) {
  if (!Active()) return false;
  detail::State& s = detail::S();
  std::lock_guard<std::mutex> lk(s.mu);
  const auto mit = s.models.find(d.asset);
  if (mit == s.models.end()) return false;
  const ModelInfo& mi = mit->second;
  const MeshUv* uv = nullptr;
  for (const MeshUv& u : mi.meshes)
    if (d.src_record >= 0 && u.src_record == d.src_record) { uv = &u; break; }
  if (!uv && d.mesh >= 0 && size_t(d.mesh) < mi.meshes.size()) uv = &mi.meshes[size_t(d.mesh)];
  const MatKey mk = d.material >= 0 && size_t(d.material) < mi.mats.size() ? mi.mats[size_t(d.material)] : MatKey{};
  const auto pit = s.pach.find(mi.prop);
  const int pach = pit != s.pach.end() ? pit->second : -1;
  std::string dump;
  if (mk.plate_hash) {
    const auto dit = s.dumps.find(mk.plate_hash);
    dump = dit != s.dumps.end() ? dit->second : texdump::Active() ? (texdump::Wanted(d.tex_name) ? "not written yet" : "name not in --wwe2k14_tex_dump") : "off (--wwe2k14_tex_dump=" + d.tex_name + ")";
  } else {
    dump = "no key";
  }
  char sig[640];
  std::snprintf(sig, sizeof sig, "shader=%s ps=%s | mat %d tex %d '%s' key t %d plate %016llx -> image %u (%ux%u fmt %d, alpha-clear share %.3f) slot0 image %u %s | blend %d src %d dst %d | atest %d ref %d/255 func %d"
                " | depth test %d write %d cmp %d | cull %d | MdlAlpha %.3f | list %s",
                d.shader.c_str(), d.ps.c_str(), d.material, d.tex, d.tex_name.c_str(), mk.key_t, static_cast<unsigned long long>(mk.plate_hash), d.image, d.w, d.h, d.fmt, double(d.alpha_clear), d.slot0_image,
                d.slot0_kind, d.blend, d.src, d.dst, d.atest, d.aref255, d.afunc, d.depth_test, d.depth_write, d.depth_cmp, d.cull, double(d.alpha), d.list);
  const std::string signature = std::string(sig) + " | dump " + dump;
  auto& seen = s.seen[{mi.prop, mi.entry, d.src_record >= 0 ? d.src_record : d.mesh, d.pass}];
  const bool first = seen.second == 0;
  if (!first && (seen.first == signature || g_plant == 1)) return false;
  if (seen.second >= kMaxLinesPerKey || s.lines >= kMaxLines) return false;
  seen.first = signature, ++seen.second, ++s.lines;
  const std::atomic<uint64_t>* fr = texdump::g_frame.load();
  char head[200], tail[360];
  std::snprintf(head, sizeof head, "[scene][prop_draw] %s prop %d PACH %d entry %u mesh %d rec %d part=%s pass %d inst %u holder 0x%08X: ", first ? "first" : "changed", int(mi.prop), pach, unsigned(mi.entry), d.mesh,
                d.src_record, d.part.c_str(), d.pass, unsigned(d.inst), unsigned(mi.holder));
  std::snprintf(tail, sizeof tail, " %u/%u, draw %u | uv u %.3f..%.3f v %.3f..%.3f (%u verts) | instances %u", d.list_pos, d.list_size, d.seq, uv ? double(uv->lo[0]) : 0.0, uv ? double(uv->hi[0]) : 0.0,
                uv ? double(uv->lo[1]) : 0.0, uv ? double(uv->hi[1]) : 0.0, uv ? uv->verts : 0u, d.instances);
  out = std::string(head) + sig + tail + " | dump " + dump + " | frame " + std::to_string(fr ? fr->load(std::memory_order_relaxed) : 0ull) + " pool=" + mi.pool;
  return true;
}

}  // namespace rdr_scene::prop_census
