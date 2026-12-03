// S113 ANDLOGO (docs\research\s113\ANDLOGO.md): the phone's LOGOS import on the PC, no phone and no game. It checks the code both launchers
// share (src\launcher\logo_save_core.h: the save reader on a made-up 00PaintTool.pt, the job plan, the backups and their restore), the
// picture fit (src\logo_fit.h FitArea / ContainBox / FitContain), the originals kept as 2K14_LOGO<N>.<ext> (src\launcher_mobile\logo_originals.h),
// and that the Java answer number EV_LOGOS_PICKED is the native Event::kLogosPicked. The writer: tools\tests\logo_write_test.cpp (S113 LOGOWRITE).
//   tools\tests\logo_phone_test.ps1 builds and runs it: logo_phone_test.exe REPO_ROOT
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "launcher/logo_save_core.h"
#include "launcher_mobile/logo_originals.h"
#include "logo_fit.h"

namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static void Put32Be(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v); }
static void Put32Le(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8), p[2] = uint8_t(v >> 16), p[3] = uint8_t(v >> 24); }
static void WriteFile(const fs::path& p, const std::string& bytes) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary | std::ios::trunc) << bytes;
}
static std::string ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
// A zlib stream of stored (uncompressed) deflate blocks: what the save's "ZLIB" blocks hold, without needing a compressor here.
static std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& d) {
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t off = 0;
  do {
    const size_t n = std::min<size_t>(65535, d.size() - off);
    const bool last = off + n == d.size();
    z.push_back(last ? 1 : 0);
    z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8)), z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
    z.insert(z.end(), d.begin() + std::ptrdiff_t(off), d.begin() + std::ptrdiff_t(off + n));
    off += n;
  } while (off < d.size());
  uint32_t a = 1, b = 0;  // adler-32 (stb does not check it; a real stream has it)
  for (uint8_t c : d) a = (a + c) % 65521, b = (b + a) % 65521;
  const uint32_t ad = b << 16 | a;
  z.push_back(uint8_t(ad >> 24)), z.push_back(uint8_t(ad >> 16)), z.push_back(uint8_t(ad >> 8)), z.push_back(uint8_t(ad));
  return z;
}

