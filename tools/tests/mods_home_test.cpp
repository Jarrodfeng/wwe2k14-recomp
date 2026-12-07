// S112 MODSHOME: the unit of src/launcher/mods_home_core.h (the MODS home's category list, tile grid, picture crop, text size and soft
// shadow), built and run by tools/tests/mods_home_test.ps1 (which passes the repo root as argv[1] for the static checks). 0 game runs.
//   (a) columns: 2 on an upright phone, 3 on a turned phone and on the PC launcher at 1280x720 and 1920x1080 (100 % and 150 %); the
//       switch at exactly three minimum tiles; a planted twin that counts pixels instead of units gives a 412 dp phone 3 columns;
//   (b) the grid: tiles inside the width, never overlapping, square, the wide button under every tile and as wide as the grid; a last row
//       with fewer tiles centred (a planted twin that left-aligns it is caught); a 6th category reflows with no other change;
//   (c) reflow: the tile size never shrinks as the width grows within one column count (a rotation / a window resize is smooth);
//   (d) height fit (the PC page): the home fits 1280x720 and 1920x1080 with 3 columns, never below min_fit (a planted twin that ignores
//       the height overflows 720);
//   (e) the picture's crop keeps its shape (a planted twin that stretches it is caught) and is centred;
//   (f) the text: inside the tile's width, at most its cap of the height;
//   (g) the shadow: every layer down-right, the nearest within a third of the offset (no gap), the furthest at most 1.6 offsets, the
//       offset a small part of the glyph height (a planted twin that starts at the full offset is caught);
//   (h) the PC tabs: each tab's category, TITLES on the TRONS page, the page keeps the tab when it is its own;
//   (i) static: both launchers decode JPEG (STBI_ONLY_JPEG beside STBI_ONLY_PNG), the PC's resource number and the phone's file name are
//       the ones CMake / the APK script carry, both launchers include mods_home.h and draw ModsHome.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "launcher/mods_home_core.h"

namespace mh = launcher::mods_home;

