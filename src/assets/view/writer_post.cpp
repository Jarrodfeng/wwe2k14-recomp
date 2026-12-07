// S115 V3LIGHTPOST (docs\research\s115\V3LIGHTPOST.md; VIEWRDR lane V3): the POST family of the viewer's record (scene_writer.h): the post settings row, the clear colour and the final-frame
// 2D rows, each as the game build has them.
//  * kScPostParams (29): the post settings object S of an arena scene: the module on (S+0) and the arena's preset (retro_look.h ApplyPreset = sub_827F19C0, from misc02_ingame.pac
//    p0/102/0..4): the fog / haze (S+656..), the retro arenas' sepia (S+208..+220), the HDR words (S+176..+196). post_from_record.cpp Build reads it (LiveSceneDraw::DrawLive, rsc_draw).
//    NOT written: the depth of field (S+4 stays 0). The game writes the DoF block S+8..+32 EVERY frame from its match / entrance camera controllers (sub_827F14C0 / sub_827418A0: the characters'
//    depths and a preset blend), which the viewer does not run; the preset's own block is only the load-time state those controllers overwrite. A named hole (V3LIGHTPOST.md), not a guess.
//    A scene with no arena (a wrestler alone, the importer's portrait) keeps the module off (S+0 = 0): drawn with no post, as the game's editor / select scenes draw a body.
//  * kScStageLook kSlClearColor: the viewer's background (view::Renderer::SetClearColour, display values) through the inverse display curve (display_curve.h), so it shows as asked after the curve
//    (the record is Live since S115 V2ROWS: clear_pick.h takes its row with the game's clear switch on, which OwnScene sets as the game build does). 0 and 1 map to themselves: the importer's black and white passes stay exact.
//  * kScQuads2D (58): the retro VTGE overlay of the arena's look key (retro_look.h LookKey: shipped arenas 28-45 and a created arena's era, one rule), drawn after the post by final_own.cpp as the
//    game draws its 2D layer; left out with VINTAGE LOOK off (PlayerQuality::film_grain), the game build's switch.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include "stb_image.h"   // (declarations only: pac.h's zlib; the implementation is the seam's)
#include "../arena_lm.h"
#include "../car_sel.h"
#include "../pac.h"
#include "../../renderer_scene/rows_stage_look.h"
#include "../../scene_live/post_settings.h"
#include "../../start_settings.h"
#include "display_curve.h"
#include "loader_seam.h"   // ViewerReadFile
#include "retro_look.h"
#include "scene_writer.h"

namespace view {
namespace {

// The two tables of the player's files the writer reads, once per process (a failed read is not retried: the viewer has no game files, or the test seam).
struct Tables {
  std::mutex mu;
  bool tried = false;
  std::vector<uint8_t> post[5];   // misc02_ingame.pac p0/102/0..4 (T+24 .. T+40)
  std::vector<uint8_t> stg;       // misc01_Start.pac p0/2 (the arena records)
};
Tables& Files() {
  static Tables t;
  return t;
}
void LoadOnce(Tables& f) {
  if (f.tried) return;
  f.tried = true;
  std::vector<uint8_t> raw;
  std::string err;
  assets::pac::Pac p;
  if (ViewerReadFile("pac\\misc02_ingame.pac", raw, err) && assets::pac::OpenBytes(std::move(raw), "pac\\misc02_ingame.pac", p, err) && !p.pachs.empty()) {
    assets::Bytes nb;
    assets::pac::Pach np;
    if (assets::pac::GetNested(p.bytes, p.pachs[0], 102, nb, np))
      for (uint32_t k = 0; k < 5; ++k) f.post[k] = assets::pac::Get(nb, np, k);
  }
  raw.clear();
  p = assets::pac::Pac();
  if (ViewerReadFile("pac\\misc01_Start.pac", raw, err) && assets::pac::OpenBytes(std::move(raw), "pac\\misc01_Start.pac", p, err) && !p.pachs.empty())
    if (const assets::pac::Ent* en = assets::pac::Find(p.pachs[0], 2)) f.stg = assets::pac::Decode(p.bytes.data() + en->off, en->size);
  std::fprintf(stderr, "[writer][post] arena post table %s, arena records %s\n", f.post[4].empty() ? "NOT read (no post preset: fog / sepia off)" : "read",
               f.stg.empty() ? "NOT read (no retro overlay)" : "read");
}

}  // namespace

void WritePost(const Scene& s, rdr_scene::SceneTables& out) {
  // The scene's arena: the bg pac an object of the record is drawn from ("pac\bg\bgNN.pac": the whole arena of today's viewer form and the slots of the game's row form alike;
  // a created arena is bg200..bg249: writer_models.cpp AssetOfLabel). Not the object's name, so the rule holds for both row forms (VIEWRDR V2ROWS).
  int arena = -1;
  for (const rdr_scene::Object& o : out.objects) {
    if (o.asset >= out.assets.size()) continue;
    const std::string pac(out.Str(out.assets[o.asset].pac));
    static const char kPre[] = "pac\\bg\\bg";
    if (pac.rfind(kPre, 0) != 0) continue;
    size_t i = sizeof kPre - 1, digits = 0;
    int n = 0;
    for (; i < pac.size() && pac[i] >= '0' && pac[i] <= '9' && digits < 4; ++i, ++digits) n = n * 10 + (pac[i] - '0');
    if (digits && pac.compare(i, std::string::npos, ".pac") == 0) { arena = n; break; }   // (bgEtc.pac and the like are not an arena)
  }
  rdr_scene::PostParamsRow post;
  post.frame = out.header.guest_frame;   // the row is this record's own (post_from_record.cpp Build: frame or frame - 1)
  post.gsf_code = 1;                     // the arena's own monotone row (the 'gGsf' index -1): the viewer plays no moment tint
  if (arena >= 0) {
    int era = 0, bg = -1;   // a created arena: its era (card +202) and the real bg its venue borrows, from the selection the viewer's created-arena load published (loader_seam_game.cpp LoadCreated)
    const assets::car::Sel sel = assets::car::Current();
    if (assets::car::IsCustomId(arena) && sel.valid && sel.arena == arena) era = sel.era, bg = sel.bg;
    Tables& f = Files();
    std::lock_guard<std::mutex> lk(f.mu);
    LoadOnce(f);
    post.s[0] = 1;   // S+0: the post module runs (an arena scene: a match / an entrance)
    retro::ApplyPreset(f.post, assets::arena_lm::RemapId(arena, bg), post.s);
    post.s[1] = 0;   // S+4: the depth of field: the per-frame controllers' (not run here: see the head of this file)
    int a[3] = {0, 0, 0};
    if (wwe2k14::start::Quality().film_grain && retro::StgBytes(f.stg, retro::LookKey(arena, era), a)) retro::VtgeRows(a, out.header.guest_frame, out.quads2d);
  }
  post.flags = rdr_scene::post_settings::FlagsOf(post, true);
  out.post_params.push_back(post);
  if (!out.quads2d.empty()) out.quad2d_holes = 0;   // the 2D rows of this frame are whole (none seen and dropped)
  rdr_scene::StageLookRow clr;
  clr.kind = rdr_scene::kSlClearColor;
  clr.flags = 1;
  for (int c = 0; c < 3; ++c) clr.col[c] = display_curve::Decode(std::min(std::max(s.look.clear[c], 0.f), 1.f));
  clr.col[3] = 1.f;
  out.stage_look.push_back(clr);
}

}  // namespace view