int main(int argc, char** argv) {
  const fs::path root = argc > 1 ? fs::path(argv[1]) : fs::current_path();
  const fs::path tmp = fs::temp_directory_path() / "wwe2k14_logo_phone_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp);

  // ---- 1. FitArea (logo_fit.h): area means, enlarging repeats, alpha kept, a bad size refused
  {
    namespace ld = wwe2k14::logo_fit;
    const std::vector<uint8_t> src = {0, 0, 0, 255, 100, 100, 100, 255, 200, 0, 0, 0, 200, 0, 0, 0,  // 4 x 2: row 0
                                      0, 0, 0, 255, 100, 100, 100, 255, 0, 200, 0, 0, 0, 200, 0, 0};  // row 1
    const std::vector<uint8_t> o = ld::FitArea(src.data(), 4, 2, 2, 1);
    Check(o.size() == 8 && o[0] == 50 && o[1] == 50 && o[3] == 255 && o[4] == 100 && o[5] == 100 && o[7] == 0,
          "FitArea 4x2 -> 2x1 averages the area under each pixel (alpha too)");
    const std::vector<uint8_t> one = {10, 20, 30, 40};
    const std::vector<uint8_t> big = ld::FitArea(one.data(), 1, 1, 3, 3);
    bool same = big.size() == 36;
    for (size_t p = 0; same && p < 9; ++p) same = big[p * 4] == 10 && big[p * 4 + 1] == 20 && big[p * 4 + 2] == 30 && big[p * 4 + 3] == 40;
    Check(same, "FitArea 1x1 -> 3x3 repeats the pixel");
    std::vector<uint8_t> grad(256 * 4);
    for (int x = 0; x < 256; ++x) grad[size_t(x) * 4] = uint8_t(x), grad[size_t(x) * 4 + 3] = 255;
    const std::vector<uint8_t> g = ld::FitArea(grad.data(), 256, 1, 4, 1);
    Check(g.size() == 16 && g[0] == 32 && g[4] == 96 && g[8] == 160 && g[12] == 224, "FitArea 256 -> 4: each quarter's mean (31.5 -> 32 ...)");
    Check(ld::FitArea(src.data(), 0, 2, 2, 1).empty() && ld::FitArea(nullptr, 4, 2, 2, 1).empty(), "FitArea refuses a bad size");
    // fitted inside the square at its own shape (Jarrod 2026-12-02), never stretched
    auto is_box = [](const ld::Box& b, int x, int y, int w, int h) { return b.x == x && b.y == y && b.w == w && b.h == h; };
    Check(is_box(ld::ContainBox(300, 100, 256, 256), 0, 85, 256, 85) && is_box(ld::ContainBox(100, 300, 256, 256), 85, 0, 85, 256) &&
              is_box(ld::ContainBox(512, 512, 256, 256), 0, 0, 256, 256) && is_box(ld::ContainBox(1, 1000, 128, 128), 63, 0, 1, 128) &&
              is_box(ld::ContainBox(1920, 1080, 128, 128), 0, 28, 128, 72) && ld::ContainBox(0, 5, 256, 256).w == 0,
          "ContainBox: wide / tall / square / a thin line / 16:9 keep their shape, centred; a bad size gives nothing");
    const std::vector<uint8_t> c = ld::FitContain(src.data(), 4, 2, 4, 4);  // 4 x 2 into 4 x 4: rows 1-2 the picture, rows 0 and 3 see-through
    bool top_bottom_clear = c.size() == 64, middle_is_picture = c.size() == 64;
    for (int x = 0; x < 4 && c.size() == 64; ++x) {
      for (int k = 0; k < 4; ++k) top_bottom_clear = top_bottom_clear && c[size_t(x) * 4 + k] == 0 && c[size_t(12 + x) * 4 + k] == 0;
      for (int k = 0; k < 4; ++k) middle_is_picture = middle_is_picture && c[size_t(4 + x) * 4 + k] == src[size_t(x) * 4 + k] &&
                                                       c[size_t(8 + x) * 4 + k] == src[size_t(4 + x) * 4 + k];
    }
    Check(top_bottom_clear && middle_is_picture, "FitContain: a 4x2 picture in a 4x4 logo keeps its pixels in rows 2-3, see-through above and below");
  }

  // ---- 2. a made-up save: slot 1 (index 0) 256x256, slot 3 (index 2) 128x128
  const fs::path user = tmp / "user";
  const fs::path title = user / "E000ABCDEF012345" / launcher::kTitleId;
  WriteFile(title / "00000001" / "SaveData.dat" / "SaveData.Dat", "main save");
  std::vector<uint8_t> blob(launcher::kLogoBlobBytes, 0);
  auto slot = [&](int i) { return blob.data() + launcher::kLogoHeaderBytes + size_t(i) * launcher::kLogoSlotBytes; };
  Put32Be(slot(0), 1), Put32Be(slot(0) + 0x40, 256), Put32Be(slot(0) + 0x44, 256);
  Put32Be(slot(2), 1), Put32Be(slot(2) + 0x40, 128), Put32Be(slot(2) + 0x44, 128);
  slot(2)[0x48] = 0x80, slot(2)[0x49] = 0x11, slot(2)[0x4A] = 0x22, slot(2)[0x4B] = 0x33;  // ARGB of the first pixel
  const uint8_t date[6] = {0x07, 0xEA, 12, 2, 15, 40};  // 2026-12-02 15:40
  std::memcpy(slot(2) + 0x5045C, date, 6);
  {
    std::string file;
    const size_t quarter = blob.size() / 4;  // 4 "ZLIB" blocks, as the game writes
    for (int k = 0; k < 4; ++k) {
      const size_t a = quarter * size_t(k), b = k == 3 ? blob.size() : a + quarter;
      const std::vector<uint8_t> z = ZlibStored(std::vector<uint8_t>(blob.begin() + std::ptrdiff_t(a), blob.begin() + std::ptrdiff_t(b)));
      uint8_t h[16] = {'Z', 'L', 'I', 'B'};
      Put32Le(h + 8, uint32_t(z.size())), Put32Le(h + 12, uint32_t(b - a));
      file.append(reinterpret_cast<const char*>(h), 16).append(reinterpret_cast<const char*>(z.data()), z.size());
    }
    WriteFile(title / "00000001" / "00PaintTool.pt" / "SaveData.Dat", file);
  }
  const launcher::LogoSave save = launcher::ReadLogoSave(user);
  Check(save.save_exists && save.logos_file && save.error.empty(), "ReadLogoSave finds the save and reads 00PaintTool.pt: " + save.error);
  Check(save.slots[0].used && save.slots[2].used && !save.slots[1].used && save.Free() == 18, "slots 1 and 3 used, 18 free");
  Check(save.slots[2].w == 128 && save.slots[2].rgba.size() == 128 * 128 * 4 && save.slots[2].rgba[0] == 0x11 && save.slots[2].rgba[3] == 0x80,
        "slot 3: 128x128, ARGB read as RGBA");
  Check(save.slots[2].date == "2026-12-02 15:40", "slot 3's date: " + save.slots[2].date);

  // ---- 3. the plan (the writer itself: tools\tests\logo_write_test.cpp)
  std::string err;
  const std::vector<fs::path> pngs = {tmp / "stage" / "pick1_01.png", tmp / "stage" / "pick1_02.png", tmp / "stage" / "pick1_03.png"};
  const std::vector<launcher::LogoJob> jobs = launcher::PlanLogoJobs(save, pngs, err, 128);
  Check(jobs.size() == 3 && jobs[0].slot == 1 && jobs[1].slot == 3 && jobs[2].slot == 4 && jobs[0].size == 128,
        "PlanLogoJobs: the first free slots (2, 4, 5) in grid order, at 128");
  std::string err2;
  Check(launcher::PlanLogoJobs(save, std::vector<fs::path>(19, pngs[0]), err2).empty() && err2 == "only 18 free logo slot(s)",
        "PlanLogoJobs refuses more pictures than free slots (\"only 18 free logo slot(s)\")");

  // ---- 4. backups under a caller's folder, the newest 10 of a save, and the restore
  {
    const fs::path broot = tmp / "logo_backups", t2 = tmp / "user2" / "P" / launcher::kTitleId;
    WriteFile(t2 / "00000001" / "SaveData.dat" / "SaveData.Dat", "first");
    fs::path made;
    Check(launcher::MakeBackupIn(broot, t2, "before logo import", &made).empty() && fs::exists(made / launcher::kTitleId), "MakeBackupIn copies the save");
    std::vector<launcher::Backup> list = launcher::ListBackupsIn(broot, t2);
    Check(list.size() == 1 && list[0].label.find("before logo import") != std::string::npos, "ListBackupsIn lists it with its reason");
    WriteFile(t2 / "00000001" / "SaveData.dat" / "SaveData.Dat", "second");
    Check(launcher::RestoreBackupIn(broot, list[0], t2).empty() && ReadFile(t2 / "00000001" / "SaveData.dat" / "SaveData.Dat") == "first",
          "RestoreBackupIn puts the save back, byte for byte");
    Check(launcher::ListBackupsIn(broot, t2).size() == 2, "... after backing up the current save first");
    for (int k = 0; k < 10; ++k) launcher::MakeBackupIn(broot, t2, "by hand");
    Check(launcher::ListBackupsIn(broot, t2).size() == 10, "the newest 10 of a save are kept");
  }

  // ---- 5. the originals: 2K14_LOGO<N>.<ext>, never overwritten
  {
    namespace lo = mlauncher::logo_originals;
    const fs::path dir = tmp / "files" / "logos";
    WriteFile(tmp / "stage" / "a.orig.jpeg", "jpeg bytes");
    WriteFile(tmp / "stage" / "b.orig.png", "png bytes");
    WriteFile(tmp / "stage" / "c.orig.png", "png bytes 2");
    Check(lo::Keep(tmp / "stage" / "a.orig.jpeg", dir, 3, ".jpeg", "20261202_154000").empty() && ReadFile(dir / "2K14_LOGO3.jpeg") == "jpeg bytes",
          "Keep: the picked file's bytes as 2K14_LOGO3.jpeg");
    Check(lo::Find(dir, 3) == dir / "2K14_LOGO3.jpeg" && lo::Find(dir, 4).empty(), "Find: logo 3's original, none for 4");
    WriteFile(dir / "2K14_LOGO10.png", "ten");
    Check(lo::Find(dir, 1).empty() && lo::Find(dir, 10) == dir / "2K14_LOGO10.png", "Find: 2K14_LOGO10 is not logo 1's");
    Check(lo::Keep(tmp / "stage" / "b.orig.png", dir, 3, ".png", "20261202_154000").empty() && ReadFile(dir / "2K14_LOGO3.png") == "png bytes" &&
              ReadFile(dir / "2K14_LOGO3_replaced_20261202_154000.jpeg") == "jpeg bytes" && !fs::exists(dir / "2K14_LOGO3.jpeg"),
          "Keep again: the earlier original is renamed aside, not overwritten");
    Check(lo::Keep(tmp / "stage" / "c.orig.png", dir, 3, ".png", "20261202_154000").empty() && ReadFile(dir / "2K14_LOGO3.png") == "png bytes 2" &&
              ReadFile(dir / "2K14_LOGO3_replaced_20261202_154000.png") == "png bytes",
          "a third: the second aside under its own name");
    Check(lo::Find(dir, 3) == dir / "2K14_LOGO3.png", "Find: the newest after the renames");
    Check(!lo::Keep(tmp / "stage" / "missing.png", dir, 5, ".png", "x").empty() && lo::Find(dir, 5).empty(), "Keep of a missing file says so");
    // which logo an original belongs to (review finding 5): named only while the slot holds the imported picture
    const fs::path prints = tmp / "files" / "prints.txt";
    const std::vector<uint8_t> a = {1, 2, 3, 255}, b = {1, 2, 4, 255};
    const uint64_t pa = lo::Print(a, 1, 1), pb = lo::Print(b, 1, 1);
    Check(pa && pb && pa != pb && lo::Print(a, 1, 1) == pa && lo::Print(a, 2, 1) != pa && lo::Print({}, 0, 0) == 0,
          "Print: same picture same print; another picture or size another print; no picture none");
    Check(lo::FindFor(dir, prints, 3, pa).empty(), "FindFor: no print recorded, no original named");
    Check(lo::SavePrint(prints, 3, pa).empty() && lo::SavePrint(prints, 10, pb).empty() && lo::FindFor(dir, prints, 3, pa) == dir / "2K14_LOGO3.png",
          "FindFor: slot 3 holds the imported picture: its original");
    Check(lo::FindFor(dir, prints, 3, pb).empty() && lo::FindFor(dir, prints, 3, 0).empty(),
          "FindFor: a logo painted in the game into slot 3 later (another print) is not named as the original");
    Check(lo::SavePrint(prints, 3, pb).empty() && lo::FindFor(dir, prints, 3, pb) == dir / "2K14_LOGO3.png" &&
              lo::FindFor(dir, prints, 10, pb) == dir / "2K14_LOGO10.png" && lo::ReadPrints(prints).size() == 2,
          "SavePrint: a slot's newest import replaces its print, other slots kept");
    // S113 LOGODEL: DELETE LOGO drops the slot's print; the original file and the other slots stay
    Check(lo::DropPrint(prints, 3).empty() && lo::FindFor(dir, prints, 3, pb).empty() && lo::FindFor(dir, prints, 10, pb) == dir / "2K14_LOGO10.png" &&
              lo::ReadPrints(prints).size() == 1 && lo::Find(dir, 3) == dir / "2K14_LOGO3.png" && lo::DropPrint(prints, 3).empty(),
          "DropPrint: a deleted logo's print is gone, its original kept, slot 10 untouched, a second drop is harmless");
  }

  // ---- 6. the Java answer number = the native event (LauncherActivity.EV_LOGOS_PICKED, mobile_platform.h Event::Kind)
  {
    const std::string h = ReadFile(root / "src" / "launcher_mobile" / "mobile_platform.h");
    const size_t a = h.find("enum Kind {"), b = h.find("} kind", a);
    int index = -1, n = 0;
    if (a != std::string::npos && b != std::string::npos) {
      std::istringstream body(h.substr(a + 11, b - a - 11));
      for (std::string line; std::getline(body, line);) {
        const size_t k = line.find_first_not_of(" \t");
        if (k == std::string::npos || line.compare(k, 2, "//") == 0 || line[k] != 'k') continue;
        if (line.compare(k, 12, "kLogosPicked") == 0) index = n;
        ++n;
      }
    }
    const std::string j = ReadFile(root / "android" / "java" / "io" / "github" / "jarrodfeng" / "wwe2k14" / "LauncherActivity.java");
    std::smatch m;
    const bool found = std::regex_search(j, m, std::regex("EV_LOGOS_PICKED = (\\d+)"));
    Check(index >= 0 && found && std::stoi(m[1].str()) == index,
          "EV_LOGOS_PICKED (" + (found ? m[1].str() : std::string("missing")) + ") = Event::kLogosPicked (" + std::to_string(index) + ")");
    const std::string u = ReadFile(root / "android" / "java" / "io" / "github" / "jarrodfeng" / "wwe2k14" / "UserFolder.java");
    Check(u.find("{\"logos\", \"logos\"}") != std::string::npos, "UserFolder.java: logos is one of the player's items (it moves with the folder)");
  }

  fs::remove_all(tmp, ec);
  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