namespace {
int fails = 0;
#define CHECK(x)                                       \
  do {                                                 \
    if (!(x)) {                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #x); \
      ++fails;                                         \
    }                                                  \
  } while (0)

// The PC launcher's page width at a window width (the band 310 dp, the gap 24 dp, the child's padding 8 px a side; widgets_nav.inc
// NavGeometry, automation_frame.inc) and its height for the tiles (the window less the MODS heading, its spacing and the padding).
float PcPageW(float window_w, float dpi) { return window_w - 310 * dpi - 24 * dpi - 16; }
float PcTilesH(float window_h, float dpi) { return window_h - 16 - 1.6f * 13 * dpi * 2.2f - 16 * dpi; }
// The phone's page width (mobile_main.cpp SectionPage: 16 dp padding a side, at most 760 dp).
float PhonePageW(float screen_dp, float u) { return std::min(screen_dp - 32, 760.f) * u; }

// ---- planted twins (each one wrong in one way the checks must see)
int TwinColumnsPixels(float width, float /*unit*/) {  // forgets the unit
  const int fit = int(std::floor((width + 12) / (190 + 12)));
  return std::clamp(fit, 2, 3);
}
mh::Rect TwinTileLeft(const mh::Grid& g, int i) {  // the last row left-aligned
  mh::Rect r;
  r.x = g.x0 + float(i % g.cols) * (g.side + g.gap), r.y = float(i / g.cols) * (g.side + g.gap), r.w = r.h = g.side;
  return r;
}
mh::Uv TwinCoverStretch(int, int, float, float) { return mh::Uv{}; }
int TwinShadowFar(float px, mh::ShadowLayer out[mh::kShadowLayers]) {  // every layer at the full offset and beyond
  const float o = std::max(1.f, px * 0.07f);
  int n = 0;
  for (int i = 0; i < 4; ++i) out[n++] = {o * (1 + 0.2f * float(i)), o * (1 + 0.2f * float(i)), 46};
  return n;
}

// ---- the checks (each returns true when the thing checked is right; used on ours and on the twins)
bool LastRowCentred(const mh::Grid& g, mh::Rect (*tile)(const mh::Grid&, int)) {
  const int last_row = (g.count - 1) / g.cols, in_last = g.count - last_row * g.cols;
  if (in_last == g.cols) return true;
  const mh::Rect first = tile(g, last_row * g.cols), end = tile(g, g.count - 1);
  const float left = first.x - g.x0, right = (g.x0 + g.width) - (end.x + end.w);
  return std::fabs(left - right) < 1.f;
}
mh::Rect OurTile(const mh::Grid& g, int i) { return g.Tile(i); }
bool KeepsShape(const mh::Uv& uv, int iw, int ih, float w, float h) {
  const float shown = (uv.u1 - uv.u0) * float(iw) / ((uv.v1 - uv.v0) * float(ih));
  return std::fabs(shown - w / h) < 1e-3f * (w / h);
}
bool ShadowRight(int (*fn)(float, mh::ShadowLayer*), float px) {
  mh::ShadowLayer l[mh::kShadowLayers];
  const int n = fn(px, l);
  if (n <= 0) return false;
  const float o = std::max(1.f, px * 0.07f);
  float nearest = 1e9f, furthest = 0;
  for (int i = 0; i < n; ++i) {
    if (l[i].dx < 0 || l[i].dy < 0 || l[i].alpha <= 0 || l[i].alpha > 255) return false;
    const float dist = std::max(l[i].dx, l[i].dy);
    nearest = std::min(nearest, dist), furthest = std::max(furthest, dist);
  }
  return nearest <= o / 3.f + 1e-4f && furthest <= 1.6f * o + 1e-4f && o <= 0.1f * px + 1;
}

bool GridSound(const mh::Grid& g, float width) {
  for (int i = 0; i < g.count; ++i) {
    const mh::Rect a = g.Tile(i);
    if (a.w != a.h || a.w <= 0) return false;
    if (a.x < -0.5f || a.x + a.w > width + 0.5f) return false;
    if (a.y + a.h > g.wide.y - g.gap + 0.5f) return false;  // above the wide button
    for (int j = i + 1; j < g.count; ++j) {
      const mh::Rect b = g.Tile(j);
      const bool apart = a.x + a.w <= b.x + 0.01f || b.x + b.w <= a.x + 0.01f || a.y + a.h <= b.y + 0.01f || b.y + b.h <= a.y + 0.01f;
      if (!apart) return false;
    }
  }
  return std::fabs(g.wide.w - g.width) < 0.01f && std::fabs(g.wide.x - g.x0) < 0.01f && g.height >= g.wide.y + g.wide.h - 0.01f;
}

std::string Slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
bool Has(const std::string& s, const std::string& w) { return s.find(w) != std::string::npos; }
}  // namespace

