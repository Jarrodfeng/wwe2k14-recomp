// S111 COLOURSQ: unit for src/mouse_colour_field.h (the colour picker's 2-D field: pointer -> axis values, the square's
// box, and the pick state machine). Pure: no game, no SDK.
//   mouse_colour_field_unit                 run every case (exit 0 = all pass)
//   mouse_colour_field_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//     scaled_offset        the offset multiplied by a parent scale of 2 (the draw adds it unscaled: src\mouse_layout.h)
//     no_revert            a right click while picking does not revert
//     move_first           a move before the first click sets the axes
//     axes_before_open     the first click sets the axes before the open has landed (the backup would hold the new colour)
//     open_when_open       a click with the field already open (the pad's A) presses A again (that A commits)
//     revert_while_opening a right click while the open is in flight presses B (it replaces the open and leaves the page)
//     stuck_opening        an open that never lands keeps the picker waiting
//     drawn_no_offset      the origin from the drawn circle keeps the offset it was drawn with (the box centre taken as the origin)
//     cache_ignored        a frame with the circle hidden forgets the origin drawn earlier on the page (the layout walk wins)
//     cache_any_page       an origin kept from one page is used on another
//     cache_any_element    an origin kept for one cursor element (layout, index) is used for another at the same page address
//     other_refused        a click on the square while a strip / the palette is open is refused (S111 FIXCOLOUR2: the old rule)
//     palette_cell_taken   a click on an open palette's cell inside the square's box is the square's (it would close the palette)
//     commit_os            a commit carries no source (S114 SCRIPTSTAND review: the glue arms its A on the game thread, where it
//                          would take the last arm's source: a script's click on an already-open field, its first mouse action
//                          after an OS arm, was dropped by the press sink's stand-down)
// The numbers are the game's: the colour classes' geometry (step 0.5294118 x, 0.24705882 y, base 0; bounds 0..255 both
// axes, set by the colour page base; the circle placed at v * step + base by slot 44 on every colour class).
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/mouse_colour_field.h"

namespace cf = wwe2k14::mouse_colour_field;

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

// The pointer the game's own draw would put the circle under for value v (the twin scales the offset by 2).
static float ScreenOf(const cf::Axis& a, int32_t v, float origin) {
  const float off = cf::Offset(a, v) * (g_plant == "scaled_offset" ? 2.0f : 1.0f);
  return (origin + off) * cf::kLayoutToScreen;
}

static cf::Axis FieldX() { return cf::Axis{0.5294118f, 0.0f, 0, 255}; }
static cf::Axis FieldY() { return cf::Axis{0.24705882f, 0.0f, 0, 255}; }

// The planted twins wrap the production calls the way a wrong build would.
static cf::Act Move(cf::Picker& p, bool in, int32_t vx, int32_t vy) {
  const bool idle = !p.Picking();
  cf::Act a = p.OnMove(in, vx, vy);
  if (g_plant == "move_first" && idle && in) a.setAxes = true, a.vx = vx, a.vy = vy;
  return a;
}
static cf::Act Left(cf::Picker& p, bool in, int32_t vx, int32_t vy, bool scripted = false) {
  if (g_plant == "other_refused" && !p.Picking() && p.field == cf::Field::kOther) return cf::Act{};
  cf::Act a = p.OnLeftClick(in, vx, vy, scripted);
  if (g_plant == "commit_os") a.scripted = false;
  if (g_plant == "axes_before_open" && a.open) a.setAxes = true, a.vx = vx, a.vy = vy;
  if (g_plant == "open_when_open" && a.eat && a.setAxes && !a.commit && p.field == cf::Field::kOpen) a.open = true;
  return a;
}
static bool Has(bool in, cf::Field f, bool cell) {
  if (g_plant == "palette_cell_taken") return in;  // the landed rule: the square's box wins over the palette's cells
  return cf::SquareHas(in, f, cell);
}
static cf::Act Right(cf::Picker& p) {
  cf::Act a = p.OnRightClick();
  if (g_plant == "no_revert") a.revert = false;
  if (g_plant == "revert_while_opening" && a.cancel) a.revert = true, a.cancel = false;
  return a;
}
static cf::Act Sync(cf::Picker& p, uint32_t page, cf::Field f, bool armed, uint64_t frame) {
  const cf::Picker::State before = p.state;
  cf::Act a = p.Sync(page, f, armed, frame);
  if (g_plant == "commit_os") a.scripted = false;
  if (g_plant == "stuck_opening" && before == cf::Picker::State::kOpening && p.state == cf::Picker::State::kIdle &&
      f != cf::Field::kOpen)
    p.state = cf::Picker::State::kOpening;
  return a;
}

