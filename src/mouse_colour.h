// wwe2k14 - S111 WIRE: the colour square's glue (the pick state machine is src\mouse_colour_field.h, the calls' order
// src\mouse_colour_calls.h; docs\research\s111\COLORCURSOR.md "Review"). The colour page P is the Threads colour page
// (mouse_editor ThreadsPage) or the CAS colour panel (mouse_colour_calls CasColourPage: the inner panel of the container at the
// editor host's overlay A [H+952], vtable 0x821C0E20 / 0x821C20A0; not the host's page [H+948]): both are colour classes.
//   UI thread: OnMove / OnLeftClick / OnRightClick feed the one Picker (under a lock) and carry out its Act:
//     open   = mouse_press::Arm(P+28, OpenStep): UP / DOWN to the kind-2 row, then the game's A (it takes the colour backup);
//     cancel = drop that step when it is still the armed action;
//     revert = the game's B into P+28 (a mixin press), dropping any axes still waiting;
//     setAxes / commit = a request the game thread carries out at its next fill of P+28 (it needs the guest context).
//   Game thread, at the fill of P+28 (mouse_creation::OnFill -> OnFillGame): Sync (the page's mode, whether the open is still the
//     armed action), then the request: slot 46 axis 0, slot 46 axis 1, slot 44 (+ page+1484 = 1 on CAS), and for a commit the
//     game's A as a mixin press one fill LATER (the CAS update consumes +1484 before the A lands; the same on Threads), armed with the
//     source of the click that asked the commit (Req::scripted; S114 SCRIPTSTAND: the press sink's script stand-down reads it).
// Any press in the fill's tick wins: the press word is not 0 (the player's, or the mouse's own A / B of this fill): the request
// is dropped. A request made for another colour page, or while no colour page is up, is dropped too.
// The origin of the circle's travel (S111 FIXCOLOUR): [page+1284] is an element INDEX of the layout [page+656] (the colour page's
// layout setup sub_833D1F28 stores 420 / 298 / 539 / 661 by the page kind; slot 44 sub_833D4150 hands it to the element getter
// sub_823BF6B8), never an element address. The origin is the box the game DREW for it (src\ui_box_recorder.h: the centre minus the
// runtime offset it was drawn with), else the last drawn one of this page (the row highlight sub_833D3C40 hides the circle while its
// row is not the selected one), else the layout walk's place (LayoutOrigin: the circle's box centre at offset 0, any anchor) [L].
// The kept origin is taken when a click or a pick's move asks for it (GeoOf runs on those only). The offsets 1336..1348 / 1504..1516 are
// the probe's (COLORCURSOR), the CAS classes share them (their +960 / +1484 words are read as the probe states).
#pragma once

#include <rex/hook.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>

#include <atomic>
#include <cstdint>
#include <mutex>

#include "guest_frame.h"  // S115 GUESTFRAME: the frame clock, the per-frame counters, NoteScene (were frame_stats.h)
#include "run_log.h"      // S115 GUESTFRAME: CurrentLogNumber, RunCaptureDir (likewise)
#include "input_script.h"
#include "mouse_colour_calls.h"
#include "mouse_colour_field.h"
#include "mouse_editor.h"
#include "mouse_hit.h"
#include "mouse_layout.h"
#include "mouse_press.h"
#include "ui_box_recorder_core.h"  // ui_box::G / Find / Drawn (the recorder's hooks, src\ui_box_recorder.h, come after this file)

REXCVAR_DECLARE(bool, wwe2k14_mouse_menus_log);

