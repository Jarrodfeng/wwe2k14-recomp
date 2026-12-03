// S114 PAINTPICK: unit for the Paint Tool's hue / saturation picker numbers (src\mouse_rules\logo.h PickerGeoFrom /
// PickerValuesAt / PickerValueAfterWheel). Pure: planted drawn boxes, no game, no SDK.
//   mouse_logo_pick_unit                 run every case (exit 0 = all pass)
//   mouse_logo_pick_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1:
//     no_scale     the cursor's own layout size is not passed (the context scale taken as 1 on a half-scale layout)
//     now_values   the origin is taken with the values the page holds now, not the ones the cursor was drawn with
//     wheel_up     a notch away from the player darkens (the sign of the wheel turned)
// The game's numbers: sub_833A2DA0 places PTLI 183 / 184 at x = H / 255 x 132 - 66, y = S / 255 x 56 - 37 (layout units, times the
// context scale; the screen is layout x 2); hue / saturation / value are 0..255 (sub_833AA2B0 / sub_833AA4F0 clamp them).
#include <cstdio>
#include <cstring>
#include <string>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace ml = wwe2k14::mouse_logo;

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

static std::string g_plant;
static bool Plant(const char* n) { return g_plant == n; }

// The screen box the game draws for a 16 x 16 cursor (layout units at scale 1) whose travel origin is (ox, oy) layout units, at
// context scale k, drawn with hue h / saturation s (anchor 4: centred).
struct Drawn {
  float x0, y0, x1, y1;
};
static Drawn DrawCursor(float ox, float oy, float k, int h, int s) {
  const float cx = ox + (float(h) * (1.0f / 255.0f) * 132.0f - 66.0f) * k;
  const float cy = oy + (float(s) * (1.0f / 255.0f) * 56.0f - 37.0f) * k;
  const float half = 8.0f * k;
  return Drawn{(cx - half) * 2, (cy - half) * 2, (cx + half) * 2, (cy + half) * 2};
}
// The screen point of the cursor's centre for (h, s).
static void Point(float ox, float oy, float k, int h, int s, float& ux, float& uy) {
  ux = (ox + (float(h) * 132.0f / 255.0f - 66.0f) * k) * 2;
  uy = (oy + (float(s) * 56.0f / 255.0f - 37.0f) * k) * 2;
}

static ml::PickerGeo Geo(float ox, float oy, float k, int h, int s, int now_h, int now_s) {
  const Drawn d = DrawCursor(ox, oy, k, h, s);
  const float lw = Plant("no_scale") ? 0.0f : 16.0f, lh = Plant("no_scale") ? 0.0f : 16.0f;
  const int gh = Plant("now_values") ? now_h : h, gs = Plant("now_values") ? now_s : s;
  return ml::PickerGeoFrom(d.x0, d.y0, d.x1, d.y1, lw, lh, gh, gs);
}

static void Case(const char* name, float ox, float oy, float k, int dh, int ds) {
  // drawn with (dh, ds) one frame ago; the page now holds other values (the lag a drag makes)
  const ml::PickerGeo g = Geo(ox, oy, k, dh, ds, (dh + 77) & 255, (ds + 140) & 255);
  CHECK(g.ok, "%s: geometry refused", name);
  for (int h : {0, 1, 64, 127, 128, 200, 254, 255})
    for (int s : {0, 1, 100, 128, 254, 255}) {
      float ux = 0, uy = 0;
      Point(ox, oy, k, h, s, ux, uy);
      int32_t gh = -1, gs = -1;
      const bool in = ml::PickerValuesAt(g, ux, uy, false, gh, gs);
      CHECK(in && gh == h && gs == s, "%s: point of (%d,%d) at (%.2f,%.2f) gave %d (%d,%d)", name, h, s, ux, uy, int(in), gh, gs);
    }
  // just past the travel, inside the margin: the edge values; past the margin: not the picker's (a click there is not taken)
  float ux = 0, uy = 0;
  Point(ox, oy, k, 0, 255, ux, uy);
  int32_t gh = -1, gs = -1;
  CHECK(ml::PickerValuesAt(g, ux - 1.5f * k * 2, uy + 1.5f * k * 2, false, gh, gs) && gh == 0 && gs == 255,
        "%s: inside the margin gave (%d,%d)", name, gh, gs);
  CHECK(!ml::PickerValuesAt(g, ux - 6.0f * k * 2, uy, false, gh, gs), "%s: a click past the margin was taken", name);
  // a drag keeps the edge value past it
  CHECK(ml::PickerValuesAt(g, ux - 100.0f, uy + 100.0f, true, gh, gs) && gh == 0 && gs == 255, "%s: drag past the edge gave (%d,%d)",
        name, gh, gs);
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--plant") == 0) g_plant = argv[i + 1];

  Case("scale 1", 300.0f, 160.0f, 1.0f, 128, 128);
  Case("scale 0.5", 420.0f, 90.0f, 0.5f, 30, 220);
  Case("scale 1.25 corner", 200.0f, 250.0f, 1.25f, 255, 0);

  // a degenerate draw is refused
  CHECK(!ml::PickerGeoFrom(10, 10, 10, 20, 16, 16, 0, 0).ok, "an empty box was taken");
  int32_t h = 0, s = 0;
  CHECK(!ml::PickerValuesAt(ml::PickerGeo{}, 100, 100, true, h, s), "no geometry gave values");

  // the wheel: + = down (towards the player) = darker, 8 a notch, held to 0..255
  const auto wheel = [](int32_t v, int d) { return Plant("wheel_up") ? ml::PickerValueAfterWheel(v, -d) : ml::PickerValueAfterWheel(v, d); };
  CHECK(wheel(100, 1) == 92, "one notch down from 100 gave %d", wheel(100, 1));
  CHECK(wheel(100, -2) == 116, "two notches up from 100 gave %d", wheel(100, -2));
  CHECK(wheel(250, -1) == 255 && wheel(5, 3) == 0, "the wheel is not held to 0..255 (%d, %d)", wheel(250, -1), wheel(5, 3));

  if (g_fail) {
    std::printf("mouse_logo_pick_unit: %d FAILED%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ", g_plant.empty() ? "" : (g_plant + ")").c_str());
    return 1;
  }
  std::printf("mouse_logo_pick_unit: all pass%s\n", g_plant.empty() ? "" : " (plant NOT seen)");
  return 0;
}
