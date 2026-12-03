// S112 MODSHOME review: the compile-time half of the MODS home's unit (tools/tests/mods_home_test.ps1). A launcher's category dispatch is
// made from the one list (src/launcher/mods_home_core.h LAUNCHER_MODS_CATEGORIES + LAUNCHER_MODS_PAGE_CASE), the way both launchers'
// ModsPage write it. The script builds and runs this file as is (every row reaches its own page; a number that is no category reaches the
// home) and compiles it again with -DMODS_TWIN_MISSING_PAGE, a launcher that has no page for one row (a new category whose page was
// forgotten): that build must FAIL, naming the missing ModsPageTrons. 0 game runs.
#include <cstdio>

#include "launcher/mods_home_core.h"

namespace mh = launcher::mods_home;

struct TwinLauncher {
  int mods_cat_ = -1, shown = -2;
  void ModsPageGameplay() { shown = mh::kGameplay; }
  void ModsPageSuperstars() { shown = mh::kSuperstars; }
  void ModsPageMusic() { shown = mh::kMusic; }
  void ModsPageLogos() { shown = mh::kLogos; }
#ifndef MODS_TWIN_MISSING_PAGE
  void ModsPageTrons() { shown = mh::kTrons; }
#endif
  void Dispatch() {
    switch (mods_cat_) {
      LAUNCHER_MODS_CATEGORIES(LAUNCHER_MODS_PAGE_CASE)
      default: shown = -1; break;  // the home
    }
  }
};

int main() {
  int fails = 0;
  TwinLauncher t;
  for (int c = -1; c <= mh::kCategoryCount; ++c) {
    t.mods_cat_ = c, t.shown = -2;
    t.Dispatch();
    const int want = (c >= 0 && c < mh::kCategoryCount) ? c : -1;
    if (t.shown != want) std::printf("FAIL: category %d reached %d, not %d\n", c, t.shown, want), ++fails;
  }
  for (int i = 0; i < mh::kCategoryCount; ++i)
    if (int(mh::kCategories[i].id) != i) std::printf("FAIL: kCategories[%d] is category %d\n", i, int(mh::kCategories[i].id)), ++fails;
  if (fails) {
    std::printf("mods_home_pages_twin: %d FAILED\n", fails);
    return 1;
  }
  std::printf("mods_home_pages_twin: every row reaches its page\n");
  return 0;
}
