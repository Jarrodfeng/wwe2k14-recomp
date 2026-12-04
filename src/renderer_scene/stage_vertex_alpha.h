// S112 MINIREFL (docs/research/s112/MINIREFL.md; ALP1 verdict, docs/research/harness/ALP1.md): the game blends AND alpha-tests every stage-group draw. The group begin
// sub_825B9860 turns blending on (SRC_ALPHA / INV_SRC_ALPHA) and the alpha test on (GEQUAL, reference 1) for all five stage groups, the opaque group 0 included
// (docs/formats/arena_slot_flags.md "S105 SZW"). Where the output alpha is 1 on every pixel that blend is invisible: a 360 habit, and our opaque untested draw stays.
// It SHOWS where the colour alpha falls below 1. The game's stage vertex shaders output alpha = vertex colour alpha (fetched file byte 24, vertex_decode.h GameColour) x c185.x (MdlAlpha)
// x c189.w (MatAmbCol.w) x c190.w (MatDifCol.w) (our ports of the game's microcode: src\scene\arena_vs_bg.vert and its family, alpha_scale), and every yBG_ / yProp_ / yDefault pixel
// variant carries it into its output alpha (fx_bg.glsl / fx_prop.glsl / yDefault.frag). So the material term counts as the vertex one does (review, S112). Those stage pieces are the
// baked floor reflections of the stage screens and their art (the "titan ... ref" slots: arena 1 slot 214, raw_titan02lref / raw_titan2rref1, vertex alpha 0..178 of 255): a faint
// reflection that fades to nothing in the game, a solid full-strength slab when drawn opaque. Reach on the player's files (review census, both looks, arenas 0-80): 22 meshes, the
// 18 of ALP1, arena 53's entrance Wall_Tron (slot 301, `e n`) and the void maps' ground quad (arenas 76 / 77 / 79 slot 0, vertex alpha 0: discarded whole, as the game's test does).
// MdlAlpha (c185.x) is a per-draw value this load-time rule cannot see; a stage slot's is 1.0 in every record read so far (ALP1 U3, open).
// Pure function (no GPU, no state): front_end.cpp YbgTestsAlpha calls it; tools\scene\stage_vertex_alpha_unit.cpp tests it with its planted twin.
#pragma once
#include <atomic>

#include "../assets/asset_model.h"

namespace rdr_scene::stage_vertex_alpha {

// Planted twin (TEST ONLY; never set by the game, no switch: the game's state IS the draw). frame_rig sets it from WWE_RDR_PLANT_STAGE_VTX_OPAQUE (scr_check.py --case stageref --plant):
// the rule before MINIREFL, a stage piece whose only alpha is its vertex colour draws opaque.
inline std::atomic<bool> g_plant_opaque{false};

// True when the game's always-on stage blend changes the picture through the colour alpha: a stage slot (0..399) drawn in the opaque group (no `s` / `a` token: the
// loader leaves alpha_blend / additive clear) whose mesh has a vertex colour alpha below 255 (jboy.h sets vertex_alpha_lt255) or whose MatAmbCol.w x MatDifCol.w is below 1
// (as front_end.cpp GameTestsAlpha's colour_alpha for the yProp class). The caller tests it (GEQUAL 1/255, the alpha twin)
// and the arena pass class then blends it SRC_ALPHA / INV_SRC_ALPHA in the opaque order with its depth write (pass_state.h tested_blends), as the game draws group 0.
inline bool Shows(const assets::Material& m, bool plant) {
  return !plant && m.stage_slot && !m.alpha_blend && !m.additive && (m.vertex_alpha_lt255 || m.ambient[3] * m.diffuse_color[3] < 1.f);
}

}  // namespace rdr_scene::stage_vertex_alpha