namespace wwe2k14::mouse_colour {

namespace cf = mouse_colour_field;
namespace cc = mouse_colour_calls;
namespace me = mouse_editor;

static_assert(cc::kUp == mouse_press::kUp && cc::kDown == mouse_press::kDown && cc::kAccept == mouse_press::kAccept &&
              cc::kBack == mouse_press::kBack && cc::kPressWord == mouse_press::kPressWord);
static_assert(cc::kModeField == me::kModeField && cc::kModePreset == me::kModePreset && cc::kModePalette == me::kModePalette &&
              cc::kModeThird == me::kModeThird);

constexpr uint32_t kPageLayout = 656, kPageRecord = 448, kCursorElement = 1284;
constexpr uint32_t kMaxX = 1336, kMaxY = 1340, kMinX = 1344, kMinY = 1348, kStepX = 1504, kStepY = 1508, kBaseX = 1512, kBaseY = 1516;

// The guest part of the calls (the glue's Env for cc::SetAxes).
inline void CallAddr(PPCContext& ctx, uint8_t* base, uint32_t addr, uint32_t a0, uint32_t a1, uint32_t a2) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = a0, ctx.r4.u64 = a1, ctx.r5.u64 = a2;
  ctx.lr = 0;
  REX_CALL_INDIRECT_FUNC(addr);
  ctx = saved;
}
struct GameEnv {
  PPCContext& ctx;
  uint8_t* base;
  uint32_t Rd(uint32_t a) const { return mouse_hit::Word(a); }
  void Wr(uint32_t a, uint32_t v) const {
    rex::memory::store_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a), v);
  }
  void Call(uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) const { CallAddr(ctx, base, fn, a0, a1, a2); }
};

inline uint32_t Rd(uint32_t a) { return mouse_hit::Word(a); }

// The colour page that has the screen: the Threads colour page, else the CAS colour panel of the editor host [seq+76].
inline uint32_t ColourPage() {
  if (const uint32_t t = me::ThreadsPage(); t && me::IsColourClass(Rd(t))) return t;
  const uint32_t mgr = Rd(0x839400F8), seq = mgr ? Rd(mgr) : 0, h = seq ? Rd(seq + 76) : 0;
  return cc::CasColourPage(Rd, h);
}

struct Geo {
  cf::Axis ax, ay;
  float ox = 0, oy = 0;
  cf::OriginFrom from = cf::OriginFrom::kNone;
  bool ok = false;
};

// The origin from the box the game drew for element `idx` of layout X in the newest complete frame (the box keeps the runtime
// offset it was drawn with).
inline bool DrawnOrigin(uint32_t X, int32_t idx, float& ox, float& oy) {
  ui_box::Drawn d;
  if (idx < 0 || !ui_box::Find(ui_box::G(), g_guest_frame.load(std::memory_order_acquire), X, idx, 0, d)) return false;
  return cf::OriginFromDrawn(d.box.x0, d.box.y0, d.box.x1, d.box.y1, d.offx, d.offy, ox, oy);
}

// The layout walk (the last resort, [L] as src\mouse_layout.h's model of the draw is): the place of element e under record node
// `node`, searched depth first through the groups whose item's children lie in the layout's element array.
constexpr int kMaxWalkDepth = 8;
inline bool InElements(uint32_t X, uint32_t a) {
  const uint32_t arr = Rd(X + mouse_layout::kLayElems), n = Rd(X + mouse_layout::kLayElemCount);
  return arr && a >= arr && a < arr + mouse_layout::kElemStride * n && (a - arr) % mouse_layout::kElemStride == 0;
}
inline mouse_layout::Place PlaceIn(uint32_t X, const mouse_layout::Place& c, uint32_t node, uint32_t e, int depth) {
  namespace ml = mouse_layout;
  const uint32_t kids = Rd(node + ml::kNodeChildren);
  const int32_t n = int32_t(Rd(node + ml::kNodeChildCount));
  if (!c.ok || depth > kMaxWalkDepth || n <= 0 || !InElements(X, kids)) return ml::Place{};
  if (e >= kids && e < kids + ml::kElemStride * uint32_t(n)) return c;
  for (int32_t j = 0; j < n && j < ml::kMaxChildren; ++j) {
    const uint32_t g = kids + ml::kElemStride * uint32_t(j), item = Rd(g + ml::kElItem);
    if (!item || !InElements(X, Rd(item + ml::kNodeChildren))) continue;
    const ml::Place p = PlaceIn(X, ml::EnterGroup(c, g), item, e, depth + 1);
    if (p.ok) return p;
  }
  return ml::Place{};
}
// The walk's origin: the circle's box centre at offset 0 (mouse_layout LeafOrigin), whatever its anchor (the editor layout's
// circle is anchor 0: MnLayHD p22/7000 element 420).
inline bool LayoutOrigin(uint32_t X, uint32_t P, uint32_t e, float& ox, float& oy) {
  namespace ml = mouse_layout;
  const uint32_t rec = ml::Record(X, int32_t(Rd(P + kPageRecord)));
  if (!rec || !e) return false;
  return ml::LeafOrigin(PlaceIn(X, ml::EnterNode(ml::Root(), rec), rec, e, 0), e, ox, oy);
}

