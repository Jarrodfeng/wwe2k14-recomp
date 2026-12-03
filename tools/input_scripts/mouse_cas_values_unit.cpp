// S114 CASHELD: unit for the cas_values family's value rows (src\mouse_rules\cas_values.h / .inc): the CAS ATTRIBUTES and HIT POINT
// RATIO pages. Pure: planted guest words and planted drawn boxes, no game, no SDK. Build: pwsh -NoProfile -File
// tools\input_scripts\build_mouse_cas_values_unit.ps1; run .\out\tools\mouse_cas_values_unit.exe (exit 0 = all pass).
// The boxes are where the CASI layout (q layout 5) puts them: ATTRIBUTES row k's band 2151 + k at y 118 + 24k (x 120..660), label
// 2197 + k at x 144.., arrows 726 / 727 at x 370 / 530 (on the cursor row only), gauge caps 141 + 4k / 143 + 4k at x 380..388 /
// 512..520; HIT POINT RATIO row k's band 2270 + k at y 118 + 48k, label 2281 + k, arrows 728 + 2k / 729 + 2k at x 248 / 568, gauge
// caps 197 + 4k / 199 + 4k at x 256..264 / 552..560. The pages step their values only from the HELD word (sub_833F43B8 /
// sub_833F3690), so a value click must hold, never press, and A is the page's only on the ACCEPT row (14 / 4).
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cv = wwe2k14::cas_values_rules;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

struct Env {
  std::map<uint32_t, uint32_t> w;
  std::map<int32_t, mr::Box> drawn;  // element -> its drawn box (the recorder's, here planted)
  uint64_t frame = 100;
  uint32_t Rd(uint32_t a) const {
    auto it = w.find(a);
    return it == w.end() ? 0u : it->second;
  }
  uint64_t Frame() const { return frame; }
  bool Scripted() const { return false; }
  bool ScriptBusy() const { return false; }
  mr::Box ElementBox(const mr::Rule&, uint32_t, int32_t element) const {
    auto it = drawn.find(element);
    return it == drawn.end() ? mr::Box{} : it->second;
  }
  mr::Box CellBox(const mr::Rule& r, uint32_t page, uint32_t, int col, int row) const {
    return mr::DrawnCellBox(*this, r, page, col, row);
  }
  mr::Box TabBox(const mr::Rule&, uint32_t, uint32_t, bool) const { return {}; }
};

static int RuleIndex(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return i;
  return -1;
}

// One page: its rows, bands, labels and the d-pad masks of pad slot 0 (table 0x8200F510: right 8, left 4); the cursor on row 3 and
// the arrows (S114 ARROWS) drawn there only, as the pages' highlights do: left at lx.., right at rx.., 16 wide.
static void Plant(Env& e, uint32_t page, uint32_t vt, int rows, int32_t band, int32_t label, int32_t left, int32_t right, int step,
                  float pitch, float lx, float rx) {
  const uint32_t obj = page + 28;
  e.w[page] = vt;
  e.w[obj + mr::kMRow] = 3, e.w[obj + mr::kMRows] = uint32_t(rows), e.w[obj + mr::kMRowWrap] = 1, e.w[obj + mr::kMRowOn] = 1;
  e.w[mr::kPadTable + 0] = 1, e.w[mr::kPadTable + 4] = 8, e.w[mr::kPadTable + 8] = 2, e.w[mr::kPadTable + 12] = 4;
  for (int k = 0; k < rows; ++k) {
    const float y = 118.f + pitch * float(k);
    e.drawn[band + k] = mr::Box{120, y, 660, y + pitch, true};
    e.drawn[label + k] = mr::Box{144, y + 2, 274, y + 18, true};
  }
  const float y3 = 118.f + pitch * 3;
  e.drawn[left + 3 * step] = mr::Box{lx, y3 + 2, lx + 16, y3 + 18, true};
  e.drawn[right + 3 * step] = mr::Box{rx, y3 + 2, rx + 16, y3 + 18, true};
}

