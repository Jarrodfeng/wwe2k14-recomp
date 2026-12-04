// S112 CAALOGO unit: the Create-an-Arena placement overlay store (src\scene_live\caa_overlay.h) on a forged guest: the stage slot models' switch word +604, the encoder's bound fetch-14 picture.
// S112 CAALOGO2: + the ring's covers / post logos and the desk top (the switch's other cases), the mesh -> switched part join (PartOf, MainWeaponOfLabel) and the read rule's array order
// (src\renderer_scene\read_rule.h ArrayOf: the selector before the switch).
// Built and run by tools\scene\caa_overlay_check.py (with its planted twins). 0 game runs, no SDK.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/scene_live/caa_overlay.h"
#include "../../src/renderer_scene/read_rule.h"

namespace co = rdr_scene::live::caaoverlay;
namespace rr = rdr_scene::read_rule;

static int g_fail = 0;
static void Check(bool ok, const char* name, const std::string& why = "") {
  std::printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, why.empty() ? "" : ": ", why.c_str());
  if (!ok) ++g_fail;
}

static std::map<uint32_t, uint32_t> g_words;   // guest words (big-endian in memory), by address
static std::vector<uint8_t> g_phys(1u << 16);  // pixel memory at kPhysBase
static constexpr uint32_t kPhysBase = 0x00100000u;
static int g_phys_reads = 0;

