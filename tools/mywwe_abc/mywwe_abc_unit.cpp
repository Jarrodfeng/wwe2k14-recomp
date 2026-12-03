// S112 ABCMYWWE: host unit for src\mywwe_abc_core.h (the MY WWE EDIT SUPERSTARS list's (id, category) pairs in alphabetical order). Made-up names.
//   mywwe_abc_unit.exe     every check must PASS (exit 0; the last line is "PASS mywwe_abc_unit" or "FAIL mywwe_abc_unit").
// Built and run (with its planted twins) by tools\mywwe_abc\mywwe_abc_selftest.py.
#include <cstdio>
#include <string>
#include <vector>

#include "mywwe_abc_core.h"

namespace ma = wwe2k14::mywwe_abc;
using Pairs = std::vector<ma::Pair>;
using Names = std::vector<std::string>;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const std::string& what) {
  ++g_checks;
  if (!ok) {
    ++g_fail;
    std::printf("FAIL  %s\n", what.c_str());
  }
}

// "id:cat|id:cat|..." of the reordered pairs
static std::string Joined(const Pairs& p, const Names& n) {
  const Pairs out = ma::AbcPairs(p, n);
  Check(out.size() == p.size(), "the result has as many pairs as the input");
  std::string s;
  for (size_t i = 0; i < out.size(); ++i) {
    if (i) s += "|";
    s += std::to_string(out[i].id) + ":" + std::to_string(out[i].cat);
  }
  return s;
}

static void Cases() {
  // rank order in, alphabetical out; each category travels with its id
  {
    const Pairs p = {{300, 0}, {120, 1}, {455, 2}};
    const Names n = {"ZED", "ABEL", "MOSS"};
    Check(Joined(p, n) == "120:1|455:2|300:0", "three ids put in name order (a 3-cycle), each with its own category");
  }
  // already in order: unchanged
  {
    const Pairs p = {{101, 4}, {102, 5}, {103, 6}};
    const Names n = {"ALPHA", "BRAVO", "CHARLIE"};
    Check(Joined(p, n) == "101:4|102:5|103:6", "a list already in name order is unchanged");
  }
  // a created superstar (id < 100) moves like any roster id
  {
    const Pairs p = {{250, 0}, {7, 3}};
    const Names n = {"YOKO", "ANNA"};
    Check(Joined(p, n) == "7:3|250:0", "a created superstar (id below 100) takes its alphabetical place");
  }
  // a word of 500 or more keeps its place even with a name; a nameless id keeps its place
  {
    const Pairs p = {{300, 0}, {512, 7}, {120, 1}};
    const Names n = {"ZED", "AAA", "ABEL"};
    Check(Joined(p, n) == "120:1|512:7|300:0", "a word of 500 or more keeps its place (only character ids move)");
    const Pairs q = {{300, 0}, {200, 9}, {120, 1}};
    const Names m = {"ZED", "", "ABEL"};
    Check(Joined(q, m) == "120:1|200:9|300:0", "an id whose name was not read keeps its place");
  }
  // the collation is the select lists' one: case folded, a leading THE dropped
  {
    const Pairs p = {{110, 0}, {111, 0}, {112, 0}};
    const Names n = {"THE GIANT", "fandango", "JAKE"};
    Check(Joined(p, n) == "111:0|110:0|112:0", "case folded and THE GIANT under G (the select lists' collation)");
  }
  // equal names keep the game's rank order
  {
    const Pairs p = {{140, 1}, {141, 2}, {100, 0}};
    const Names n = {"SAME", "SAME", "ACE"};
    Check(Joined(p, n) == "100:0|140:1|141:2", "equal names keep the rank order between them");
  }
}

int main() {
  Cases();
  std::printf("%s mywwe_abc_unit (%d checks, %d failed)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