int main(int argc, char** argv) {
  // (a) columns
  const float phone_u = 2.75f;  // a 1080 px wide phone at 392 dp: ui scale 2.75
  CHECK(mh::Columns(PhonePageW(360, phone_u), phone_u) == 2);
  CHECK(mh::Columns(PhonePageW(412, phone_u), phone_u) == 2);
  CHECK(mh::Columns(PhonePageW(915, phone_u), phone_u) == 3);  // turned
  CHECK(mh::Columns(PhonePageW(800, 2.f), 2.f) == 3);          // an upright tablet is wide
  CHECK(mh::Columns(PcPageW(1280, 1), 1) == 3);
  CHECK(mh::Columns(PcPageW(1920, 1), 1) == 3);
  CHECK(mh::Columns(PcPageW(1280, 1.5f), 1.5f) == 2);  // (1280 at 150 % = a 508-unit page: narrow, like an upright phone)
  CHECK(mh::Columns(PcPageW(1920, 1.5f), 1.5f) == 3);
  CHECK(mh::Columns(PcPageW(800, 1), 1) == 2);  // a narrow window
  CHECK(mh::Columns(3 * 190 + 2 * 12, 1) == 3);
  CHECK(mh::Columns(3 * 190 + 2 * 12 - 1, 1) == 2);
  CHECK(mh::Columns(100000, 1) == 3 && mh::Columns(1, 1) == 2);
  CHECK(TwinColumnsPixels(PhonePageW(412, phone_u), phone_u) == 3);  // the twin is caught: 3 columns on an upright phone

  // (b) the grid
  for (float sw : {360.f, 392.f, 412.f, 600.f, 760.f, 915.f}) {
    mh::Params p;
    p.width = PhonePageW(sw, phone_u), p.unit = phone_u;
    const mh::Grid g = mh::Layout(p);
    CHECK(GridSound(g, p.width));
    CHECK(LastRowCentred(g, OurTile));
    CHECK(g.count == mh::kCategoryCount);
  }
  {
    mh::Params p;
    p.width = PhonePageW(412, phone_u), p.unit = phone_u;
    const mh::Grid g = mh::Layout(p);
    CHECK(g.cols == 2 && g.rows == 3);
    CHECK(!LastRowCentred(g, TwinTileLeft));  // the twin is caught
    p.count = mh::kCategoryCount + 1;         // a 6th category: one more tile, nothing else
    const mh::Grid g6 = mh::Layout(p);
    CHECK(g6.count == 6 && g6.rows == 3 && GridSound(g6, p.width));
    p.width = PhonePageW(915, phone_u);
    const mh::Grid g6w = mh::Layout(p);
    CHECK(g6w.cols == 3 && g6w.rows == 2 && GridSound(g6w, p.width) && LastRowCentred(g6w, OurTile));
  }

  // (c) reflow: within one column count the tile never shrinks as the width grows
  {
    float last_side = 0;
    int last_cols = 0;
    for (float w = 300; w <= 2400; w += 7) {
      mh::Params p;
      p.width = w;
      const mh::Grid g = mh::Layout(p);
      if (g.cols == last_cols) CHECK(g.side >= last_side);
      CHECK(GridSound(g, w));
      last_side = g.side, last_cols = g.cols;
    }
  }

  // (d) the PC page fits its window
  for (auto wh : {std::pair<float, float>{1280, 720}, {1920, 1080}}) {
    for (float dpi : {1.f, 1.5f}) {
      if (dpi == 1.5f && wh.first == 1280) continue;  // (1280x720 at 150 % is 853x480 in units: the page scrolls, below)
      mh::Params p;
      p.width = PcPageW(wh.first, dpi), p.height = PcTilesH(wh.second, dpi), p.unit = dpi;
      const mh::Grid g = mh::Layout(p);
      CHECK(g.cols == 3);
      CHECK(g.height <= p.height + 0.5f);
      CHECK(GridSound(g, p.width));
      // the twin that ignores the height: the side from the width alone overflows
      const float side_w = std::floor((p.width - 2 * g.gap) / 3);
      if (wh.second == 720) CHECK(2 * side_w + g.gap + g.gap + g.wide.h > p.height);
    }
  }
  {
    mh::Params p;
    p.width = PcPageW(1280, 1.5f), p.height = PcTilesH(720, 1.5f), p.unit = 1.5f;
    const mh::Grid g = mh::Layout(p);
    CHECK(g.side >= std::floor(p.min_fit * 1.5f) - 1);  // never below min_fit (the page scrolls instead)
  }
  // S115 TELAUNCH: the PC home stacks two wide buttons (ARENA VIEWER, the TRON EDITOR directly under it); one (the phone) is as before
  for (auto wh : {std::pair<float, float>{1280, 720}, {1920, 1080}}) {
    mh::Params p;
    p.width = PcPageW(wh.first, 1), p.height = PcTilesH(wh.second, 1), p.unit = 1;
    const mh::Grid one = mh::Layout(p);
    p.wides = 2;
    const mh::Grid two = mh::Layout(p);
    CHECK(one.wides == 1 && std::fabs(one.height - (one.wide.y + one.wide.h)) < 0.01f);
    CHECK(two.wides == 2 && two.cols == 3 && GridSound(two, p.width));
    CHECK(two.height <= p.height + 0.5f);                                  // both fit the window
    CHECK(two.side >= std::floor(p.min_fit) && two.side <= one.side);    // the tiles make the room, never below min_fit
    const mh::Rect a = two.Wide(0), b = two.Wide(1);
    CHECK(a.y == two.wide.y && a.h == two.wide.h && a.w == two.width);
    CHECK(std::fabs(b.y - (a.y + a.h + two.gap)) < 0.01f && b.x == a.x && b.w == a.w && b.h == a.h);  // directly under, as wide
    CHECK(std::fabs(two.height - (b.y + b.h)) < 0.01f);
  }

  // (e) the picture's crop
  for (auto box : {std::pair<float, float>{300, 300}, {900, 84}, {84, 300}}) {
    const mh::Uv uv = mh::Cover(2000, 1200, box.first, box.second);
    CHECK(KeepsShape(uv, 2000, 1200, box.first, box.second));
    CHECK(std::fabs((uv.u0 + uv.u1) - 1) < 1e-5f && std::fabs((uv.v0 + uv.v1) - 1) < 1e-5f);
    CHECK(uv.u0 >= 0 && uv.u1 <= 1 && uv.v0 >= 0 && uv.v1 <= 1);
  }
  CHECK(!KeepsShape(TwinCoverStretch(2000, 1200, 300, 300), 2000, 1200, 300, 300));  // the twin is caught

  // (f) the text size
  for (float side : {150.f, 266.f, 446.f}) {
    const float w100 = 560;  // "SUPERSTARS" at 100 px, about
    const float px = mh::TextPx(side, side, w100);
    CHECK(px * w100 / 100 <= side * 0.84f + 1);
    CHECK(px <= side * 0.22f + 0.01f);
    CHECK(px > side * 0.1f);  // large
  }

  // (g) the shadow
  for (float px : {20.f, 40.f, 64.f, 120.f}) {
    CHECK(ShadowRight(mh::Shadow, px));
    CHECK(!ShadowRight(TwinShadowFar, px));  // the twin is caught
  }

  // (h) the PC tabs: each tab's category page (TITLES on TRONS); a number that is no tab opens no page (the home), never a guess
  CHECK(mh::TabCategory(0) == mh::kTrons && mh::TabCategory(1) == mh::kTrons && mh::TabCategory(2) == mh::kLogos &&
        mh::TabCategory(3) == mh::kMusic && mh::TabCategory(4) == mh::kSuperstars);
  CHECK(mh::TabCategory(-1) == -1 && mh::TabCategory(5) == -1);

  // the list: Jarrod's five, in his order, names unique
  {
    const char* want[] = {"GAMEPLAY", "SUPERSTARS", "MUSIC", "LOGOS", "TRONS"};
    CHECK(mh::kCategoryCount == 5);
    std::set<std::string> names;
    for (int i = 0; i < mh::kCategoryCount; ++i) {
      CHECK(std::strcmp(mh::kCategories[i].name, want[i]) == 0);
      CHECK(std::strcmp(mh::Name(mh::kCategories[i].id), want[i]) == 0);
      names.insert(mh::kCategories[i].name);
    }
    CHECK(int(names.size()) == mh::kCategoryCount);
  }

  // (i) static
  if (argc > 1) {
    const std::string root = argv[1];
    const std::string pc = Slurp(root + "/src/launcher/launcher_main.cpp"), phone = Slurp(root + "/src/launcher_mobile/mobile_main.cpp");
    const std::string cmake = Slurp(root + "/CMakeLists.txt"), mcmake = Slurp(root + "/src/launcher_mobile/CMakeLists.txt");
    const std::string apk = Slurp(root + "/tools/android/build_apk.ps1");
    CHECK(Has(pc, "#define STBI_ONLY_JPEG") && Has(phone, "#define STBI_ONLY_JPEG"));
    CHECK(Has(pc, "#include \"mods_home.h\"") && Has(phone, "#include \"../launcher/mods_home.h\""));
    CHECK(Has(pc, "#include \"app/mods_home.inc\"") && Has(phone, "#include \"mods_home_group.inc\""));
    CHECK(Has(cmake, std::to_string(mh::kTileImageResource) + "=" + mh::kTileImageFile));
    CHECK(Has(mcmake, std::string("assets/launcher/") + mh::kTileImageFile));
    CHECK(Has(apk, std::string("assets\\launcher\\") + mh::kTileImageFile));
    const std::string pc_mods = Slurp(root + "/src/launcher/app/mods_superstars.inc");
    const std::string phone_group = Slurp(root + "/src/launcher_mobile/mods_home_group.inc");
    CHECK(Has(pc_mods, "ModsHome();") && Has(phone, "ModsHome();"));
    // (review) both dispatches are made from the one list (a row with no page does not compile: mods_home_pages_twin.cpp)
    CHECK(Has(pc_mods, "LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_PAGE_CASE)") && Has(phone, "LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_PAGE_CASE)"));
    CHECK(!Has(pc_mods, "CategoryTab") && !Has(Slurp(root + "/src/launcher/app/mods_home.inc"), "CategoryTab"));
    CHECK(Has(phone_group, "GoPage(kMods);"));  // a category page opens through GoPage (the MODS page's opening work)
    // (review) the PC test build reaches a category page without a tap (--page 8 --mods-cat N: the shots, the --music-play sheets)
    CHECK(Has(phone, "a == \"--mods-cat\"") && Has(phone, "mods_cat_ = test_.mods_cat"));
    // S115 TELAUNCH: the PC home's TRON EDITOR starts the Arena Viewer through LaunchArenaViewer (the same arguments) plus --tron-editor
    const std::string pc_home = Slurp(root + "/src/launcher/app/mods_home.inc");
    CHECK(Has(pc_home, "\"TRON EDITOR\"") && Has(pc_home, "\"--tron-editor\"") && Has(pc_home, "p.wides = kModsWideCount"));
    CHECK(Has(pc_home, "LaunchArenaViewer(kModsWide[i].more)") && Has(pc_mods, "void LaunchArenaViewer(const std::string& more"));
    // (review) LaunchArenaViewer's own body adds `more` to the arguments before they are handed over (LaunchImporter holds the same line,
    // so only the slice from LaunchArenaViewer to LaunchImporter counts); its twin takes `more` and drops it.
    auto passes_more = [](const std::string& src) {
      const size_t from = src.find("void LaunchArenaViewer("), to = src.find("void LaunchImporter(");
      if (from == std::string::npos || to == std::string::npos || to < from) return false;
      const std::string body = src.substr(from, to - from);
      const size_t m = body.find("a += \" \" + more;"), w = body.find("Widen(a)");
      return m != std::string::npos && w != std::string::npos && m < w;
    };
    std::string twin_mods = pc_mods;
    const size_t drop = twin_mods.find("a += \" \" + more;");
    if (drop != std::string::npos) twin_mods.erase(drop, std::strlen("a += \" \" + more;"));
    CHECK(passes_more(pc_mods) && !passes_more(twin_mods));
    // S115 TEPHONE: the phone home's TRON EDITOR under ARENA VIEWER starts the viewer through StartViewer with --tron-editor; every
    // non-importer start passes the save folder (--user-data), and only the importer gets the importer's name and settings file
    CHECK(Has(phone_group, "\"TRON EDITOR\"") && Has(phone_group, "\"--tron-editor\"") && Has(phone_group, "p.wides = kModsWideCount"));
    CHECK(Has(phone_group, "g.Wide(i)") && Has(phone_group, "StartViewer({kModsWide[i].more})"));
    CHECK(Has(phone, "more.front() == \"--importer\"") && Has(phone, "if (importer) {"));
    CHECK(Has(phone, "if (!importer) args.push_back(\"--user-data\"), args.push_back(U8(SaveDir()));"));
    {  // the phone's layout (no height: the page scrolls): two wide buttons stack, the tiles keep their size
      mh::Params p;
      p.width = 400, p.unit = 1;
      const mh::Grid one = mh::Layout(p);
      p.wides = 2;
      const mh::Grid two = mh::Layout(p);
      const mh::Rect b = two.Wide(1);
      CHECK(two.side == one.side && std::fabs(b.y - (two.wide.y + two.wide.h + two.gap)) < 0.01f);
      CHECK(std::fabs(two.height - (b.y + b.h)) < 0.01f && std::fabs(two.height - one.height - two.gap - two.wide.h) < 0.01f);
    }
  } else {
    std::printf("(static checks skipped: no repo root given)\n");
  }

  if (fails) {
    std::printf("mods_home_test: %d FAILED\n", fails);
    return 1;
  }
  std::printf("mods_home_test: all passed\n");
  return 0;
}