// The page's field geometry: the origin (drawn, kept, walked: `cache` is the per-page one, held under Sh().mu) and both axes.
inline Geo GeoOf(uint32_t P, cf::OriginCache& cache) {
  Geo g;
  const uint32_t X = Rd(P + kPageLayout);
  if (!X) return g;
  const int32_t idx = int32_t(Rd(P + kCursorElement));  // an element INDEX (sub_833D4150 hands it to sub_823BF6B8)
  float dx = 0, dy = 0, lx = 0, ly = 0;
  const bool drawn = DrawnOrigin(X, idx, dx, dy);
  const bool walked = !drawn && LayoutOrigin(X, P, mouse_layout::Element(X, idx), lx, ly);
  g.from = cache.Pick(P, X, idx, drawn, dx, dy, walked, lx, ly, g.ox, g.oy);
  if (g.from == cf::OriginFrom::kNone) return g;
  g.ax = cf::Axis{mouse_layout::Float(P + kStepX), mouse_layout::Float(P + kBaseX), int32_t(Rd(P + kMinX)), int32_t(Rd(P + kMaxX))};
  g.ay = cf::Axis{mouse_layout::Float(P + kStepY), mouse_layout::Float(P + kBaseY), int32_t(Rd(P + kMinY)), int32_t(Rd(P + kMaxY))};
  g.ok = true;
  return g;
}

// A request for the game thread (setAxes and / or commit), made under the lock.
struct Req {
  bool pending = false, setAxes = false, commit = false;
  bool scripted = false;  // the commit's click was a script's (cf::Act::scripted): its A is armed with that source
  uint32_t page = 0;
  int32_t vx = 0, vy = 0;
  uint64_t stamp = 0;
};
struct Shared {
  std::mutex mu;
  cf::Picker picker;
  cf::OriginCache origin;  // the circle's origin, kept per page (GeoOf)
  Req req;
  std::atomic<int> moves{0};  // the open step's UP / DOWN presses (the game thread's step counts, Carry zeroes them)
};
inline Shared& Sh() {
  static Shared s;
  return s;
}

inline uint32_t OpenStep(uint32_t mixin, bool& done) {
  int moves = Sh().moves.load();
  const uint32_t bits = cc::OpenBits(Rd, mixin, moves, done);
  Sh().moves.store(moves);
  return bits;
}
inline uint32_t AStep(uint32_t mixin, bool& done) { return cc::OnePress(Rd, mixin, cc::kAccept, done); }
inline uint32_t BStep(uint32_t mixin, bool& done) { return cc::OnePress(Rd, mixin, cc::kBack, done); }

inline cf::Field FieldOf(uint32_t P) {
  switch (me::OpenMode(Rd, P)) {
    case me::Open::kNone: return cf::Field::kClosed;
    case me::Open::kField: return cf::Field::kOpen;
    default: return cf::Field::kOther;
  }
}
inline bool OpenIsArmed(uint32_t P) {
  return mouse_press::Live(P + cc::kPageMixin) && mouse_press::P().step.load() == &OpenStep;
}

// Carry out `a` (the lock is held). The calls that need the game's context are queued for the next fill.
inline void Carry(uint32_t P, const cf::Act& a) {
  Shared& s = Sh();
  if (a.cancel && OpenIsArmed(P)) mouse_press::Cancel();
  if (a.open) {
    s.moves = 0;
    mouse_press::Arm(P + cc::kPageMixin, &OpenStep);
  }
  if (a.revert) {
    s.req = Req{};  // axes still waiting would land after the B
    mouse_press::Arm(P + cc::kPageMixin, &BStep);
  }
  if (a.setAxes || a.commit) {
    Req& r = s.req;
    if (!r.pending || r.page != P) r = Req{};
    r.pending = true, r.page = P;
    if (a.setAxes) r.setAxes = true, r.vx = a.vx, r.vy = a.vy;
    if (a.commit) r.commit = true, r.scripted = a.scripted;
    r.stamp = g_guest_frame.load(std::memory_order_relaxed);
  }
}

