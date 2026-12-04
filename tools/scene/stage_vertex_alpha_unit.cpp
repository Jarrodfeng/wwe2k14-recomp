// S112 MINIREFL: unit of the stage vertex-alpha rule (src\renderer_scene\stage_vertex_alpha.h) with its planted twin (the old rule: opaque). Pure function, no GPU, no game files.
//   clang++ -std=c++20 -I src tools\scene\stage_vertex_alpha_unit.cpp -o out\tools\stage_vertex_alpha_unit.exe   (tools\scene\build_stage_vertex_alpha_unit.ps1)
// Each case states the game's answer: every stage-group draw is blended + tested (sub_825B9860); the blend shows where the vertex colour alpha falls below 1 (arena 1 slot 214:
// vertex alpha 0..178, the RAW mini-tron's floor reflection). The `s` / `a` slots and the movie keys keep their own rules; an alpha-255 piece stays opaque (a 360 habit).
#include <cstdio>

#include "renderer_scene/stage_vertex_alpha.h"

namespace sva = rdr_scene::stage_vertex_alpha;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++g_fail;
}

static bool OldShows(const assets::Material&, bool) { return false; }   // planted twin: the rule before MINIREFL (a vertex-alpha stage piece drew opaque)

int main() {
  assets::Material refl;   // arena 1 slot 214 mesh 1: yBG_Default, raw_titan02lref (DXT1, no texture alpha), vertex alpha 0..178, tokens `g l(105) n p`
  refl.shader = "yBG_Default", refl.stage_slot = true, refl.vertex_alpha_lt255 = true;
  assets::Material solid = refl;   // a stage piece whose vertex alpha is 255 everywhere: the game's blend is invisible (360 habit)
  solid.vertex_alpha_lt255 = false;
  assets::Material see = refl;     // an `s` slot: the sorted blended list (SZW), not this rule
  see.alpha_blend = true;
  assets::Material glow = refl;    // an `a` slot: additive
  glow.alpha_blend = true, glow.additive = true;
  assets::Material screen = refl;  // a movie key 805 floor copy: not a stage slot (key >= 400), the screens block's blend_inline rule
  screen.stage_slot = false;
  assets::Material dim = solid;    // review: vertex alpha 255 everywhere, MatAmbCol.w 0.5: the game's stage vertex shader multiplies c189.w x c190.w into the output alpha (src\scene\arena_vs_bg.vert alpha_scale)
  dim.ambient[3] = 0.5f;
  assets::Material bright = solid; // review: MatAmbCol.w 1.7 (ALP1 group A): the product is not below 1, the blend changes no pixel
  bright.ambient[3] = 1.7f;

  Check(sva::Shows(refl, false), "a stage piece with vertex alpha < 255 in the opaque group is tested + blended (the reflection fades as in the game)");
  Check(!sva::Shows(solid, false), "a stage piece with vertex alpha 255 everywhere stays opaque and untested (the blend changes no pixel: 360 habit)");
  Check(sva::Shows(dim, false), "review: a stage piece whose MatAmbCol.w x MatDifCol.w is below 1 is tested + blended (the material term of the game's output alpha)");
  Check(!sva::Shows(bright, false), "review: a material product above 1 with vertex alpha 255 stays opaque");
  Check(!sva::Shows(see, false) && !sva::Shows(glow, false), "the `s` / `a` slots keep their own path (sorted / additive)");
  Check(!sva::Shows(screen, false), "a movie key (not a stage slot) keeps the screens rule");
  Check(!sva::Shows(refl, true), "the planted twin (WWE_RDR_PLANT_STAGE_VTX_OPAQUE) draws the reflection opaque");
  Check(OldShows(refl, false) != sva::Shows(refl, false), "PLANT: the old rule is told apart from the new on the reflection piece");
  sva::g_plant_opaque.store(true);
  Check(!sva::Shows(refl, sva::g_plant_opaque.load()), "the plant switch read through the atomic turns the rule off");
  sva::g_plant_opaque.store(false);
  std::printf("%s stage_vertex_alpha_unit: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
