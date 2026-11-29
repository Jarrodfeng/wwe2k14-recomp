// S111 CAAPOSTCAST review: the vertex / fragment pair of every mesh the loaders give (evtobj prop entries + arenas), with the wants BindMaterial builds (the mesh's own
// skinned flag, the technique word), and whether the pair's interfaces agree: a fragment interpolator found at the vertex stage's location under ANOTHER name holds another
// value there (fx_tables.h Interp names = the shader sources' variable names), so the pair is wrong whatever defines it carries.
// Included by technique_census.cpp inside its anonymous namespace, after Pick(). Offline, 0 game runs.
//   technique_census --game DIR --pairs [--pach N-M] [--arenas A,B-C]   one line per mesh ("pair <source> <shader> T<technique> sk<0|1> <vs> + <ps> [MISMATCH loc:vname>fname ...]"),
//                                                                         then the per-pair counts of the mismatched ones. Exit 0 = no mesh pairs a mismatched interface, 1 = some do.
//   S111 PROPPICK: each mesh is also picked with TableVsPlant (no table vertex variant: the scored VS against the row's pixel one); a pick that differs prints "MOVED <source> <shader> T<t> sk<s> <before> -> <now> [mark]"
//   (mark: "= table row VS" when the vertex variant is one the row's hash names (pass = technique_pick::ModelPass), "twin of the table row VS" when it differs in a draw-decided / not-fed option, "fallback"
//   when the table row was not bindable), then the per-move counts. PICKTOOLS: a move to "fallback" / "none" prints "FALLBACK-MOVE <source> <shader> T<t> sk<s>: ..." per mesh and FAILS the run (exit 1), as an
//   interface mismatch does; the other moves stay informational. --plant-notfed = NotFedVsOption() empty (the PROPPICK first landing): exits 0 only when that fails the run.

// The census's own reference (not ChooseEffect's helper, so the check is not fed from the rule it checks): equal names, or the one pair of names the prop sources give the same value
// (fx_prop.glsl FX_BUMP_VERT writes the negated world normal as outNormal, FX_BUMP_FRAG reads it as inNegNormal).
bool CensusSameValue(const char* v, const char* f) {
  return std::strcmp(v, f) == 0 || (std::strcmp(v, "Normal") == 0 && std::strcmp(f, "NegNormal") == 0);
}

std::string PairMismatch(const rdr_scene::FxChoice& c) {   // "" = every slot the fragment reads holds the same value in the vertex stage
  using namespace rdr_scene;
  if (!c.Ok()) return "";
  const fxt::VariantTable& vt = *T().by_index[size_t(c.vs)];
  const fxt::VariantTable& ft = *T().by_index[size_t(c.ps)];
  std::string out;
  for (uint32_t k = 0; k < ft.interp_count; ++k)
    for (uint32_t j = 0; j < vt.interp_count; ++j)
      if (vt.interps[j].location == ft.interps[k].location && !CensusSameValue(vt.interps[j].name, ft.interps[k].name))
        out += " " + std::to_string(int(ft.interps[k].location)) + ":" + vt.interps[j].name + ">" + ft.interps[k].name;
  return out;
}

