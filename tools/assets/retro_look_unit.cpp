// retro_look_unit (S115 V3LIGHTPOST, docs\research\s115\V3LIGHTPOST.md): the Arena Viewer's post and retro rules as the writer uses them (src\assets\view\retro_look.h,
// display_curve.h; src\renderer_scene\clear_pick.h), on synthetic leaves shaped as the player's files (no game files, no renderer):
//   * ONE look rule for shipped and created arenas: arena 28 and a created arena with era 1 give the SAME overlay rows (and era 2 / 3 the rows of 33 / 40, era 7 those of 28);
//   * the overlay's rows are the VTGE draw's (rect, grain, four mirrored corners; a zero byte = no layer) and every row passes the 2D reader's check (Quads2DProblem);
//   * the post preset is sub_827F19C0's stores (the flags `== 1`, the scales, the fog ints; id >= 100 or past the list writes nothing; a created arena indexes its real bg);
//   * a viewer record clears to its own row (the importer's black / white), a live record as before; the display curve keeps 0 and 1 and meets the game's measured table.
//   retro_look_unit [--plant era_ignored]     planted twin: LookKey ignores the era (the state before this lane) -> "retro.created_era_same_rows" FAILS
// Exit 0 when every check passes, 1 otherwise ("N checks, M failed" summary).
// check-args:
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/assets/view/display_curve.h"
#include "../../src/assets/view/retro_look.h"
#include "../../src/renderer_scene/clear_pick.h"

using namespace rdr_scene;
namespace retro = view::retro;

static int g_checks = 0, g_failed = 0;
static void Check(bool ok, const char* name, const std::string& detail = std::string()) {
  ++g_checks;
  if (!ok) ++g_failed;
  std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", name, detail.empty() ? "" : "  ", detail.c_str());
}

// misc01_Start p0/2 shaped: 12-byte head (LE count at +4), 108-byte rows, key at +4, bytes +41 / +42 / +43.
static std::vector<uint8_t> Stg() {
  struct R { int key, a, b, c; };
  const R rows[] = {{5, 0, 0, 0}, {28, 70, 200, 180}, {33, 30, 140, 80}, {40, 15, 100, 0}, {200, 0, 0, 0}};
  const uint32_t n = sizeof rows / sizeof rows[0];
  std::vector<uint8_t> b(12 + 108 * n, 0);
  std::memcpy(b.data() + 4, &n, 4);
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t* r = b.data() + 12 + 108 * i;
    r[4] = uint8_t(rows[i].key), r[41] = uint8_t(rows[i].a), r[42] = uint8_t(rows[i].b), r[43] = uint8_t(rows[i].c);
  }
  return b;
}