static bool Origin(float x0, float y0, float x1, float y1, float offx, float offy, float& ox, float& oy) {
  if (g_plant == "drawn_no_offset") offx = 0, offy = 0;
  return cf::OriginFromDrawn(x0, y0, x1, y1, offx, offy, ox, oy);
}
constexpr uint32_t kLayout = 0x48000000;
constexpr int32_t kCircle = 420;
static cf::OriginFrom Pick(cf::OriginCache& c, uint32_t p, bool drawn, float dx, float dy, bool walked, float lx, float ly,
                           float& ox, float& oy, uint32_t layout = kLayout, int32_t element = kCircle) {
  if (g_plant == "cache_ignored" && !drawn) c.set = false;
  if (g_plant == "cache_any_page") c.page = p;
  if (g_plant == "cache_any_element") c.layout = layout, c.element = element;
  return c.Pick(p, layout, element, drawn, dx, dy, walked, lx, ly, ox, oy);
}

constexpr uint32_t kPage = 0x40001000;

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];
  const float ox = 300.0f, oy = 120.0f;

  // The square spans 0..255 * step from the origin (every colour class: slot 44 places at v * step + base).
  {
    const cf::Axis ax = FieldX(), ay = FieldY();
    const cf::Box b = cf::FieldBox(ax, ay, ox, oy);
    CHECK(b.set, "box not set");
    CHECK(std::fabs(b.x0 - 600.0f) < 0.01f && std::fabs(b.x1 - 2 * (300.0f + 255 * 0.5294118f)) < 0.01f, "box x %f..%f",
          b.x0, b.x1);
    CHECK(std::fabs(b.y0 - 240.0f) < 0.01f && std::fabs(b.y1 - 2 * (120.0f + 255 * 0.24705882f)) < 0.01f, "box y %f..%f",
          b.y0, b.y1);
    for (int32_t v : {0, 1, 17, 128, 200, 254, 255}) {
      int32_t vx = -1, vy = -1;
      const bool in = cf::ValuesAt(ax, ay, ox, oy, ScreenOf(ax, v, ox), ScreenOf(ay, 255 - v, oy), vx, vy);
      CHECK(in && vx == v && vy == 255 - v, "round trip v=%d -> in=%d vx=%d vy=%d", v, in, vx, vy);
    }
    int32_t vx = 0, vy = 0;
    CHECK(!cf::ValuesAt(ax, ay, ox, oy, b.x0 - 1, b.y0 + 1, vx, vy), "left of the square is outside");
    CHECK(!cf::ValuesAt(ax, ay, ox, oy, b.x0 + 1, b.y1 + 1, vx, vy), "below the square is outside");
  }
  // Degenerate geometry: no value, no box.
  {
    cf::Axis z = FieldX();
    z.step = 0;
    bool ok = true;
    cf::ValueAt(z, 10.0f, ok);
    CHECK(!ok, "zero step gives a value");
    CHECK(!cf::FieldBox(z, FieldY(), ox, oy).set, "zero step gives a box");
  }
  // The origin from the drawn circle (S111 FIXCOLOUR): the game drew the circle at values (60, 200), so its box (screen) is
  // centred on (origin + offset) x 2; the origin is that centre in layout units minus the offset it was drawn with, and the
  // pointer then maps back to the values the game would draw under it.
  {
    const cf::Axis ax = FieldX(), ay = FieldY();
    const float offx = cf::Offset(ax, 60), offy = cf::Offset(ay, 200);
    const float cx = (ox + offx) * cf::kLayoutToScreen, cy = (oy + offy) * cf::kLayoutToScreen;
    float gx = 0, gy = 0;
    const bool got = Origin(cx - 9, cy - 7, cx + 9, cy + 7, offx, offy, gx, gy);
    CHECK(got && std::fabs(gx - ox) < 0.01f && std::fabs(gy - oy) < 0.01f, "origin from the drawn circle: got=%d (%f, %f)", got,
          gx, gy);
    int32_t vx = -1, vy = -1;
    const bool in = cf::ValuesAt(ax, ay, gx, gy, ScreenOf(ax, 17, ox), ScreenOf(ay, 230, oy), vx, vy);
    CHECK(in && vx == 17 && vy == 230, "values from the drawn origin: in=%d vx=%d vy=%d", in, vx, vy);
    float zx = 0, zy = 0;
    CHECK(!cf::OriginFromDrawn(cx, cy - 7, cx, cy + 7, offx, offy, zx, zy), "an empty drawn box gave an origin");
  }
  // The kept origin: a frame that drew the circle wins and is kept; a frame with the circle hidden uses the kept one of the
  // same page (never the layout walk's); another page starts empty (the walk, then nothing).
  {
    cf::OriginCache c;
    float gx = 0, gy = 0;
    cf::OriginFrom f = Pick(c, kPage, true, 300.0f, 120.0f, true, 1.0f, 2.0f, gx, gy);
    CHECK(f == cf::OriginFrom::kDrawn && gx == 300.0f && gy == 120.0f, "drawn frame: from=%d (%f, %f)", int(f), gx, gy);
    f = Pick(c, kPage, false, 0, 0, true, 1.0f, 2.0f, gx, gy);
    CHECK(f == cf::OriginFrom::kCached && gx == 300.0f && gy == 120.0f, "hidden frame: from=%d (%f, %f)", int(f), gx, gy);
    f = Pick(c, kPage + 0x100, false, 0, 0, true, 1.0f, 2.0f, gx, gy);
    CHECK(f == cf::OriginFrom::kLayout && gx == 1.0f && gy == 2.0f, "another page: from=%d (%f, %f)", int(f), gx, gy);
    f = Pick(c, kPage + 0x200, false, 0, 0, false, 0, 0, gx, gy);
    CHECK(f == cf::OriginFrom::kNone, "a page with nothing: from=%d", int(f));
    // A page object at the same address with another cursor element (another page kind: 298 for 420) or another layout
    // starts empty too: the origin belongs to the element drawn, not to the address.
    f = Pick(c, kPage, true, 300.0f, 120.0f, true, 1.0f, 2.0f, gx, gy);
    f = Pick(c, kPage, false, 0, 0, false, 0, 0, gx, gy, kLayout, 298);
    CHECK(f == cf::OriginFrom::kNone, "same address, another element: from=%d (%f, %f)", int(f), gx, gy);
    f = Pick(c, kPage, true, 300.0f, 120.0f, true, 1.0f, 2.0f, gx, gy);
    f = Pick(c, kPage, false, 0, 0, true, 1.0f, 2.0f, gx, gy, kLayout + 0x1000, kCircle);
    CHECK(f == cf::OriginFrom::kLayout && gx == 1.0f, "same address, another layout: from=%d (%f, %f)", int(f), gx, gy);
  }
  // Clamp to the page's bounds.
  {
    bool ok = false;
    CHECK(cf::ValueAt(FieldX(), 1000.0f, ok) == 255 && ok, "clamp high");
    CHECK(cf::ValueAt(FieldX(), -50.0f, ok) == 0 && ok, "clamp low");
  }

  // Step 2 first half: a move before the first click does nothing (the circle stays where it was).
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    cf::Act a = Move(p, true, 10, 20);
    CHECK(!a.Any() && !p.Picking(), "move before the first click acted");
  }
  // Step 1: a left click on the square arms the open and sets NO axes yet; the click is ours. A click off the square, or
  // while the palette / a strip holds the page, is not ours.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    cf::Act off = Left(p, false, 0, 0);
    CHECK(!off.Any() && !off.eat && !p.Picking(), "click off the square started picking");
    cf::Act a = Left(p, true, 40, 50);
    CHECK(p.Picking() && a.open && !a.setAxes && a.eat && !a.commit && !a.revert,
          "first click: picking=%d open=%d set=%d (the axes must wait for the open)", p.Picking(), a.open, a.setAxes);
    // S111 FIXCOLOUR2: a strip / the palette open (SAMPLE COLORS after its A) is no refusal: the click opens (the open step's
    // one B closes the strip first), and off the square it is still not ours.
    cf::Picker q;
    Sync(q, kPage, cf::Field::kOther, false, 10);
    cf::Act o = Left(q, true, 40, 50);
    CHECK(o.open && o.eat && !o.setAxes && !o.commit && q.state == cf::Picker::State::kOpening,
          "click on the square with a strip open: open=%d eat=%d (refused)", o.open, o.eat);
    cf::Picker r;
    Sync(r, kPage, cf::Field::kOther, false, 10);
    cf::Act ro = Left(r, false, 0, 0);
    CHECK(!ro.Any() && !ro.eat && !r.Picking(), "click off the square with a strip open was taken");
    // the open in flight: the strip still reads kOther while the step is armed (no drop), then closed, then the field opens
    cf::Act w0 = Sync(q, kPage, cf::Field::kOther, true, 11);
    CHECK(!w0.Any() && q.Picking(), "open in flight behind the strip's B was dropped");
    Sync(q, kPage, cf::Field::kClosed, true, 12);
    cf::Act w1 = Sync(q, kPage, cf::Field::kOpen, false, 13);
    CHECK(w1.setAxes && w1.vx == 40 && w1.vy == 50 && q.state == cf::Picker::State::kPicking, "strip closed, field open: set=%d",
          w1.setAxes);
    // S111 FIXCOLOUR2 review: with the palette open, a point inside the square's box on one of the palette's cells is the
    // palette's (mouse_editor OnPage picks that cell); the rest of the box is the square's.
    CHECK(!Has(true, cf::Field::kOther, true), "a palette cell inside the square's box was taken by the square");
    CHECK(Has(true, cf::Field::kOther, false) && !Has(false, cf::Field::kOther, false) && Has(true, cf::Field::kClosed, false),
          "the square's box with no palette cell under the point: not taken");
  }
  // The open lands a tick or more late: moves in flight only remember the point; the first Sync that reads the mode open
  // sets the axes to the latest point.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    cf::Act s0 = Sync(p, kPage, cf::Field::kClosed, true, 11);
    CHECK(!s0.Any() && p.Picking(), "open in flight: acted or dropped");
    cf::Act m = Move(p, true, 60, 70);
    CHECK(!m.Any(), "move while the open is in flight set the axes");
    cf::Act s1 = Sync(p, kPage, cf::Field::kOpen, false, 12);
    CHECK(s1.setAxes && s1.vx == 60 && s1.vy == 70 && !s1.commit && p.state == cf::Picker::State::kPicking,
          "open seen: set=%d vx=%d vy=%d", s1.setAxes, s1.vx, s1.vy);
  }
  // The field already open by the pad's A: a click joins the pick with no A (an A would commit).
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kOpen, false, 10);
    cf::Act a = Left(p, true, 40, 50);
    CHECK(a.setAxes && a.vx == 40 && !a.open && !a.commit && a.eat && p.state == cf::Picker::State::kPicking,
          "click with the field open: open=%d set=%d", a.open, a.setAxes);
  }
  // Step 2: while picking, a move inside previews (sets the axes, no A / B); a move outside leaves the circle.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    Sync(p, kPage, cf::Field::kOpen, false, 11);
    cf::Act a = Move(p, true, 60, 70);
    CHECK(a.setAxes && a.vx == 60 && a.vy == 70 && !a.open && !a.commit && !a.revert, "move while picking did not preview");
    cf::Act o = Move(p, false, 0, 0);
    CHECK(!o.Any() && p.Picking(), "move outside the square acted");
  }
  // Step 3: the second left click locks: axes under the pointer (when inside), then the game's A; picking ends.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    Sync(p, kPage, cf::Field::kOpen, false, 11);
    cf::Act a = Left(p, true, 90, 100);
    CHECK(a.setAxes && a.vx == 90 && a.vy == 100 && a.commit && !a.open && !a.revert && a.eat && !p.Picking(),
          "second click did not lock");
    Sync(p, kPage, cf::Field::kClosed, false, 12);
    Left(p, true, 1, 2);
    Sync(p, kPage, cf::Field::kOpen, false, 13);
    cf::Act b = Left(p, false, 0, 0);
    CHECK(b.commit && !b.setAxes && !p.Picking(), "second click off the square: commit without axes");
  }
  // A second click while the open is in flight presses nothing then; the lock follows the open.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    cf::Act c = Left(p, true, 80, 90);
    CHECK(c.eat && !c.Any(), "second click in flight pressed something");
    cf::Act s = Sync(p, kPage, cf::Field::kOpen, false, 11);
    CHECK(s.setAxes && s.vx == 80 && s.vy == 90 && s.commit && !p.Picking(), "lock after the open: set=%d commit=%d",
          s.setAxes, s.commit);
  }
  // Step 4: a right click while picking is the game's B (revert); outside picking it is not ours; while the open is in
  // flight it cancels the open and presses no B.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    cf::Act none = Right(p);
    CHECK(!none.Any() && !none.eat, "right click outside picking acted");
    Left(p, true, 40, 50);
    Sync(p, kPage, cf::Field::kOpen, false, 11);
    cf::Act a = Right(p);
    CHECK(a.revert && !a.commit && !a.setAxes && a.eat && !p.Picking(), "right click did not revert");
    cf::Act m = Move(p, true, 5, 5);
    CHECK(!m.Any(), "move after the revert still previewed");
    cf::Picker q;
    Sync(q, kPage, cf::Field::kClosed, false, 10);
    Left(q, true, 40, 50);
    cf::Act r = Right(q);
    CHECK(r.cancel && !r.revert && r.eat && !q.Picking(), "right click in flight: cancel=%d revert=%d", r.cancel, r.revert);
  }
  // Sync: the pad's A / B closing the mode ends the pick; so does another page at the address.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    Sync(p, kPage, cf::Field::kOpen, false, 11);
    Sync(p, kPage, cf::Field::kClosed, false, 12);
    CHECK(!p.Picking(), "pad B / A did not end the pick");
    Sync(p, kPage, cf::Field::kOpen, false, 13);
    Left(p, true, 40, 50);
    Sync(p, kPage + 0x100, cf::Field::kOpen, false, 14);
    CHECK(!p.Picking(), "another page did not end the pick");
  }
  // An open that never lands (replaced, expired, or no kind-2 row): back to Idle, and a move then does nothing.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kClosed, false, 10);
    Left(p, true, 40, 50);
    Sync(p, kPage, cf::Field::kClosed, true, 11);
    Sync(p, kPage, cf::Field::kClosed, true, 12);
    Sync(p, kPage, cf::Field::kClosed, false, 13);
    CHECK(p.Picking(), "dropped the open one frame after it was armed");
    Sync(p, kPage, cf::Field::kClosed, false, 14);
    CHECK(!p.Picking(), "an open that never landed kept the picker waiting");
    cf::Act m = Move(p, true, 5, 5);
    CHECK(!m.Any(), "move after a lost open acted");
  }

  // S114 SCRIPTSTAND review: a commit carries the source of the click that asked it (the glue arms the A with it on the game thread,
  // mouse_press::Arm's sourced form): a script's click on a field already open, then its locking click; the OS's the same way; a lock
  // asked while the open is in flight carries the lock click's source, whoever armed the open.
  {
    cf::Picker p;
    Sync(p, kPage, cf::Field::kOpen, false, 10);
    Left(p, true, 40, 50, true);
    cf::Act a = Left(p, true, 90, 100, true);
    CHECK(a.commit && a.scripted, "a script's lock on an open field: commit=%d scripted=%d", a.commit, a.scripted);
    cf::Picker q;
    Sync(q, kPage, cf::Field::kOpen, false, 10);
    Left(q, true, 40, 50, false);
    cf::Act b = Left(q, true, 90, 100, false);
    CHECK(b.commit && !b.scripted, "the OS's lock: commit=%d scripted=%d", b.commit, b.scripted);
    cf::Picker r;
    Sync(r, kPage, cf::Field::kClosed, false, 10);
    Left(r, true, 40, 50, false);
    Left(r, true, 80, 90, true);
    cf::Act s = Sync(r, kPage, cf::Field::kOpen, false, 11);
    CHECK(s.commit && s.scripted, "a script's lock while the open is in flight: commit=%d scripted=%d", s.commit, s.scripted);
  }

  std::printf("mouse_colour_field_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;
}