int RunPairs(launcher::GameFiles& files, const std::string& arenas, const std::string& pachs) {
  using namespace rdr_scene;
  std::map<std::string, size_t> bad_pairs;   // "shader: vs + ps  mismatch" -> meshes
  size_t meshes = 0, picked = 0, bad = 0;
  std::map<std::string, size_t> moves;       // S111 PROPPICK: "shader T sk: before -> now [mark]" -> meshes
  size_t moved = 0, moved_fallback = 0;
  const auto table_now = read_rule::EffectTableNow();
  const auto name_of = [](const FxChoice& x) { return x.Ok() ? std::string(kVariants[size_t(x.vs)].name) + " + " + kVariants[size_t(x.ps)].name : std::string("none (") + x.why_not + ")"; };
  const auto mark_of = [&](const FxChoice& x, int technique, bool skinned) -> std::string {
    if (!x.Ok()) return "none";
    if (x.tech_fallback || !x.tech_picked) return "fallback";
    const read_rule::PassShaders* row = table_now ? technique_pick::RowOf(*table_now, x.effect, uint32_t(technique), technique_pick::ModelPass(read_rule::Lower(x.effect), skinned)) : nullptr;
    if (!row || !row->vs_ok) return "twin of the table row VS";
    const auto* first = std::begin(rdr::fx::kHashes);
    const auto* last = std::end(rdr::fx::kHashes);
    for (const auto* it = std::lower_bound(first, last, row->vs, [](const rdr::fx::HashEntry& e, uint64_t v) { return e.hash < v; }); it != last && it->hash == row->vs; ++it)
      if (int(it->variant) == x.vs) return "= table row VS";
    return "twin of the table row VS";
  };
  const auto one = [&](const std::string& src, const Model& m) {
    for (const Mesh& me : m.meshes) {
      if (me.material < 0 || size_t(me.material) >= m.materials.size()) continue;
      const Material& mat = m.materials[size_t(me.material)];
      if (mat.shader.compare(0, 4, "yCh_") == 0) continue;   // = IsCharEffect (char_effects.cpp, not linked here): the wrestler picker, not ChooseEffect
      MaterialWants w;   // = FrontEnd::BindMaterial's wants for a non-character mesh with its own textures (no stage page, no shadow / light pass, no recolour)
      w.diffuse = mat.diffuse >= 0;
      w.lightmap = mat.lightmap >= 0 || mat.has_lm_slot;
      w.page_available = w.lightmap;
      w.skinned = me.skinned;
      w.normal = mat.normal >= 0 || mat.shader.find("BumpMap") != std::string::npos;
      w.specmap = mat.specular >= 0;
      w.layers = UvLayers(mat, [&](int i) { return i >= 0 ? rdr::ImageId(1) : rdr::kNoImage; }, false);
      w.planar = w.layers == 2 ? SearchLightPlanar(mat) : 0;
      w.spec = mat.spec_lev > 0.f && !mat.no_highlight;
      w.alpha_test = mat.alpha_test;
      w.alpha_mask = mat.alpha_mask;
      if ((technique_pick::AppliesTo(read_rule::Lower(mat.shader)) || (g_reflections.load() && technique_pick::ReflectFamily(read_rule::Lower(mat.shader))) || (g_table_pick_all.load() && technique_pick::AllFamily(read_rule::Lower(mat.shader)))) && mat.technique < 4096u)
        w.technique = int(mat.technique);
      const FxChoice c = ChooseEffect(mat.shader, w);
      TableVsPlant() = true;   // S111 PROPPICK: the scored VS against the row's pixel one (no row VS), for the MOVED list
      const FxChoice before = ChooseEffect(mat.shader, w);
      TableVsPlant() = false;
      if (before.vs != c.vs || before.ps != c.ps) {
        const std::string mk = mark_of(c, w.technique, me.skinned);
        ++moved;
        moved_fallback += mk == "fallback" || mk == "none";
        std::printf("MOVED %s %s T%u sk%d %s -> %s [%s]\n", src.c_str(), mat.shader.c_str(), unsigned(mat.technique), int(me.skinned), name_of(before).c_str(), name_of(c).c_str(), mk.c_str());
        if (mk == "fallback" || mk == "none") std::printf("FALLBACK-MOVE %s %s T%u sk%d: the table pick no longer binds, the pick is %s\n", src.c_str(), mat.shader.c_str(), unsigned(mat.technique), int(me.skinned), name_of(c).c_str());
        ++moves[mat.shader + " T" + std::to_string(mat.technique) + " sk" + std::to_string(int(me.skinned)) + ": " + name_of(before) + " -> " + name_of(c) + " [" + mk + "]"];
      }
      ++meshes;
      if (!c.Ok()) { std::printf("pair %s %s T%u sk%d (none: %s)\n", src.c_str(), mat.shader.c_str(), unsigned(mat.technique), int(me.skinned), c.why_not.c_str()); continue; }
      ++picked;
      const std::string mm = PairMismatch(c);
      std::printf("pair %s %s T%u sk%d %s + %s%s%s\n", src.c_str(), mat.shader.c_str(), unsigned(mat.technique), int(me.skinned), kVariants[size_t(c.vs)].name, kVariants[size_t(c.ps)].name, mm.empty() ? "" : "  MISMATCH", mm.c_str());
      if (!mm.empty()) ++bad, ++bad_pairs[mat.shader + ": " + kVariants[size_t(c.vs)].name + " + " + kVariants[size_t(c.ps)].name + "  " + mm];
    }
  };
  for (int pach : Range(pachs, 0, 399))
    for (uint32_t k = 0; k < 10; ++k) {
      Model m;
      std::string err;
      if (!LoadPropEntry(files, pach, k, m, err)) continue;
      one("prop" + std::to_string(pach) + "/" + std::to_string(k), m);
    }
  for (int id : Range(arenas, 1, 80)) {
    Model m;
    std::string err;
    if (!LoadArena(files, id, m, err)) continue;
    one("arena" + std::to_string(id), m);
  }
  for (const auto& kv : bad_pairs) std::printf("MISMATCHED %5zu  %s\n", kv.second, kv.first.c_str());
  for (const auto& kv : moves) std::printf("MOVES %5zu  %s\n", kv.second, kv.first.c_str());
  std::printf("moved by the table vertex rule (S111 PROPPICK): %zu meshes, %zu of them to a fallback / no pick\n", moved, moved_fallback);
  const bool fail = bad || moved_fallback;   // S111 PICKTOOLS: a mesh that MOVED to the sampler fallback / no pick against the TableVsPlant baseline fails the run
  std::printf("pairs: %zu meshes, %zu picked, %zu pair a mismatched interface, %zu moved to a fallback / no pick%s -> %s\n", meshes, picked, bad, moved_fallback, technique_pick::NotFedPlant() ? "  [PLANTED TWIN: NotFedVsOption empty]" : "", fail ? "FAIL" : "PASS");
  if (technique_pick::NotFedPlant()) return std::printf(fail ? "planted twin CAUGHT: PASS\n" : "planted twin NOT caught: FAIL\n"), fail ? 0 : 1;
  return fail ? 1 : 0;
}
