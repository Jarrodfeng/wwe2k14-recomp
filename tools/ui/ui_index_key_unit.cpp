// ui_index_key_unit (S112 MENUSTALL): the picture file index's hash-cache key (src\renderer_scene\ui_file_index.h UiPacCacheKey). Before MENUSTALL a disc-image
// game root had no key, so the index worker re-hashed the 12 menu pacs on every start. Checks: a folder root is keyed on the pac's own file; an image root on the
// image file (size and time), the same key for every pac of it; a replaced image changes the key; a missing pac or root gives no key. No game, no SDK.
//   pwsh -NoProfile -File tools\ui\build_ui_index_key_unit.ps1   then   out\tools\ui_index_key_unit.exe
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "../../src/renderer_scene/ui_file_index.h"

namespace fs = std::filesystem;
static int g_fail = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_fail;
}
static void WriteBytes(const fs::path& p, size_t n) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  const std::string s(n, 'x');
  f.write(s.data(), std::streamsize(s.size()));
}

int main() {
  const fs::path dir = fs::temp_directory_path() / ("ui_index_key_unit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::error_code ec;
  fs::create_directories(dir / "folder" / "pac" / "menu", ec);
  const std::string rel = rdr_scene::UiPacPath(0);
  WriteBytes(dir / "folder" / "pac" / "menu" / "fontHD.pac", 100);
  const fs::path image = dir / "game.iso";
  WriteBytes(image, 300);
  uint64_t size = 0, time = 0;
  Check(rdr_scene::UiPacCacheKey((dir / "folder").string(), rel, size, time) && size == 100, "a folder root is keyed on the pac's own file (size 100)");
  uint64_t isize = 0, itime = 0;
  Check(rdr_scene::UiPacCacheKey(image.string(), rel, isize, itime) && isize == 300, "a disc-image root is keyed on the image file (size 300): its pacs are cached");
  uint64_t s2 = 0, t2 = 0;
  Check(rdr_scene::UiPacCacheKey(image.string(), rdr_scene::UiPacPath(rdr_scene::kUiBgEtc), s2, t2) && s2 == isize && t2 == itime, "every pac of one image has the image's key");
  WriteBytes(image, 400);
  Check(rdr_scene::UiPacCacheKey(image.string(), rel, s2, t2) && (s2 != isize || t2 != itime), "a replaced image changes the key (its old caches miss)");
  // MENUSTALL review: two different images can have the same size, so the write time must be in the key (the check above passes on the size alone).
  fs::last_write_time(image, fs::last_write_time(image, ec) + std::chrono::hours(1), ec);
  uint64_t s3 = 0, t3 = 0;
  Check(!ec && rdr_scene::UiPacCacheKey(image.string(), rel, s3, t3) && s3 == s2 && t3 != t2, "an image of the same size with a new write time changes the key");
  Check(!rdr_scene::UiPacCacheKey((dir / "folder").string(), rdr_scene::UiPacPath(1), s2, t2), "a pac missing from a folder root has no key");
  Check(!rdr_scene::UiPacCacheKey((dir / "nowhere").string(), rel, s2, t2), "a missing root has no key");
  fs::remove_all(dir, ec);
  std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