static void PutBe(std::vector<uint8_t>& b, size_t o, uint32_t v) { b[o] = uint8_t(v >> 24), b[o + 1] = uint8_t(v >> 16), b[o + 2] = uint8_t(v >> 8), b[o + 3] = uint8_t(v); }
static uint32_t FBits(float f) { uint32_t v; std::memcpy(&v, &f, 4); return v; }
// A p0/102/N leaf (EDAT at +8, count at +20, pointer array at 8 + [+32]) of `count` records of `words` words; record i's words come from `fill(i, w)`.
template <class Fill>
static std::vector<uint8_t> Leaf(uint32_t count, uint32_t words, Fill fill) {
  const size_t arr = 36, recs = arr + 4 * count;
  std::vector<uint8_t> b(recs + 4 * words * count, 0);
  std::memcpy(b.data() + 8, "EDAT", 4);
  PutBe(b, 20, count), PutBe(b, 32, uint32_t(arr - 8));
  for (uint32_t i = 0; i < count; ++i) {
    const size_t r = recs + 4 * words * i;
    PutBe(b, arr + 4 * i, uint32_t(r - 8));
    for (uint32_t w = 0; w < words; ++w) PutBe(b, r + 4 * w, fill(i, w));
  }
  return b;
}
static float SF(const uint32_t* s, uint32_t off) { float f; std::memcpy(&f, &s[off / 4], 4); return f; }
static bool Near(float a, float b, float e = 1e-6f) { return std::fabs(a - b) <= e * std::fmax(1.f, std::fabs(b)); }

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  for (int i = 1; i < argc; ++i)
    if (!std::strcmp(argv[i], "--plant") && i + 1 < argc && !std::strcmp(argv[i + 1], "era_ignored")) retro::g_plant.store(1);

  // 1. the look key: one rule
  Check(retro::LookKey(28, 0) == 28 && retro::LookKey(5, 0) == 5 && retro::LookKey(45, 0) == 45, "retro.key_shipped_is_id");
  Check(retro::LookKey(205, 1) == 28 && retro::LookKey(205, 2) == 33 && retro::LookKey(205, 3) == 40 && retro::LookKey(205, 7) == 28, "retro.key_created_era", "28 / 33 / 40, above 3 -> 28 (sub_8342AA30)");
  Check(retro::LookKey(205, 0) == 205, "retro.key_created_no_era");

  // 2. arena 28 and a created arena with era 1: the same overlay rows
  const std::vector<uint8_t> stg = Stg();
  const auto rows_of = [&](int arena, int era, uint64_t frame) {
    std::vector<Quad2D> r;
    int a[3];
    if (retro::StgBytes(stg, retro::LookKey(arena, era), a)) retro::VtgeRows(a, frame, r);
    return r;
  };
  const std::vector<Quad2D> r28 = rows_of(28, 0, 10), rc1 = rows_of(207, 1, 10);
  Check(r28.size() == 6, "retro.arena28_six_rows", std::to_string(r28.size()) + " rows (rect, grain, four corners)");
  Check(r28.size() == rc1.size() && !r28.empty() && std::memcmp(r28.data(), rc1.data(), sizeof(Quad2D) * r28.size()) == 0, "retro.created_era_same_rows",
        "arena 28 vs created 207 era 1: " + std::to_string(r28.size()) + " vs " + std::to_string(rc1.size()) + " rows");
  const std::vector<Quad2D> rc3 = rows_of(207, 3, 10), r40 = rows_of(40, 0, 10);
  Check(rc3.size() == 2 && rc3.size() == r40.size() && std::memcmp(rc3.data(), r40.data(), sizeof(Quad2D) * rc3.size()) == 0, "retro.era3_is_arena40", "rect + grain, no vignette (byte +43 = 0)");
  Check(rows_of(207, 0, 10).empty() && rows_of(5, 0, 10).empty(), "retro.no_overlay_without_key", "a created arena with no era, arena 5");
  Check(Quads2DProblem(r28).empty(), "retro.rows_valid", Quads2DProblem(r28));
  bool shape = r28.size() == 6 && r28[0].kind == kQkRect && std::fabs(r28[0].color[3] - 70.f / 255.f) < 1e-6f && r28[1].kind == kQkSprite && r28[1].verts[2][1] == 1280.f &&
               r28[1].verts[2][3] == 15.f && r28[1].address == 0 && std::fabs(r28[1].color[3] - 200.f / 255.f) < 1e-6f;
  for (size_t i = 2; shape && i < 6; ++i) shape = r28[i].tex_key[0] == retro::kCornerKey && std::fabs(r28[i].color[3] - 180.f / 255.f) < 1e-6f;
  Check(shape, "retro.rows_shape", "rect alpha 70, grain 1280 x 1280 uv 0..15 wrap alpha 200, corners alpha 180");
  // the corner texture's dark corner (its uv 0, 0) sits at each screen corner
  bool corners = r28.size() == 6;
  for (size_t i = 2; corners && i < 6; ++i) {
    const Quad2D& q = r28[i];
    for (int v = 0; v < 4; ++v) {
      const bool at_x = q.verts[v][0] == 0.f || q.verts[v][0] == 1280.f, at_y = q.verts[v][1] == 0.f || q.verts[v][1] == 720.f;
      if (at_x && at_y) corners = corners && q.verts[v][3] == 0.f && q.verts[v][4] == 0.f;
    }
  }
  Check(corners, "retro.corner_mirrored", "uv (0, 0) at the screen corner of each vignette quad");
  // review: the picture is held as the game's code holds it (sub_82594808: timer += the tick step, reset at the ctor's period 3; the game's own scene at 30 = 2 updates = 66.7 ms),
  // at the viewer's 60 Hz frames 4 frames (vintage_grain_rate_core.h GrainPeriod, the game build's own compensation), not the capture's 2.
  Check(rows_of(28, 0, 0)[1].tex_key[0] == retro::kGrainKey && rows_of(28, 0, 3)[1].tex_key[0] == retro::kGrainKey && rows_of(28, 0, 4)[1].tex_key[0] == retro::kGrainKey + 1 &&
            rows_of(28, 0, 8)[1].tex_key[0] == retro::kGrainKey + 2 && rows_of(28, 0, 12)[1].tex_key[0] == retro::kGrainKey, "retro.grain_flipbook", "frame / 4 mod 3 (66.7 ms a picture)");

  // 3. the post preset (sub_827F19C0)
  std::vector<uint8_t> leaves[5];
  leaves[0] = Leaf(100, 6, [](uint32_t i, uint32_t w) { return w < 3 ? uint32_t(i == 50 && w == 0) : FBits(w == 3 ? 15.f : w == 4 ? 19.f : 78.f); });
  leaves[1] = Leaf(100, 29, [](uint32_t, uint32_t w) { return w == 0 ? 1u : FBits(w == 1 ? 8000.f : w == 11 ? 30.f : w == 23 ? 600.f : 0.f); });
  leaves[2] = Leaf(100, 4, [](uint32_t i, uint32_t w) { const bool retro_arena = i >= 28 && i <= 42; return w == 0 ? uint32_t(retro_arena) : FBits(w == 1 ? -25.f : w == 2 ? 10.f : 18.f); });
  leaves[3] = Leaf(100, 2, [](uint32_t, uint32_t) { return 0u; });
  leaves[4] = Leaf(100, 10, [](uint32_t i, uint32_t w) { const uint32_t row[10] = {1, 0, 40, 55, 55, 0, 0, 0, 8, 99300}; return i == 27 ? 0u : row[w]; });
  uint32_t s[kPostSettingsWords] = {};
  retro::ApplyPreset(leaves, 28, s);
  Check(s[208 / 4] == 1 && Near(SF(s, 212), -0.25f) && Near(SF(s, 216), 0.10f) && Near(SF(s, 220), 0.18f), "post.sepia", "S+208 = 1, colour x 0.01");
  Check(s[656 / 4] == 1 && Near(SF(s, 676), 0.40f) && Near(SF(s, 680), 0.55f) && Near(SF(s, 688), 0.08f) && Near(SF(s, 692), 0.993f, 1e-5f), "post.fog", "S+656, c27 x 0.01, S+688 x 0.01, S+692 x 1e-5");
  Check(s[176 / 4] == 0 && Near(SF(s, 188), 0.15f) && Near(SF(s, 196), 0.78f), "post.hdr_words");
  Check(s[4 / 4] == 1 && Near(SF(s, 20), 0.8f) && Near(SF(s, 8), 0.9956f) && Near(SF(s, 128), 30e-5f, 1e-5f) && Near(SF(s, 60), 600.f), "post.dof_block_as_loaded");
  uint32_t s50[kPostSettingsWords] = {};
  retro::ApplyPreset(leaves, 50, s50);
  Check(s50[176 / 4] == 1 && s50[208 / 4] == 0, "post.flag_is_word_eq_1");
  uint32_t s27[kPostSettingsWords] = {};
  retro::ApplyPreset(leaves, 27, s27);
  Check(s27[656 / 4] == 0, "post.fog_off_row");
  uint32_t big[kPostSettingsWords] = {};
  retro::ApplyPreset(leaves, 100, big);
  bool none = true;
  for (uint32_t w : big) none = none && w == 0;
  Check(none, "post.id_100_writes_nothing");
  Check(assets::arena_lm::RemapId(207, 97) == 97 && assets::arena_lm::RemapId(207, -1) == 99 && assets::arena_lm::RemapId(28, -1) == 28, "post.created_indexes_bg");

  // 4. the clear colour: the viewer's record is Live (S115 V2ROWS) and its drawer runs with the game's clear switch on (scene_draw_own.cpp OwnScene): its own row is taken
  float c[4];
  std::vector<StageLookRow> clr(1);
  clr[0].kind = kSlClearColor, clr[0].flags = 1, clr[0].col[0] = clr[0].col[1] = clr[0].col[2] = 1.f;
  clear_pick::Pick(clr, true, true, c);
  Check(c[0] == 1.f && c[1] == 1.f && c[2] == 1.f && c[3] == 1.f, "clear.live_row_taken", "the viewer's white pass");
  clear_pick::Pick(clr, true, false, c);
  Check(std::fabs(c[0] - 0.12f) < 1e-6f, "clear.switch_off_slate", "the header default (the offline rigs): the slate, whatever the row");
  clear_pick::Pick(std::vector<StageLookRow>(), true, true, c);
  Check(c[0] == 0.f && c[1] == 0.f && c[2] == 0.f, "clear.live_no_row_black");

  // 5. the display curve
  uint8_t t[1024];
  view::display_curve::Table(t);
  Check(t[0] == 0 && t[4 * 255] == 255 && view::display_curve::Decode(0.f) == 0.f && std::fabs(view::display_curve::Decode(1.f) - 1.f) < 1e-6f, "curve.ends_fixed", "black / white stay exact");
  Check(t[4 * 16] == 6 && t[4 * 64] == 48 && t[4 * 128] == 115 && t[4 * 192] == 185 && std::abs(int(t[4 * 32]) - 16) <= 1, "curve.game_points", "16->6, 32->16 (+-1), 64->48, 128->115, 192->185");
  bool inv = true;
  for (int i = 0; i <= 20; ++i) inv = inv && std::fabs(view::display_curve::Encode(view::display_curve::Decode(float(i) / 20.f)) - float(i) / 20.f) < 1e-4f;
  Check(inv, "curve.inverse");

  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