// The pointer's values on the square of page P, false when outside it (or no origin is known: g.ok false); g = the geometry
// used. The caller holds Sh().mu and says why it refused (OnMove once a page, OnLeftClick every click).
inline bool ValuesAt(uint32_t P, float ux, float uy, int32_t& vx, int32_t& vy, Geo& g) {
  g = GeoOf(P, Sh().origin);
  return g.ok && cf::ValuesAt(g.ax, g.ay, g.ox, g.oy, ux, uy, vx, vy);
}
// The open palette's cell under the point (mouse_editor OnPage's own test), -1 when the palette is not open or no cell is there.
inline int PaletteCell(uint32_t P, float ux, float uy) {
  return me::OpenMode(Rd, P) == me::Open::kPalette && Rd(P + me::kChildPtr) ? me::PaletteCellAt(P, ux, uy) : -1;
}
// One line behind --wwe2k14_mouse_menus_log for EVERY click on a colour page that the square does not take (S111 FIXCOLOUR2: a
// refusal with no line hid the cause). `cell`: the open palette's cell under the point (PaletteCell), -1 for none.
inline void LogRefused(uint32_t P, float ux, float uy, const Geo& g, int cell) {
  if (!REXCVAR_GET(wwe2k14_mouse_menus_log)) return;
  if (cell >= 0) {
    REXLOG_INFO("[wwe2k14][mouse] colour page {:08X}: click at ({:.0f}, {:.0f}) refused: on the open palette's cell {} (the palette's)",
                P, ux, uy, cell);
    return;
  }
  if (!g.ok) {
    REXLOG_INFO(
        "[wwe2k14][mouse] colour page {:08X}: click at ({:.0f}, {:.0f}) refused: no origin for the circle (element {} not drawn on "
        "this page yet, the layout walk found no centred place)",
        P, ux, uy, int32_t(Rd(P + kCursorElement)));
    return;
  }
  const cf::Box b = cf::FieldBox(g.ax, g.ay, g.ox, g.oy);
  REXLOG_INFO("[wwe2k14][mouse] colour page {:08X}: click at ({:.0f}, {:.0f}) refused: off the square ({:.0f}, {:.0f})-({:.0f}, "
              "{:.0f}), origin ({:.1f}, {:.1f}) from the {}",
              P, ux, uy, b.x0, b.y0, b.x1, b.y1, g.ox, g.oy, cf::OriginName(g.from));
}