static void ValueRows(const char* name, uint32_t vt, int rows, int value_rows, int32_t band, int32_t label, int32_t left,
                      int32_t right, int step, float pitch, float lx, float rx, uint32_t word, int lo, int hi) {
  const int ri = RuleIndex(name);
  CHECK(ri >= 0, "%s row missing", name);
  if (ri < 0) return;
  const mr::Rule& R = mr::kRules[ri];
  CHECK(R.page_vt == vt && R.page_off == 28, "%s: page %08x +%u", name, R.page_vt, R.page_off);
  CHECK(R.value.word == word && R.value.size == 1 && R.value.word_step == 1 && R.value.min == lo && R.value.max == hi &&
            R.value.left == left && R.value.right == right && R.value.arrow_step == step && R.value.bar < 0 && R.value.held,
        "%s: Value word %u size %d step %d range %d..%d arrows %d / %d (+%d) bar %d held %d", name, R.value.word, int(R.value.size),
        R.value.word_step, R.value.min, R.value.max, R.value.left, R.value.right, R.value.arrow_step, R.value.bar, int(R.value.held));
  CHECK(R.value.rows == (1ull << value_rows) - 1, "%s: value rows %llx", name, (unsigned long long)R.value.rows);
  CHECK(R.cells.band_first == band && R.cells.first == label, "%s: band %d label %d", name, R.cells.band_first, R.cells.first);

  Env e;
  const uint32_t page = 0x40000000u, obj = page + 28;
  Plant(e, page, vt, rows, band, label, left, right, step, pitch, lx, rx);
  CHECK(mr::Find(e, obj) == ri, "%s not found by its page (%d)", name, mr::Find(e, obj));
  mr::State s;
  s.obj = obj, s.rule = ri, s.seen = e.frame;
  const float y3 = 118.f + pitch * 3 + 10;
  // Row 3's right / left arrow (S114 ARROWS): row 3, then a HELD step (the value word must move one unit).
  CHECK(mr::Click(s, e, rx + 8, y3), "%s: a click on row 3's right arrow was not taken", name);
  mr::Want w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.click && w.row == 3 && w.val == mr::kValRight, "%s: right arrow: row %d val %d", name, w.row, int(w.val));
  s.want = 0;
  CHECK(mr::Click(s, e, lx + 8, y3), "%s: a click on row 3's left arrow was not taken", name);
  w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.row == 3 && w.val == mr::kValLeft, "%s: left arrow: row %d val %d", name, w.row, int(w.val));
  // Anywhere else on the row's band (the gap right of the label, x 400) or its label: a select, no step (S114 ARROWS).
  for (const float x : {400.f, 200.f}) {
    s.want = 0;
    CHECK(mr::Click(s, e, x, y3), "%s: a click on row 3's band at x %.0f was not taken", name, x);
    w = mr::Unpack(s.want.load());
    CHECK(w.valid && w.row == 3 && w.val == mr::kValSelect, "%s: band click at x %.0f: row %d val %d", name, x, w.row, int(w.val));
  }
  // The ACCEPT row: no value; its click = walk + A.
  s.want = 0;
  CHECK(mr::Click(s, e, 200, 118.f + pitch * float(value_rows) + 10), "%s: a click on ACCEPT was not taken", name);
  w = mr::Unpack(s.want.load());
  CHECK(w.valid && w.row == value_rows && w.val == mr::kValNone, "%s: ACCEPT: row %d val %d", name, w.row, int(w.val));

  // What the gauge hook arms (a bar target on row 3), stepped on row 3 with the value below it: RIGHT HELD (+60), nothing pressed.
  e.w[obj + mr::kMRow] = 3;
  const uint32_t byte3 = page + word + 3;  // row 3's byte: the low byte of the aligned word
  e.w[byte3 & ~3u] = uint32_t(lo + 5);
  s.want = mr::Pack(mr::Want{true, true, 0, 3, false, mr::kValBar}, 7);
  s.value_target = mr::PackValue(lo + 20, 7);
  mr::StepResult st = mr::Step(s, e, obj);
  CHECK(st.held == 8 && st.bits == 0 && !st.done, "%s: bar walk up: held %u bits %u done %d", name, st.held, st.bits, int(st.done));
  e.w[byte3 & ~3u] = uint32_t(lo + 30);
  s.want = mr::Pack(mr::Want{true, true, 0, 3, false, mr::kValBar}, 8);
  s.value_target = mr::PackValue(lo + 20, 8);
  st = mr::Step(s, e, obj);
  CHECK(st.held == 4 && st.bits == 0, "%s: bar walk down: held %u bits %u", name, st.held, st.bits);
}

int main() {
  ValueRows("cas_attributes", 0x821C0098u, 15, 14, 2151, 2197, 726, 727, 0, 24.f, 362, 522, 952, 1, 100);
  ValueRows("cas_hp_ratio", 0x821BFDE8u, 5, 4, 2270, 2281, 728, 729, 2, 48.f, 240, 560, 948, 15, 55);

  // The gauges (the family hook's geometry): the layout's caps, the fill from 3/4 of the L cap to 1/4 of the R cap.
  CHECK(cv::GaugesOf(0x821C0098u) == &cv::kAttributes && cv::GaugesOf(0x821BFDE8u) == &cv::kHpRatio && !cv::GaugesOf(0),
        "GaugesOf");
  CHECK(cv::GaugeValueAt(386, 380, 388, 512, 520, 100) == 0, "ATTRIBUTES fill left end");
  CHECK(cv::GaugeValueAt(514, 380, 388, 512, 520, 100) == 100, "ATTRIBUTES fill right end");
  CHECK(cv::GaugeValueAt(450, 380, 388, 512, 520, 100) == 50, "ATTRIBUTES fill middle = %d", cv::GaugeValueAt(450, 380, 388, 512, 520, 100));
  CHECK(cv::GaugeValueAt(381, 380, 388, 512, 520, 100) == 0 && cv::GaugeValueAt(519, 380, 388, 512, 520, 100) == 100, "ATTRIBUTES clamp");
  CHECK(cv::GaugeValueAt(262, 256, 264, 552, 560, 55) == 0 && cv::GaugeValueAt(554, 256, 264, 552, 560, 55) == 55, "HP ends");
  CHECK(cv::GaugeValueAt(262.f + 292.f * 20.f / 55.f, 256, 264, 552, 560, 55) == 20, "HP 20 = %d",
        cv::GaugeValueAt(262.f + 292.f * 20.f / 55.f, 256, 264, 552, 560, 55));

  if (g_fail) {
    std::printf("mouse_cas_values_unit: %d FAIL\n", g_fail);
    return 1;
  }
  std::printf("mouse_cas_values_unit: all pass\n");
  return 0;
}
