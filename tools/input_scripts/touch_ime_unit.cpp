// S114 TOUCHIME: unit for src/touch_ime_core.h (pure: planted drawn boxes, no game, no SDK). Build:
// pwsh -NoProfile -File tools\input_scripts\build_touch_ime_unit.ps1; run out\tools\touch_ime_unit.exe (exit 0 = all pass).
#include <cstdio>
#include <map>

#include "../../src/touch_ime_core.h"

namespace ti = wwe2k14::touch_ime;
namespace ub = wwe2k14::ui_box;

static int g_fail = 0;
#define CHECK(c, ...)                    \
  do {                                   \
    if (!(c)) {                          \
      std::printf("FAIL: " __VA_ARGS__); \
      std::printf("\n");                 \
      ++g_fail;                          \
    }                                    \
  } while (0)

// A frame of drawn boxes: element -> its screen box.
struct Drawn {
  std::map<int, ub::Box> boxes;
  void Add(int e, float x0, float y0, float x1, float y1) { boxes[e] = ub::Box{x0, y0, x1, y1, true}; }
  bool On(float x, float y) const {
    return ti::OnInputText(
        [&](int e, ub::Box& b) {
          auto i = boxes.find(e);
          if (i == boxes.end()) return false;
          b = i->second;
          return true;
        },
        x, y);
  }
};

int main() {
  // The element ranges: groups 3..6 = 159..208, minus each line variant's three glow strips.
  for (int e = 0; e < 159; ++e) CHECK(!ti::IsInputText(e), "board element %d is not input text", e);
  for (int e = 209; e < 260; ++e) CHECK(!ti::IsInputText(e), "element %d past the layout is not input text", e);
  for (int e : {159, 160, 161, 172, 173, 174, 186, 187, 188}) CHECK(!ti::IsInputText(e), "glow strip %d is not input text", e);
  for (int e : {162, 164, 167, 168, 171, 175, 177, 180, 181, 185, 189, 191, 194, 196, 200, 201, 202, 204, 207, 208})
    CHECK(ti::IsInputText(e), "field element %d is input text", e);
  int count = 0;
  for (int e = 0; e < 300; ++e) count += ti::IsInputText(e);
  CHECK(count == 50 - 9, "41 input text elements, got %d", count);

  // Nothing drawn: no hit.
  Drawn none;
  CHECK(!none.On(640, 280), "nothing drawn: not on the input text");

  // The one-line variant drawn (screen boxes: the layout's 640 x 360 units x 2): the field body 164, a glow strip 160 that reaches
  // the top key row, and a key's select box 38.
  Drawn one;
  one.Add(164, 310, 262, 974, 298);  // the field body
  one.Add(160, 276, 264, 1008, 352); // the glow strip (lower edge over the keys)
  one.Add(38, 328, 322, 360, 354);   // the key '1' (not an input element: never asked)
  CHECK(one.On(640, 280), "a tap on the field body is on the input text");
  CHECK(!one.On(344, 340), "a tap on the key under the glow strip is not on the input text");
  CHECK(!one.On(640, 340), "a tap on the glow strip alone is not on the input text");
  CHECK(!one.On(100, 280), "a tap left of the field is not on the input text");

  // The text line itself (its measured string) and the raw variant's field.
  Drawn text;
  text.Add(167, 400, 268, 600, 292);
  CHECK(text.On(500, 280), "a tap on the typed text is on the input text");
  Drawn raw;
  raw.Add(202, 140, 56, 1140, 312);
  CHECK(raw.On(640, 100), "a tap on the raw variant's field is on the input text");
  CHECK(!raw.On(640, 330), "below the raw field is not on the input text");

  if (g_fail) {
    std::printf("touch_ime_unit: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("touch_ime_unit: all passed\n");
  return 0;
}