static bool Rd(uint32_t a, void* dst, size_t n) {
  uint8_t* d = static_cast<uint8_t*>(dst);
  for (size_t i = 0; i < n; ++i) {
    const uint32_t addr = a + uint32_t(i), w = addr & ~3u;
    const auto it = g_words.find(w);
    const uint32_t v = it == g_words.end() ? 0u : it->second;
    d[i] = uint8_t(v >> (8 * (3 - (addr & 3))));
  }
  return true;
}
static bool Phys(uint32_t a, uint32_t n, uint8_t* dst) {
  ++g_phys_reads;
  if (a < kPhysBase || a + n > kPhysBase + g_phys.size()) return false;
  std::memcpy(dst, g_phys.data() + (a - kPhysBase), n);
  return true;
}
static void W(uint32_t a, uint32_t v) { g_words[a] = v; }

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::string(argv[i]) == "--plant") {
      const std::string p = argv[i + 1];
      co::g_plant = p == "switch_ignored" ? 1 : p == "next_buffer" ? 2 : p == "gen_ignored" ? 3 : p == "all_slots" ? 4 : p == "ring_ignored" ? 5 : p == "desk_ignored" ? 6 : p == "bind_ignored" ? 7 : p == "skip_noted" ? 8 : 0;
      rr::g_plant_array = p == "overlay_over_selector" ? 1 : 0;
    }
  // S112 CAALOGO2: the read rule's array order (sub_82C04DF0 0x82C05990..0x82C059DC): the selector wins over the switch, so a switched part whose selector is set draws the +388 twin, not the overlay
  Check(rr::ArrayOf(1, true) == 388, "rule.selector_wins", "selector 1 + switch 604 set -> " + std::to_string(rr::ArrayOf(1, true)));
  Check(rr::ArrayOf(0, true) == 392, "rule.switched_takes_392");
  Check(rr::ArrayOf(0, false) == 384 && rr::ArrayOf(1, false) == 388 && rr::ArrayOf(0, false, true) == 396 && rr::ArrayOf(0, true, true) == 392, "rule.plain_order");

  const uint32_t stage = 0x40000000u, enc = 0x41000000u, mgr = 0x41100000u;
  const uint32_t model207 = 0x42000000u, model208 = 0x42001000u, model85 = 0x42002000u;
  const uint32_t wrap0 = 0x43000000u, wrap1 = 0x43001000u, head0 = 0x44000000u, head1 = 0x44001000u;
  // the stage's slot models: 207 switched on, 208 present but off, 85 switched on
  W(stage + co::kSlotModels + 4 * 207, model207), W(model207 + co::kModelSwitch, 1);
  W(stage + co::kSlotModels + 4 * 208, model208), W(model208 + co::kModelSwitch, 0);
  W(stage + co::kSlotModels + 4 * 85, model85), W(model85 + co::kModelSwitch, 1);
  // S112 CAALOGO review: slot 100 is not one the placement switch sub_822A4B18 writes (its map: 85, 206-210, 240-247); a +604 there (another writer's word) is not a placement
  const uint32_t model100 = 0x42003000u;
  W(stage + co::kSlotModels + 4 * 100, model100), W(model100 + co::kModelSwitch, 1);
  // S112 CAALOGO2: the ring table G: the corner cover G+72 (key 1072, category 4) switched on, the post logo G+96 (1080, category 8) present but off, the LOW cover G+80 (1075) on (not a switch model)
  const uint32_t G = 0x46000000u, cover72 = 0x46100000u, post96 = 0x46101000u, cover80 = 0x46102000u;
  W(co::kRingTable, G);
  W(G + 72, cover72), W(cover72 + co::kModelSwitch, 1);
  W(G + 96, post96), W(post96 + co::kModelSwitch, 0);
  W(G + 80, cover80), W(cover80 + co::kModelSwitch, 1);
  // S112 CAALOGO2: the weapon table: row 1 word 2 = a desk top (id 107) switched on, row 3 word 0 = the desk (id 6) with +604 set (category 14: never switched by the placement), a null word between
  const uint32_t top = 0x47000000u, topModel = 0x47100000u, desk = 0x47001000u, deskModel = 0x47101000u;
  W(co::kWeaponTable + 24 * 1 + 4 * 2, top), W(top + co::kObjId, 107), W(top + co::kObjModel, topModel), W(topModel + co::kModelSwitch, 1);
  W(co::kWeaponTable + 24 * 3, desk), W(desk + co::kObjId, 6), W(desk + co::kObjModel, deskModel), W(deskModel + co::kModelSwitch, 1);
  // the paint manager and its encoder: a placement picture, the toggle after one run = 1 (so the bound buffer is 0)
  W(co::kPaintMgr, mgr), W(mgr + co::kMgrEncoder, enc), W(enc + co::kEncPlacement, 0x45000000u), W(enc + co::kEncToggle, 1);
  W(enc + co::kEncBuffers, wrap0), W(enc + co::kEncBuffers + 4, wrap1);
  W(wrap0 + 88, head0);   // +80 empty: the second choice of sub_82BD4288
  W(wrap1 + 80, head1);
  const auto fetch = [](uint32_t head, uint32_t base) {
    W(head + 28, 1u << 22);                                   // linear, pitch 32 texels
    W(head + 32, base | 6u);                                  // k_8_8_8_8, no swap
    W(head + 36, 31u | (31u << 13));                          // 32 x 32
    W(head + 40, rdr_scene::live::guest_tex::kBgraIdentitySwizzle << 1);
    W(head + 44, 0), W(head + 48, 1u << 9);                   // 2D
  };
  fetch(head0, kPhysBase), fetch(head1, kPhysBase + 0x8000u);
  for (uint32_t i = 0; i < 32 * 32; ++i) g_phys[4 * i + 3] = i == 33 ? 255 : 0, g_phys[4 * i] = 10;            // buffer 0: one opaque texel (the selected logo)
  for (uint32_t i = 0; i < 32 * 32; ++i) g_phys[0x8000 + 4 * i + 3] = 255, g_phys[0x8000 + 4 * i] = 99;       // buffer 1: the next one (stale)

  co::NoteRasterBound(enc);   // S112 CAAFLASH: the encoder's raster bound its buffer (the sub_822B79B8 hook's note)
  co::Store st;
  st.OnLatch(stage, Rd, Phys);
  auto s = st.Current();
  Check(s && s->Flagged(207) && s->Flagged(85), "flags.switched_slots", s ? "slots " + std::to_string(s->slots.size()) : "no snapshot");
  Check(s && !s->Flagged(208) && !s->Flagged(206), "flags.off_slots");
  Check(s && !s->Flagged(100), "flags.only_switch_slots", "a slot outside sub_822A4B18's map is never a placement slot");
  Check(s && s->ring_keys == std::vector<uint16_t>{1072}, "flags.ring_keys", s ? "ring keys " + std::to_string(s->ring_keys.size()) : "no snapshot");
  Check(s && s->desk_ids == std::vector<uint16_t>{107}, "flags.desk_top", s ? "desk ids " + std::to_string(s->desk_ids.size()) : "no snapshot");
  // the mesh -> part join the front end asks (front_end.cpp Record)
  if (s) {
    Check(co::PartOf(*s, 205, 207, -1) == co::Part::kStageSlot && co::PartOf(*s, 205, 208, -1) == co::Part::kNone, "join.stage_slot");
    Check(co::PartOf(*s, 205, 1072, -1) == co::Part::kRing && co::PartOf(*s, 205, 1080, -1) == co::Part::kNone && co::PartOf(*s, 205, 1075, -1) == co::Part::kNone, "join.ring_piece",
          "a corner cover's mesh (slot 1072) is switched; the off post logo and the low cover are not");
    Check(co::PartOf(*s, 5, 1072, -1) == co::Part::kNone && co::PartOf(*s, 5, 207, -1) == co::Part::kNone, "join.created_arena_only");
    Check(co::PartOf(*s, -1, -1, co::MainWeaponOfLabel("m2 weapon 107")) == co::Part::kDesk && co::PartOf(*s, -1, -1, co::MainWeaponOfLabel("m2 weapon 6")) == co::Part::kNone, "join.desk_top");
  }
  Check(co::MainWeaponOfLabel("m2 weapon 107") == 107 && co::MainWeaponOfLabel("m2 weapon 7") == 7 && co::MainWeaponOfLabel("m2 weapon 107/1") == -1 && co::MainWeaponOfLabel("arena 205 ring piece 1072") == -1 &&
            co::MainWeaponOfLabel("m2 weapon ") == -1, "join.weapon_label");
  Check(s && s->pic && s->width == 32 && s->height == 32 && s->bgra && s->bgra->size() == 32 * 32 * 4, "overlay.picture_read");
  Check(s && s->pic && (*s->bgra)[4 * 33 + 3] == 255 && (*s->bgra)[4 * 34 + 3] == 0 && (*s->bgra)[0] == 10, "overlay.bound_buffer", "the picture of [enc + 68 + 4 (1 - toggle)]");
  const int reads = g_phys_reads;
  st.OnLatch(stage, Rd, Phys);
  Check(g_phys_reads == reads && st.Current() && st.Current()->key == s->key, "overlay.same_picture_not_reread");
  // S112 CAALOGO review: two encodes between two takes (the logo moved twice): the toggle is back where it was, so buffer 0 is bound again with the SAME object, header and fetch words, but new
  // pixels. Each encode's unlock (wrapper slot 15 sub_82BD47F0 -> the flush sub_82CA6BE0 on the header) is the game's own change signal: the picture must be read again.
  rdr_scene::live::guest_tex_dirty::NoteFlush(head1), rdr_scene::live::guest_tex_dirty::NoteFlush(head0);
  g_phys[4 * 33 + 3] = 0, g_phys[4 * 40 + 3] = 255;   // the selected logo moved from texel 33 to texel 40
  st.OnLatch(stage, Rd, Phys);
  auto sm = st.Current();
  Check(sm && sm->pic && (*sm->bgra)[4 * 40 + 3] == 255 && (*sm->bgra)[4 * 33 + 3] == 0 && sm->key != s->key, "overlay.reread_after_two_encodes", "the bound buffer was flushed twice since the last read");
  const int reads2 = g_phys_reads;
  st.OnLatch(stage, Rd, Phys);
  Check(g_phys_reads == reads2, "overlay.no_flush_no_reread");
  W(enc + co::kEncToggle, 0);   // the encoder ran again: buffer 1 is now the bound one
  st.OnLatch(stage, Rd, Phys);
  auto s2 = st.Current();
  Check(s2 && s2->pic && s2->key != s->key && (*s2->bgra)[0] == (co::g_plant == 2 ? 10 : 99), "overlay.new_picture_on_toggle");
  W(enc + co::kEncPlacement, 0);   // placement closed: no picture
  co::NoteDefaultBound(enc);   // S112 CAAFLASH: the close's sub_822B5298 binds the encoder's default at fetch 14
  st.OnLatch(stage, Rd, Phys);
  Check(st.Current() && !st.Current()->pic, "overlay.none_after_close");
  // S112 CAALOGO review: the next placement rebuilds its buffers (sub_822B7C18), very likely at the same addresses: its first picture is read, never the last placement's kept copy
  W(enc + co::kEncPlacement, 0x45000000u);
  // S112 CAAFLASH: open made NEW buffers that nothing has written (here: the stale texels of the last placement stand in for their old memory); until the first raster the game binds its default
  // at fetch 14, so no picture is laid
  st.OnLatch(stage, Rd, Phys);
  Check(st.Current() && st.Current()->Any() && !st.Current()->pic, "flash.default_until_raster", "a placement picture exists but the encoder has not rasterised since open");
  // S112 CAAFLASH review: a raster call that skipped its bind block (no argument picture / no record word: +80 unchanged) bound nothing, so the default stays at fetch 14
  co::OnRaster(enc, 0u, 0u);
  st.OnLatch(stage, Rd, Phys);
  Check(st.Current() && !st.Current()->pic, "flash.skipped_raster_no_note", "a raster call that left the buffer word as it was is not a bind");
  co::OnRaster(enc, 1u, 0u);   // the first raster that ran its bind block (+80 moved)
  const int reads3 = g_phys_reads;
  st.OnLatch(stage, Rd, Phys);
  Check(g_phys_reads > reads3 && st.Current() && st.Current()->pic, "overlay.reopen_reread");
  // S112 CAALOGO2: a placement on a ring / desk part alone (no stage slot switched) still reads the picture
  W(model207 + co::kModelSwitch, 0), W(model85 + co::kModelSwitch, 0), W(model100 + co::kModelSwitch, 0);
  st.OnLatch(stage, Rd, Phys);
  Check(st.Current() && st.Current()->slots.empty() && st.Current()->pic, "overlay.picture_for_ring_desk");
  W(enc + co::kEncPlacement, 0);
  st.OnLatch(stage, Rd, Phys);
  W(cover72 + co::kModelSwitch, 0), W(topModel + co::kModelSwitch, 0);
  st.OnLatch(stage, Rd, Phys);
  Check(st.Current() && st.Current()->slots.empty() && st.Current()->ring_keys.empty() && st.Current()->desk_ids.empty() && !st.Current()->pic, "flags.cleared");
  std::printf("RESULT %s (%d failed)\n", g_fail ? "FAIL" : "OK", g_fail);
  return g_fail ? 1 : 0;
}
