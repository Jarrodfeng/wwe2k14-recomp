// S111 NODENAMES review: the Arena Viewer reads node_alias.h's 42 alias pairs from the player's default.xex (src\assets\view\loader_seam_game.cpp: an
// assets\xex_image.h Window over NodeAliasSpan, served by Read16). This unit proves that read equals the guest image (out\harness\index\image.bin, the
// bytes guest memory holds, src\image_dump.h) at all 84 source addresses, byte for byte, and that node_alias.h reads the same names through either.
// Nothing of the game is printed: a difference names its slot and address only.
//   out\tools\xex_alias_unit.exe [--xex PATH] [--plant shift|plain]
// default.xex: --xex, else game_data\extracted\default.xex above the working folder. Plants (each must FAIL): shift = the window read 16 bytes past each
// address (a wrong offset); plain = the window decoded as if the stream were not encrypted. Exit 0 = equal; 1 = a difference, a missing file or no key.
// Build: tools\assets\build_xex_alias_unit.ps1
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/assets/node_alias.h"
#include "../../src/assets/stance_table.h"
#include "../../src/assets/xex_image.h"

namespace {

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::vector<uint8_t> v;
  if (std::FILE* f = std::fopen(p.c_str(), "rb")) {
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n > 0) {
      v.resize(size_t(n));
      if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    }
    std::fclose(f);
  }
  return v;
}

std::string FindUp(const std::string& rel) {
  std::string dir = ".";
  for (int up = 0; up < 8; ++up, dir += "/..")
    if (std::FILE* f = std::fopen((dir + "/" + rel).c_str(), "rb")) return std::fclose(f), dir + "/" + rel;
  return "";
}

const assets::xex::Window* g_window = nullptr;
bool ReadWindow(uint32_t a, uint8_t out[16]) { return g_window && g_window->Read16(a, out); }

}  // namespace

int main(int argc, char** argv) {
  std::string xex_path, plant;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string(argv[i]) == "--xex") xex_path = argv[i + 1];
    if (std::string(argv[i]) == "--plant") plant = argv[i + 1];
  }
  if (!plant.empty() && plant != "shift" && plant != "plain") return std::printf("unknown plant %s (shift | plain)\n", plant.c_str()), 2;
  if (xex_path.empty()) xex_path = FindUp("game_data/extracted/default.xex");
  const std::vector<uint8_t> x = xex_path.empty() ? std::vector<uint8_t>() : ReadFile(xex_path);
  if (x.empty()) return std::printf("FAIL no default.xex (--xex PATH, or game_data\\extracted\\default.xex above the working folder)\n"), 1;
  std::FILE* img = assets::node_alias_detail::OpenImageFile();
  if (!img) return std::printf("FAIL no out\\harness\\index\\image.bin above the working folder (the reference)\n"), 1;

  // the production path: the seam's window over NodeAliasSpan
  uint32_t lo = 0, hi = 0;
  assets::NodeAliasSpan(lo, hi);
  assets::xex::Window w;
  if (!w.Load(x, lo, hi)) return std::fclose(img), std::printf("FAIL the window did not load: %s\n", w.why.c_str()), 1;
  if (plant == "plain") {   // the twin: the same range read as an unencrypted stream
    assets::xex::Layout L;
    std::string why;
    assets::xex::Parse(x, L, why);
    L.enc = 0;
    assets::xex::Read(x, L, lo, w.bytes.size(), w.bytes.data(), why);
  }
  int diffs = 0;
  for (int k = 0; k < assets::kNodeAliasCount; ++k)
    for (int half = 0; half < 2; ++half) {
      const uint32_t a = half ? assets::kNodeAliasSources[k].to : assets::kNodeAliasSources[k].from;
      uint8_t got[16] = {}, ref[16] = {};
      const bool ok = w.Read16(plant == "shift" ? a + 16 : a, got);
      const bool rok = std::fseek(img, long(a - assets::node_alias_detail::kImageBase), SEEK_SET) == 0 && std::fread(ref, 1, 16, img) == 16;
      if (!ok || !rok || std::memcmp(got, ref, 16) != 0) {
        if (diffs++ < 8) std::printf("FAIL slot %d %s at 0x%08X: the xex read %s the image's 16 bytes\n", k, half ? "to" : "from", a, !ok ? "failed, not" : !rok ? "had no reference for" : "differs from");
      }
    }
  std::fclose(img);
  if (diffs) return std::printf("xex_alias_unit: FAILED (%d of %d source reads differ)\n", diffs, 2 * assets::kNodeAliasCount), 1;
  std::printf("PASS the window over default.xex equals image.bin at all %d source addresses (0x%08X..0x%08X)\n", 2 * assets::kNodeAliasCount, lo, hi);

  // node_alias.h's own pass: the names through the xex reader == the names through image.bin
  assets::node_alias_detail::Names nx, ni;
  g_window = &w;
  const bool okx = assets::node_alias_detail::ReadAll(nx, &ReadWindow, nullptr);
  std::FILE* f = assets::node_alias_detail::OpenImageFile();
  const bool oki = f && assets::node_alias_detail::ReadAll(ni, nullptr, f);
  if (f) std::fclose(f);
  if (!okx || !oki || std::memcmp(nx.from, ni.from, sizeof nx.from) != 0 || std::memcmp(nx.to, ni.to, sizeof nx.to) != 0)
    return std::printf("FAIL node_alias.h read other names through the xex reader than through image.bin (xex %d, image %d)\n", int(okx), int(oki)), 1;
  std::printf("PASS node_alias.h reads the same %d pairs through the xex reader and image.bin\n", assets::kNodeAliasCount);

  // the stance table (Session 98) through the moved reader: assets\stance_table.h FromXex == image.bin at its address
  std::vector<uint8_t> st, ref(assets::stance_table::kMaxRows * 8);
  std::string why;
  std::FILE* g = assets::node_alias_detail::OpenImageFile();
  const bool rok = g && std::fseek(g, long(assets::stance_table::kTableAddr - assets::node_alias_detail::kImageBase), SEEK_SET) == 0 && std::fread(ref.data(), 1, ref.size(), g) == ref.size();
  if (g) std::fclose(g);
  if (!assets::stance_table::FromXex(x, st, why) || !rok || st != ref) return std::printf("FAIL the stance table read through assets\\xex_image.h differs from image.bin (%s)\n", why.c_str()), 1;
  std::printf("PASS the stance table (0x%08X, %zu bytes) reads the same through the moved xex reader\nxex_alias_unit: all checks passed\n", assets::stance_table::kTableAddr, st.size());
  return 0;
}
