// prop_draw_census_unit: the offline proof of S112 PLATEEVID (src\renderer_scene\prop_draw_census.h): the [scene][prop_draw] line of an event-prop draw and the event prop's live key dump.
//   prop_draw_census_unit [--plant NAME]
// Drives the production order: NotePach (live_assets.cpp) -> DumpKeys + NoteModel (rf_props.cpp ApplyWeaponRows) -> Line (front_end.cpp FrontEnd::Record emit), on a synthetic belt:
// mesh 0 = the metal (the file's texture `color`), mesh 1 = the nameplate quad (material 1, key t 2 = `nameplate`, UV 0..1), prop 5009 / PACH 459, holder 0x4157AA70.
// Checks (each prints PASS / FAIL NAME):
//   census.off_no_work      the switch off (--wwe2k14_prop_census false, the default): NotePach / NoteModel store nothing and Line answers false
//   census.off_before       on, before any event prop is noted, Line answers false
//   dump.written            DumpKeys with --wwe2k14_tex_dump=nameplate writes nameplate_evt5009_key.png (a valid PNG of the key's size) and a texdump.txt line naming the plate hash
//   dump.once               the same holder and picture again writes nothing
//   census.not_prop         a draw of a model never noted (an arena part, a wrestler) gives no line
//   census.first_line       the first draw of (prop, entry, mesh, pass) gives one `first` line with prop, PACH, entry, mesh, record, the key's plate hash, the image, state and list
//   census.uv               the line's UV range is the mesh's whole range (u 0..1, v 0..1 over 3 vertices), not its first vertex
//   census.dump_named       the line names the key's PNG
//   census.once             the same draw again (only its list position / emit order moved) gives no line
//   census.on_change        a changed state (the alpha test off) gives a `changed` line
//   census.key_cap          a key prints at most kMaxLinesPerKey lines
//   census.file_texture     a mesh drawing the file's own texture says key t -1, plate 0, `dump no key`
//   census.reused_id        a front-end id taken by another prop's pool is re-read (the line names the new prop)
// A plant is a FAULT in the thing under test; each must make a NAMED check fail (exit 1):
//   change_blind      a changed draw prints nothing                       -> "census.on_change"
//   dump_unnamed      the line never names the dump                       -> "census.dump_named"
//   uv_first_vertex   the UV range is the first vertex only               -> "census.uv"
//   ungated           NoteModel / NotePach ignore the switch               -> "census.off_no_work"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/renderer_scene/prop_draw_census.h"

