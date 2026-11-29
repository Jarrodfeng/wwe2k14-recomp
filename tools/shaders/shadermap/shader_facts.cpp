// SHADERMAP: the SDK's ucode ANALYSIS of every game shader, offline (0 game runs). Reads the batch file of tools\shaders\packets\ucode_disasm.cpp
// {u32 LE type (0 VS, 1 PS), u32 LE dword count, count big-endian guest dwords}* and writes one JSON line per shader to <out_json>
// (the register / sampler / interpolant / output / kill facts of Shader::AnalyzeUcode) and the SDK's listing of shader i to
// <listing_dir>\<i>.txt (the driver, shadermap.py, renames them to the microcode hash). Both stay under out\shadermap\ (rule 1: the listing is
// game microcode). Built by build_facts.ps1 against the SDK objects.
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <rex/graphics/pipeline/shader/spirv.h>
#include <rex/string/buffer.h>

using namespace rex::graphics;
namespace fs = std::filesystem;

static void Bits32(std::string& o, const uint32_t* w, int n) {
  o += '[';
  bool first = true;
  for (int i = 0; i < n * 32; ++i) {
    if (w[i / 32] & (1u << (i % 32))) {
      if (!first) o += ',';
      o += std::to_string(i);
      first = false;
    }
  }
  o += ']';
}

static void Bits64(std::string& o, const uint64_t* w, int n) {
  o += '[';
  bool first = true;
  for (int i = 0; i < n * 64; ++i) {
    if (w[i / 64] & (uint64_t(1) << (i % 64))) {
      if (!first) o += ',';
      o += std::to_string(i);
      first = false;
    }
  }
  o += ']';
}

int main(int argc, char** argv) {
  if (argc < 4) return 2;
  std::ifstream in(argv[1], std::ios::binary);
  std::vector<char> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  std::ofstream out(argv[2], std::ios::binary);
  fs::path ldir = argv[3];
  fs::create_directories(ldir);
  rex::string::StringBuffer disasm;
  size_t p = 0;
  uint64_t id = 1;
  int idx = 0;
  while (p + 8 <= buf.size()) {
    uint32_t type, n;
    std::memcpy(&type, &buf[p], 4);
    std::memcpy(&n, &buf[p + 4], 4);
    p += 8;
    std::vector<uint32_t> dw(n);
    std::memcpy(dw.data(), &buf[p], n * 4);
    p += size_t(n) * 4;
    SpirvShader shader(type ? xenos::ShaderType::kPixel : xenos::ShaderType::kVertex, id++, dw.data(), dw.size(), std::endian::big);
    shader.AnalyzeUcode(disasm);
    {
      std::ofstream l(ldir / (std::to_string(idx) + ".txt"), std::ios::binary);
      const std::string& text = shader.ucode_disassembly();
      l.write(text.data(), std::streamsize(text.size()));
    }
    const Shader::ConstantRegisterMap& m = shader.constant_register_map();
    std::string o = "{\"i\":" + std::to_string(idx) + ",\"type\":\"" + (type ? "PS" : "VS") + "\",\"dwords\":" + std::to_string(n);
    o += ",\"dynamic\":" + std::string(m.float_dynamic_addressing ? "true" : "false");
    o += ",\"float\":";
    Bits64(o, m.float_bitmap, 4);
    o += ",\"bool\":";
    Bits32(o, m.bool_bitmap, 8);
    o += ",\"loop\":";
    Bits32(o, &m.loop_bitmap, 1);
    o += ",\"vfetch_bitmap\":";
    Bits32(o, m.vertex_fetch_bitmap, 3);
    o += ",\"float_count\":" + std::to_string(m.float_count);
    o += ",\"interp_written\":" + std::to_string(shader.writes_interpolators());
    o += ",\"gpr_bound\":" + std::to_string(shader.register_static_address_bound());
    o += ",\"gpr_dynamic\":" + std::string(shader.uses_register_dynamic_addressing() ? "true" : "false");
    o += ",\"color_targets\":" + std::to_string(shader.writes_color_targets());
    o += ",\"writes_depth\":" + std::string(shader.writes_depth() ? "true" : "false");
    o += ",\"kills\":" + std::string(shader.kills_pixels() ? "true" : "false");
    o += ",\"special_exports\":" + std::to_string(shader.writes_point_size_edge_flag_kill_vertex());
    o += ",\"memexport\":" + std::to_string(unsigned(shader.memexport_eM_written()));
    o += ",\"cf_pairs\":" + std::to_string(shader.cf_pair_index_bound());
    o += ",\"labels\":" + std::to_string(shader.label_addresses().size());
    o += ",\"tex\":[";
    bool first = true;
    for (const Shader::TextureBinding& t : shader.texture_bindings()) {
      const auto& a = t.fetch_instr.attributes;
      if (!first) o += ',';
      first = false;
      o += "{\"fc\":" + std::to_string(t.fetch_constant) + ",\"dim\":" + std::to_string(unsigned(t.fetch_instr.dimension)) +
           ",\"mag\":" + std::to_string(unsigned(a.mag_filter)) + ",\"min\":" + std::to_string(unsigned(a.min_filter)) +
           ",\"mip\":" + std::to_string(unsigned(a.mip_filter)) + ",\"aniso\":" + std::to_string(unsigned(a.aniso_filter)) + "}";
    }
    o += "],\"vfetch\":[";
    std::vector<Shader::VertexFetchCensusEntry> census;
    if (!type) shader.GatherVertexFetchCensus(census);
    first = true;
    for (const auto& v : census) {
      if (!first) o += ',';
      first = false;
      o += "{\"fc\":" + std::to_string(v.fetch_constant) + ",\"fmt\":" + std::to_string(unsigned(v.format)) + ",\"stride\":" + std::to_string(v.stride_words) +
           ",\"off\":" + std::to_string(v.offset_words) + ",\"mini\":" + std::string(v.is_mini ? "true" : "false") +
           ",\"comp\":" + std::to_string(v.used_components) + "}";
    }
    o += "]}\n";
    out.write(o.data(), std::streamsize(o.size()));
    ++idx;
  }
  std::printf("analysed %d shaders\n", idx);
  return 0;
}
