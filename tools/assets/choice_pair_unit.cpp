// S105 C4 / S111 PROPPICK: the effect picker never pairs a vertex shader with a fragment whose interface differs (the layout switch FX_SPECULAR / FX_SPEC on one stage only, with a renamed slot).
// The REAL ChooseEffect runs (this file #includes src\renderer_scene\front_end.cpp, as technique_census.cpp does; renderer symbols it never calls stay unresolved).
//   choice_pair_unit          sweep every effect name (every '_' prefix of every variant name: yDefault, yAudience, yBG_Default ...) x material wants (lightmap / spec / specmap / normal / alpha_test / skinned) on the
//                              SCORED path (technique -1): every Ok pick with a renamed slot agrees on FX_SPECULAR / FX_SPEC; the stage-screen case (yBG_Default, spec, no light map) must pick a pair that agrees. Exit 0 = pass.
//   choice_pair_unit --game DIR  + the table-picked arms (yBG_ screens x technique; yProp_ x technique x skinned x light map): every pick agrees, every table pick binds the row's own vertex variant (pass =
//                              technique_pick::ModelPass; a row naming a not-fed option counts as a stand-in), the ring post and the rigid post are the game's T0 pass 1 / pass 0 pairs.
//   choice_pair_unit --game DIR --plant-table-vs  S111 PROPPICK twin (TableVsPlant: a table pick's vertex variant scored against the row's pixel one, no define guard): exits 0 only when the ring post, the rigid
//                              post or the table-VS check catches it. (The C4 guard and its twins --plant / --plant-wide are gone with S111 PROPPICK: docs\research\s111\PROPPICK.md.)
// Build: tools\assets\build_choice_pair_unit.ps1. Exit 0 = pass, 1 = failed, 2 = usage.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define XXH_INLINE_ALL
#include <xxhash.h>

#include "../../src/renderer_scene/front_end.cpp"   // the unit under test
#include "../../src/assets/asset_load.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>

namespace {

bool BuildTable(launcher::GameFiles& files) {   // = technique_census.cpp BuildTable = live_assets.cpp read_rule::BuildEffectTable (the effect part)
  assets::pac::Pac p;
  std::string err;
  if (!assets::pac::Open(files, "pac\\_startup.pac", p, err)) return std::fprintf(stderr, "no pac\\_startup.pac: %s\n", err.c_str()), false;
  auto table = std::make_shared<rdr_scene::read_rule::EffectTable>();
  const auto hash = [](const uint8_t* d, size_t n) { return uint64_t(XXH3_64bits(d, n)); };
  for (const assets::pac::Pach& pach : p.pachs)
    for (const assets::pac::Ent& e : pach.ents) {
      const assets::Bytes dec = assets::pac::Decode(p.bytes.data() + e.off, e.size);
      static const uint8_t kMagic[3] = {0x10, 0x2A, 0x11};
      if (dec.size() < 16 || std::search(dec.begin(), dec.end(), kMagic, kMagic + 3) == dec.end()) continue;
      rdr_scene::read_rule::EffectTable part;
      if (!rdr_scene::read_rule::ParseEffectLeaf(dec.data(), dec.size(), hash, part)) continue;
      for (auto& kv : part) table->emplace(kv.first, std::move(kv.second));
    }
  if (table->empty()) return std::fprintf(stderr, "no effect table parsed\n"), false;
  rdr_scene::read_rule::PublishEffectTable(std::move(table));
  return true;
}

bool Disagrees(const rdr_scene::FxChoice& c) {
  using namespace rdr_scene;
  const fxt::VariantTable* v = T().by_index[size_t(c.vs)];
  const fxt::VariantTable* f = T().by_index[size_t(c.ps)];
  return v && f && (HasDefine(*f, "FX_SPECULAR") != HasDefine(*v, "FX_SPECULAR") || HasDefine(*f, "FX_SPEC") != HasDefine(*v, "FX_SPEC"));   // S111 CAAPOSTCAST: FX_SPEC = fx_prop's spelling
}

std::string Describe(const rdr_scene::FxChoice& c) {
  return std::string(rdr::fx::kVariants[size_t(c.vs)].name) + " + " + rdr::fx::kVariants[size_t(c.ps)].name;
}

// renamed slots of a pair = the guard's own count (a fragment interpolator found at the vertex stage's location under another name)
int RenamedOf(const rdr_scene::FxChoice& c) {
  using namespace rdr_scene;
  const fxt::VariantTable& vt = *T().by_index[size_t(c.vs)];
  const fxt::VariantTable& ft = *T().by_index[size_t(c.ps)];
  int r = 0;
  for (uint32_t k = 0; k < ft.interp_count; ++k)
    for (uint32_t j = 0; j < vt.interp_count; ++j)
      if (vt.interps[j].location == ft.interps[k].location) r += std::strcmp(vt.interps[j].name, ft.interps[k].name) != 0;
  return r;
}

// S111 PROPPICK: does the table row's vertex hash `h` name registry variant v? (kHashes is sorted by hash; one microcode hash can list several variants, and one variant several hashes)
bool RowNamesVariant(uint64_t h, int v) {
  const auto* first = std::begin(rdr::fx::kHashes);
  const auto* last = std::end(rdr::fx::kHashes);
  for (const auto* it = std::lower_bound(first, last, h, [](const rdr::fx::HashEntry& e, uint64_t x) { return e.hash < x; }); it != last && it->hash == h; ++it)
    if (int(it->variant) == v) return true;
  return false;
}

// S111 PROPPICK: does the row's vertex variant carry an option the front end does not feed yet (technique_pick::NotFedVsOption)? Then our pick is its fed twin, a counted stand-in.
bool RowVsNotFed(uint64_t h, const std::string& effect) {
  const int rv = rdr_scene::VertexOfHash(h, effect);
  if (rv < 0) return false;
  const std::string all = std::string(" ") + (rdr_scene::T().by_index[size_t(rv)]->defines ? rdr_scene::T().by_index[size_t(rv)]->defines : "") + " ";
  return all.find(" FX_SPEC_FADE ") != std::string::npos || all.find(" FX_EDGE_FADE ") != std::string::npos;
}

}  // namespace