namespace pc = rdr_scene::prop_census;
namespace td = rdr_scene::texdump;
static int g_fail = 0;
static void Check(bool ok, const char* name, const std::string& what = "") {
  std::printf("%s %s %s\n", ok ? "PASS" : "FAIL", name, what.c_str());
  if (!ok) ++g_fail;
}
static std::string Slurp(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static bool Has(const std::string& s, const char* needle) { return s.find(needle) != std::string::npos; }

// The key set's shape as belt_plate.h KeySet / Plate (the census takes it by template).
struct FakePlate {
  uint32_t t = 0, width = 0, height = 0, mips = 1;
  assets::TexFormat format = assets::TexFormat::kUnknown;
  uint64_t hash = 0;
  std::shared_ptr<const std::vector<uint8_t>> blocks;
};
struct FakeSet {
  std::vector<FakePlate> keys;
  const FakePlate* Find(uint32_t t) const {
    for (const FakePlate& p : keys)
      if (p.t == t) return &p;
    return nullptr;
  }
};

static std::filesystem::path g_dir;
static bool Source(td::Config& c) {
  c.names = td::ParseNames("nameplate");
  c.dir = g_dir;
  return true;
}

static bool g_census_on = false;
static bool CensusSwitch() { return g_census_on; }   // src\prop_census_cvars.h ReadCvar's stand-in

static assets::Vertex V(float u, float v) {
  assets::Vertex x{};
  x.uv0[0] = u, x.uv0[1] = v;
  return x;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) {
      const std::string p = argv[i + 1];
      pc::g_plant = p == "change_blind" ? 1 : p == "dump_unnamed" ? 2 : p == "uv_first_vertex" ? 3 : p == "ungated" ? 4 : -1;
      if (pc::g_plant < 0) { std::printf("unknown plant %s\n", p.c_str()); return 2; }
    }
  g_dir = std::filesystem::current_path() / "prop_census_out";
  std::error_code ec;
  std::filesystem::remove_all(g_dir, ec);
  td::g_source.store(&Source);
  pc::g_source.store(&CensusSwitch);

  // The file model (stored) and its bound copy: mesh 0 = metal (material 0, file texture), mesh 1 = the plate quad (material 1, key t 2).
  assets::Model stored;
  stored.materials.resize(2);
  stored.materials[0].diffuse = 0, stored.materials[0].diffuse_name = "color", stored.materials[0].key_diffuse = -1;
  stored.materials[1].diffuse = -1, stored.materials[1].diffuse_name = "nameplate", stored.materials[1].key_diffuse = 2;
  stored.meshes.resize(2);
  stored.meshes[0].src_record = 0, stored.meshes[0].material = 0, stored.meshes[0].vertices = {V(0.62f, 0.52f), V(0.90f, 0.72f), V(0.70f, 0.60f)};
  stored.meshes[1].src_record = 5, stored.meshes[1].material = 1, stored.meshes[1].vertices = {V(0.5f, 0.25f), V(0.f, 0.f), V(1.f, 1.f)};
  assets::Model bound = stored;
  bound.materials[1].diffuse = 1;

  FakeSet set;
  FakePlate pl;
  pl.t = 2, pl.width = 8, pl.height = 4, pl.format = assets::TexFormat::kBC3, pl.hash = 0x3859956d98b45b92ull;
  std::vector<uint8_t> blk(32, 0);
  blk[0] = 255, blk[1] = 0;   // a BC3 alpha block (alpha 255 / 0 palette)
  pl.blocks = std::make_shared<const std::vector<uint8_t>>(blk);
  set.keys.push_back(pl);
  const uint32_t holder = 0x4157AA70u;

  pc::Draw d;
  d.asset = 7, d.mesh = 1, d.src_record = 5, d.part = "mesh 5", d.shader = "yProp_Default", d.ps = "yProp_Default_T0", d.material = 1, d.tex = 1, d.tex_name = "nameplate";
  d.image = 41, d.slot0_image = 41, d.slot0_kind = "map", d.w = 8, d.h = 4, d.fmt = int(assets::TexFormat::kBC3), d.alpha_clear = 1.f;
  d.blend = 1, d.src = 6, d.dst = 7, d.atest = 1, d.aref255 = 1, d.afunc = 6, d.depth_test = 1, d.depth_write = 0, d.depth_cmp = 3, d.cull = 0, d.alpha = 1.f;
  d.list = "blended", d.list_pos = 2, d.list_size = 9, d.seq = 120;

  std::string line;
  // The switch off (the default: the reader answers false): the production calls do nothing
  g_census_on = false;
  pc::NotePach(5009, 459);
  pc::NoteModel(7, "weapon:ev5009/4", 5009, 4, holder, &set, bound);
  {
    auto& st = pc::detail::S();
    Check(!pc::Enabled() && st.models.empty() && st.pach.empty() && !st.any.load() && !pc::Line(d, line), "census.off_no_work");
    st.models.clear(), st.pach.clear(), st.any.store(false);
    st.state.store(0);   // re-read the switch (test only)
  }
  g_census_on = true;
  Check(pc::Enabled() && !pc::Active() && !pc::Line(d, line), "census.off_before");

  // live_assets.cpp, then rf_props.cpp (DumpKeys before the bound-copy lookup, NoteModel after the posed model is made), then front_end.cpp
  pc::NotePach(5009, 459);
  pc::DumpKeys(&set, stored, holder, 5009);
  const std::filesystem::path png = g_dir / "nameplate_evt5009_key.png";
  const std::string pbytes = Slurp(png);
  const std::string txt = Slurp(g_dir / "texdump.txt");
  Check(pbytes.size() > 33 && !std::memcmp(pbytes.data() + 1, "PNG", 3) && Has(txt, "3859956d98b45b92") && Has(txt, "event prop 5009"), "dump.written", png.string());
  pc::DumpKeys(&set, stored, holder, 5009);
  Check(Slurp(g_dir / "texdump.txt") == txt && !std::filesystem::exists(g_dir / "nameplate_evt5009_key_2.png"), "dump.once");
  pc::NoteModel(7, "weapon:ev5009/4#p3859956d98b45b92", 5009, 4, holder, &set, bound);

  pc::Draw other = d;
  other.asset = 99;
  Check(!pc::Line(other, line), "census.not_prop");

  const bool got = pc::Line(d, line);
  std::printf("  %s\n", line.c_str());
  Check(got && Has(line, "[scene][prop_draw] first prop 5009 PACH 459 entry 4 mesh 1 rec 5") && Has(line, "holder 0x4157AA70") && Has(line, "key t 2 plate 3859956d98b45b92 -> image 41 (8x4") &&
            Has(line, "blend 1 src 6 dst 7 | atest 1 ref 1/255 func 6 | depth test 1 write 0") && Has(line, "list blended 2/9, draw 120"),
        "census.first_line");
  Check(Has(line, "uv u 0.000..1.000 v 0.000..1.000 (3 verts)"), "census.uv");
  Check(Has(line, "dump nameplate_evt5009_key.png"), "census.dump_named");

  pc::Draw moved = d;
  moved.list_pos = 4, moved.seq = 133;
  Check(!pc::Line(moved, line), "census.once");

  pc::Draw changed = d;
  changed.atest = 0, changed.aref255 = 0, changed.afunc = 7;
  const bool ch = pc::Line(changed, line);
  Check(ch && Has(line, "[scene][prop_draw] changed prop 5009") && Has(line, "atest 0"), "census.on_change");

  int n = ch ? 2 : 1;
  for (int i = 0; i < 20; ++i) {
    pc::Draw c = d;
    c.alpha = 0.5f + 0.01f * float(i);
    n += pc::Line(c, line) ? 1 : 0;
  }
  Check(n <= pc::kMaxLinesPerKey && (pc::g_plant == 1 || n == pc::kMaxLinesPerKey), "census.key_cap", std::to_string(n) + " lines");

  pc::Draw metal = d;
  metal.mesh = 0, metal.src_record = 0, metal.material = 0, metal.tex = 0, metal.tex_name = "color", metal.list = "opaque";
  Check(pc::Line(metal, line) && Has(line, "key t -1 plate 0000000000000000") && Has(line, "dump no key") && Has(line, "uv u 0.620..0.900"), "census.file_texture");

  pc::NoteModel(7, "weapon:ev2009/0", 2009, 0, 0x41000000u, &set, bound);
  Check(pc::Line(d, line) && Has(line, "first prop 2009 PACH -1 entry 0"), "census.reused_id");

  std::filesystem::remove_all(g_dir, ec);
  std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