// UI thread. The Picker's page / mode first (a page change or a closed mode drops it), then the event.
inline bool OnMove(float ux, float uy) {
  Shared& s = Sh();
  const uint32_t P = ColourPage();
  std::lock_guard<std::mutex> lock(s.mu);
  if (!P) {
    s.picker = cf::Picker{};
    s.req = Req{};
    return false;
  }
  Carry(P, s.picker.Sync(P, FieldOf(P), OpenIsArmed(P), g_guest_frame.load(std::memory_order_relaxed)));
  if (!s.picker.Picking()) return false;
  int32_t vx = 0, vy = 0;
  Geo g;
  const bool in = ValuesAt(P, ux, uy, vx, vy, g);
  if (!g.ok) {
    static uint32_t said = 0;
    if (said != P) {
      said = P;
      REXLOG_INFO("[wwe2k14][mouse] colour page {:08X}: picking, but no origin for the circle (element {}): moves set nothing", P,
                  int32_t(Rd(P + kCursorElement)));
    }
  }
  Carry(P, s.picker.OnMove(in, vx, vy));
  return in;
}
// True when the click is the square's (its Act says eat): it goes no further.
inline bool OnLeftClick(float ux, float uy) {
  Shared& s = Sh();
  const uint32_t P = ColourPage();
  std::lock_guard<std::mutex> lock(s.mu);
  if (!P) {
    s.picker = cf::Picker{};
    s.req = Req{};
    return false;
  }
  Carry(P, s.picker.Sync(P, FieldOf(P), OpenIsArmed(P), g_guest_frame.load(std::memory_order_relaxed)));
  int32_t vx = 0, vy = 0;
  Geo g;
  const bool in = ValuesAt(P, ux, uy, vx, vy, g);
  const bool idle = !s.picker.Picking();
  const bool strip = s.picker.field == cf::Field::kOther;  // as Sync read it just above
  const int cell = in && strip ? PaletteCell(P, ux, uy) : -1;
  const cf::Act a = s.picker.OnLeftClick(cf::SquareHas(in, s.picker.field, cell >= 0), vx, vy, mouse_script::Scripted());
  if (idle && s.picker.Picking()) {
    REXLOG_INFO("[wwe2k14][mouse] colour page {:08X}: pick started at ({:.0f}, {:.0f}) = values ({}, {}), {}; origin ({:.1f}, {:.1f}) "
                "from the {}",
                P, ux, uy, vx, vy,
                !a.open ? "the field already open"
                : strip ? "closing the open strip / palette (B), then opening the field"
                        : "opening the field",
                g.ox, g.oy, cf::OriginName(g.from));
  } else if (idle) {
    LogRefused(P, ux, uy, g, cell);  // the Picker refuses an idle click only off the square, on a palette cell, or with no origin
  }
  Carry(P, a);
  return a.eat;
}
// True when the right click is the picker's (it reverts): the generic back is not pressed then.
inline bool OnRightClick() {
  Shared& s = Sh();
  const uint32_t P = ColourPage();
  std::lock_guard<std::mutex> lock(s.mu);
  if (!P) {
    s.picker = cf::Picker{};
    s.req = Req{};
    return false;
  }
  Carry(P, s.picker.Sync(P, FieldOf(P), OpenIsArmed(P), g_guest_frame.load(std::memory_order_relaxed)));
  const cf::Act a = s.picker.OnRightClick();
  Carry(P, a);
  return a.eat;
}

// Game thread, after the game's fill of mixin `m` for pad `pad`: Sync (once a frame), then the request (the editor fill's
// sibling of the slider gate: the page holds the field open, OpenMode == kField).
inline void OnFillGame(uint32_t m, uint32_t pad, PPCContext& ctx, uint8_t* base) {
  if (pad != uint32_t(g_mouse_user.load(std::memory_order_relaxed))) return;
  const uint32_t P = m >= cc::kPageMixin ? m - cc::kPageMixin : 0;
  if (!P || !me::IsColourClass(Rd(P))) return;  // (before the lock: any other mixin's fill costs two reads)
  Shared& s = Sh();
  std::unique_lock<std::mutex> lock(s.mu, std::try_to_lock);
  if (!lock.owns_lock()) return;  // the UI thread holds it (never for long, never blocking here): the next fill
  const uint64_t frame = g_guest_frame.load(std::memory_order_relaxed);
  Carry(P, s.picker.Sync(P, FieldOf(P), OpenIsArmed(P), frame));
  Req& r = s.req;
  if (r.pending && r.page != P) r = Req{};  // made for another colour page: this one has the input now
  if (!r.pending) return;
  const Req q = r;
  r = Req{};
  if (frame > q.stamp + mouse_press::kExpireFrames) return;           // armed long ago: never fires on a later visit
  if (Rd(m + cc::kPressWord)) return;                                  // the player's own press this tick wins
  if (me::OpenMode(Rd, P) != me::Open::kField) return;                 // the mode closed under it: nothing to set or commit
  if (q.setAxes) {
    GameEnv env{ctx, base};
    if (!cc::SetAxes(env, P, q.vx, q.vy)) {  // the page's slot words are no known setter / placer: no guest call, no commit
      static bool said = false;
      if (!said) {
        said = true;
        REXLOG_WARN("[wwe2k14][mouse] colour page {:08X}: slot 46 / 44 not the known functions, nothing set", P);
      }
      return;
    }
  }
  if (q.commit) mouse_press::Arm(m, &AStep, q.scripted);  // the A one fill after the axes, with its click's source (not the last arm's)
}

}  // namespace wwe2k14::mouse_colour