int main(int argc, char** argv) {
  using namespace rdr_scene;
  bool table_vs_plant = false;
  std::string game;
  for (int i = 1; i < argc; ++i) {
    if (std::string(argv[i]) == "--plant-table-vs") table_vs_plant = true;   // S111 PROPPICK
    else if (std::string(argv[i]) == "--game" && i + 1 < argc) game = argv[++i];
    else return std::fprintf(stderr, "usage: choice_pair_unit [--game DIR] [--plant-table-vs]\n"), 2;
  }
  if (table_vs_plant && game.empty()) return std::fprintf(stderr, "--plant-table-vs needs --game DIR (the effect table)\n"), 2;
  // --game DIR: the game's effect table (the technique-picked pixel variant: how a stage screen got the base fragment); without it only the table-free pick is swept
  if (!game.empty()) {
    launcher::GameFiles files;
    files.SetRoot(game);
    if (!BuildTable(files)) return 2;
  }
  // entry: rdr_scene::ChooseEffect (the real picker; the production caller is FrontEnd::BindMaterial, front_end.cpp)
  // The effect table is read as live_assets.cpp BuildEffectTable does (the same ParseEffectLeaf over _startup.pac), so the table-picked pixel variant is the one the game build gets.
  if (table_vs_plant) rdr_scene::TableVsPlant() = true;   // S111 PROPPICK twin: no row vertex variant (the scored VS against the row's pixel one)

  // the planted case: a stage screen (diffuse, no light map, a highlight) in the default BG effect
  MaterialWants screen;
  screen.diffuse = true;
  screen.page_available = true;
  screen.spec = true;
  const FxChoice pc = ChooseEffect("yBG_Default", screen);
  std::printf("planted case yBG_Default spec / no light map: %s\n", pc.Ok() ? Describe(pc).c_str() : ("no pick: " + pc.why_not).c_str());
  bool planted_disagrees = pc.Ok() && Disagrees(pc);
  size_t tech_picks = 0, tech_bad = 0;
  if (!game.empty()) {   // the table-picked arm: stage-screen effects, every technique word, a highlight and no light map (the TRN4 planted screen)
    for (const char* eff : {"yBG_Default", "yBG_UVScroll", "yBG_BumpMap"})
      for (int tq = 0; tq < 256; ++tq) {
        MaterialWants w = screen;
        w.technique = tq;
        const FxChoice c = ChooseEffect(eff, w);
        if (!c.Ok()) continue;
        ++tech_picks;
        if (Disagrees(c)) {
          if (tech_bad++ < 6) std::printf("DISAGREE (table) %s technique %d: %s\n", eff, tq, Describe(c).c_str());
          if (std::string(eff) == "yBG_Default") planted_disagrees = true;
        }
      }
    std::printf("table sweep: %zu picks, %zu disagree on FX_SPECULAR\n", tech_picks, tech_bad);
  }
  // S111 CAAPOSTCAST: the yProp_ spelling (FX_SPEC: fx_prop.glsl moves the colour from location 1 to 3 when the vertex stage carries normal + view). The table-picked arm: every yProp_ effect x technique x
  // skinned / rigid, a highlight asked, the light map where the name is LM. Planted case: the created arena's ring post (parts_ring 1050 mesh 1: yProp_Default technique 0, skinned, spec_lev 1.5); the game's
  // T0 "Lambert" pass 1 is yProp_Default_skinned_vertex + yProp_Default_base_fragment (py -I tools\shaders\effect_table.py --effect yProp_Default --list).
  size_t prop_picks = 0, prop_bad = 0, vs_off = 0, vs_stand_in = 0;
  bool post_ok = true, rigid_ok = true, stand_ok = true;
  const auto table_now = read_rule::EffectTableNow();
  if (!game.empty()) {
    // (review: lm 1 on a non-LM name = the LM twin route, ChooseEffect's first candidate LmTwin(effect): yProp_Default with a light map asks yProp_DefaultLM's row, whose T0 pair the old guard also let through)
    // (PROPPICK review: + yProp_BumpMap / BumpMapLM, a normal map fed: their T3..T5 rows name the spec_fade vertex variant, the only table rows that take the not-fed stand-in, technique_pick::NotFedVsOption)
    for (const char* eff : {"yProp_Default", "yProp_DefaultLM", "yProp_Reflect", "yProp_ReflectLM", "yProp_BumpMap", "yProp_BumpMapLM"})
      for (int lm = 0; lm < 2; ++lm)
      for (int sk = 0; sk < 2; ++sk)
        for (int tq = 0; tq < 256; ++tq) {
          MaterialWants w;
          w.diffuse = true;
          w.page_available = true;
          w.lightmap = lm != 0 || std::strstr(eff, "LM") != nullptr;
          w.spec = true;
          w.normal = std::strstr(eff, "BumpMap") != nullptr;
          w.skinned = sk != 0;
          w.technique = tq;
          const FxChoice c = ChooseEffect(eff, w);
          if (!c.Ok()) continue;
          ++prop_picks;
          if (Disagrees(c) && RenamedOf(c) > 0) {
            if (prop_bad++ < 12) std::printf("DISAGREE (prop table) %s technique %d skinned %d light map %d: %s\n", eff, tq, sk, int(w.lightmap), Describe(c).c_str());
            planted_disagrees = true;
          }
          if (c.tech_picked && !c.tech_fallback && table_now) {   // S111 PROPPICK: a table pick binds the row's own vertex variant (pass = technique_pick::ModelPass: row 1 skinned, row 0 rigid; no vertex-LM / planar wants here)
            const read_rule::PassShaders* row = technique_pick::RowOf(*table_now, c.effect, uint32_t(tq), technique_pick::ModelPass(read_rule::Lower(c.effect), w.skinned));
            if (row && row->vs_ok && !RowNamesVariant(row->vs, c.vs) && RowVsNotFed(row->vs, c.effect)) ++vs_stand_in;
            else if (!row || !row->vs_ok || !RowNamesVariant(row->vs, c.vs)) {
              if (vs_off++ < 12) std::printf("NOT THE TABLE VS (prop table) %s technique %d skinned %d light map %d: %s\n", eff, tq, sk, int(w.lightmap), Describe(c).c_str());
            }
          }
        }
    MaterialWants post;
    post.diffuse = true;
    post.page_available = true;
    post.spec = true;
    post.skinned = true;
    post.technique = 0;
    const FxChoice p = ChooseEffect("yProp_Default", post);
    post_ok = p.Ok() && std::strcmp(rdr::fx::kVariants[size_t(p.vs)].name, "yProp_Default_skinned_vertex") == 0 && std::strcmp(rdr::fx::kVariants[size_t(p.ps)].name, "yProp_Default_base_fragment") == 0;
    std::printf("prop table sweep: %zu picks, %zu disagree on FX_SPEC; ring post (yProp_Default T0 skinned, highlight asked): %s (the game's: yProp_Default_skinned_vertex + yProp_Default_base_fragment) %s\n", prop_picks, prop_bad,
                p.Ok() ? Describe(p).c_str() : ("no pick: " + p.why_not).c_str(), post_ok ? "ok" : "WRONG");
    if (p.Ok() && Disagrees(p)) planted_disagrees = true;
    // S111 PROPPICK: the rigid twin (CAAPOSTCAST review: 35 evtobj meshes, yProp_Default T0 rigid, a highlight asked): the game's T0 pass 0 = yProp_Default_base_vertex + yProp_Default_base_fragment
    MaterialWants rigid = post;
    rigid.skinned = false;
    const FxChoice rp = ChooseEffect("yProp_Default", rigid);
    rigid_ok = rp.Ok() && std::strcmp(rdr::fx::kVariants[size_t(rp.vs)].name, "yProp_Default_base_vertex") == 0 && std::strcmp(rdr::fx::kVariants[size_t(rp.ps)].name, "yProp_Default_base_fragment") == 0;
    std::printf("rigid post (yProp_Default T0 rigid, highlight asked): %s (the game's: yProp_Default_base_vertex + yProp_Default_base_fragment) %s; table picks whose vertex variant is not the row's: %zu (+ %zu fed twins of a not-fed row VS)\n",
                rp.Ok() ? Describe(rp).c_str() : ("no pick: " + rp.why_not).c_str(), rigid_ok ? "ok" : "WRONG", vs_off, vs_stand_in);
    // PROPPICK review: the not-fed stand-in (technique_pick::NotFedVsOption). yProp_BumpMap T5 (the census's 60 arena meshes): the game's rows are spec_fade_vertex (pass 0) / skinned_spec_fade_vertex (pass 1)
    // + normal_gloss_fragment; FX_SPEC_FADE is not fed (Unsupported), so the draw is the row's pixel variant with the fed twin of the row's vertex one, a table pick, never the counted sampler fallback.
    for (int sk = 0; sk < 2; ++sk) {
      MaterialWants bump;
      bump.diffuse = true;
      bump.page_available = true;
      bump.normal = true;
      bump.spec = true;
      bump.skinned = sk != 0;
      bump.technique = 5;
      const FxChoice bc = ChooseEffect("yProp_BumpMap", bump);
      const char* want_vs = sk ? "yProp_BumpMap_skinned_vertex" : "yProp_BumpMap_base_vertex";
      const bool one = bc.Ok() && bc.tech_picked && !bc.tech_fallback && std::strcmp(rdr::fx::kVariants[size_t(bc.vs)].name, want_vs) == 0 && std::strcmp(rdr::fx::kVariants[size_t(bc.ps)].name, "yProp_BumpMap_normal_gloss_fragment") == 0;
      stand_ok = stand_ok && one;
      std::printf("not-fed stand-in (yProp_BumpMap T5 skinned %d, a normal map): %s%s (want %s + yProp_BumpMap_normal_gloss_fragment, a table pick) %s\n", sk, bc.Ok() ? Describe(bc).c_str() : ("no pick: " + bc.why_not).c_str(),
                  bc.tech_fallback ? " [sampler fallback]" : "", want_vs, one ? "ok" : "WRONG");
    }
    if (vs_stand_in == 0) stand_ok = false, std::printf("not-fed stand-in: the prop table sweep counted no fed twin of a not-fed row VS (yProp_BumpMap T3..T5 should): WRONG\n");
  }

  // the sweep: every effect name x the wants grid. Names = every '_' prefix of every variant name (review F2: the first-two-tokens rule never asked the one-token effects yDefault / yAudience).
  // The names are the effect sources' stems (src\renderer\shaders\fx\*.fx.json, as gen_fx_tables reads them): the real effect names, never a bare prefix such as "yBG" that no material names.
  std::set<std::string> effects;
  {
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "src" / "renderer" / "shaders" / "fx";
    for (const auto& de : std::filesystem::directory_iterator(dir, ec)) {
      const std::string fn = de.path().filename().string();
      if (fn.size() > 8 && fn.compare(fn.size() - 8, 8, ".fx.json") == 0) effects.insert(fn.substr(0, fn.size() - 8));
    }
    if (effects.empty()) return std::fprintf(stderr, "no effect sources under %s\n", dir.string().c_str()), 2;
  }
  size_t picks = 0, none = 0, bad = 0;
  for (const std::string& e : effects)
    for (int m = 0; m < 64; ++m) {
      MaterialWants w;
      w.diffuse = true;
      w.page_available = true;
      w.lightmap = m & 1;
      w.spec = m & 2;
      w.specmap = m & 4;
      w.normal = m & 8;
      w.alpha_test = m & 16;
      w.skinned = m & 32;
      const FxChoice c = ChooseEffect(e, w);
      if (!c.Ok()) { ++none; continue; }
      ++picks;
      if (Disagrees(c) && RenamedOf(c) > 0) {   // a disagreement with no renamed slot is the same layout (yDefault: fragment-only FX_SPECULAR), not a fault
        if (bad++ < 12) std::printf("DISAGREE %s wants %d: %s\n", e.c_str(), m, Describe(c).c_str());
      }
    }
  std::printf("sweep: %zu effect names, %zu picks, %zu without a pick, %zu disagree on FX_SPECULAR / FX_SPEC with a renamed slot\n", effects.size(), picks, none, bad);

  if (table_vs_plant) {
    const bool ok = !post_ok || !rigid_ok || vs_off > 0;   // the twin must be caught
    std::printf("%s: the planted picker with no table vertex variant %s\n", ok ? "PASS" : "FAIL", ok ? "is caught (ring post / rigid post / table-VS check)" : "was NOT caught");
    return ok ? 0 : 1;
  }
  // S111 UNIFY5 review (front_end.cpp HasSkinnedProgram): the chunking rule asks the registry for a FX_SKINNED vertex program. Against the name list it replaced (yCh_ / yProp_ / yDefault) it may differ
  // only on effects no loader puts on a skinned mesh (the crowd / flash materials and the caster effects: arena meshes are never skinned, jboy.h); any other difference is a change of what is posed.
  size_t skin_diff = 0;
  for (const std::string& e : effects) {
    const bool old_rule = e.rfind("yCh_", 0) == 0 || e.rfind("yProp_", 0) == 0 || e == "yDefault";
    const bool now = e.rfind("yCh_", 0) == 0 || HasSkinnedProgram(e);   // (front_end.cpp's IsCharEffect || HasSkinnedProgram; IsCharEffect lives in char_effects.cpp, not linked here)
    static const std::set<std::string> kNeverSkinnedMeshes = {"yAudDefault", "yFlashDefault", "yShadowMap", "yPlaneShadowMap", "yRimLightMap"};
    if (old_rule != now && !kNeverSkinnedMeshes.count(e)) {
      if (skin_diff++ < 12) std::printf("SKINNED RULE MOVED %s: name list %d, registry %d\n", e.c_str(), int(old_rule), int(now));
    }
  }
  const bool skin_ok = skin_diff == 0 && HasSkinnedProgram("yDefault") && HasSkinnedProgram("yProp_BumpMap") && !HasSkinnedProgram("yBG_Default") && !HasSkinnedProgram("yProp_Bump");
  std::printf("%s skinned-program rule: %zu effects moved against the name list; yDefault / yProp_BumpMap skinned, yBG_Default / a bare prefix not\n", skin_ok ? "PASS" : "FAIL", skin_diff);
  const bool ok = pc.Ok() && !planted_disagrees && bad == 0 && tech_bad == 0 && prop_bad == 0 && post_ok && rigid_ok && stand_ok && vs_off == 0 && skin_ok;
  std::printf("%s\n", ok ? "PASS: every pick agrees on FX_SPECULAR / FX_SPEC; every table pick binds the row's vertex variant (or its fed twin); the stage screen and the ring posts pair the game's VS / PS" : "FAIL");
  return ok ? 0 : 1;
}
