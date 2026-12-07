// wwe2k14 - Session 101 (renderer arc A1a, docs\renderer\NAMES.md "Draw origin"): every draw record the game writes carries the name of
// the code that submitted it, across the engine's record / replay boundary, so the renderer never has to guess what a draw is.
//
// Recorders (each writes a 32-byte record header and copies it into the thread's command list; none writes the word at +12, and the
// replay handlers read only +16..+28: listings of 0x82BB10C0, 0x82C1B350, 0x82BCBDD8, 0x82BB41E8 read S101; docs\research\s101\A0-1.md):
//   op 15 sub_82BB10C0 indexed draw   (hooked in scene_crowd.h; that hook opens a RecordTag first)
//   op 19 sub_82C1B350 inline vertices (hooked here)
//   op 68 sub_82BCBDD8 render-thread callback: post effects, edit-mode composites (hooked here)
// For the copy only, +12 of the caller's record holds a tag (origin_intern.h): the caller's own word is put back right after, so the only
// memory that changes is the command list's copy, which nothing else reads.
// The model-part draw sub_82BDED40 (r3 model object, r4 part index; db model_part_draw) runs the op-15 recorder inside it: its entry hook
// keeps {object, part, the pass that called it} for the recorder hook on the same thread.
// Replay: hooks on the three record handlers (op 15 sub_82BB41E8, op 19 sub_82C1B2F8, op 68 sub_82BB4540; r3 = the record) set
// t_replay_tag for the handler's run; the reader's draw hooks run inside it on the same thread (S101 review: confirmed).
// Tags are written and read only while the reader records or draws live (origin_intern.h g_on), so players with the old renderer pay
// nothing. --wwe2k14_draw_origin (default true): false = no tags at all (every draw unnamed).
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/context.h>

#include <cstdint>

#include "cost_counters.h"  // S101 lane 83: the passive cost counters (--wwe2k14_cost_counters)
#include "renderer_scene/rows_caster.h"   // S106 G4-2
#include "renderer_scene/rows_quad2d.h"
#include "scene_live/span_timer.h"  // lane 122: records per span
#include <cstring>
#include "guest_read.h"  // S101 lane18: GuestWordReadableFast (ReadUnitsBe)
#include "feed_seen.h"   // S110 FEEDREC
#include "renderer_adapter/origin_intern.h"
#include "renderer_adapter/post_origin.h"  // S101 lane PN: ApplyPostSite (the post effect that queued an op-68 quad)
#include "scene_live/plane_glue.h"  // lane 139: the plane shadow chain's snapshot at the mask part draw (read only)
#include "scene_live/screen_planes_hook.h"  // S103 M: the screens' pass site logs its model's handle table once (diagnosis for the key -> channel binding)
#include "post_origin_hook.h"  // S101 lane PN: hooks on the post queue functions 82C1F420 / 4C0 / 610
#include "scene_live/caster_glue.h"  // lane 202: the caster passes' per-entry record (Caster D3 E0-E2, read only, default off); hooks below
#include "scene_live/sphere_glue.h"  // lane 242: the wrestlers' sphere occluders (H3, read only, rides the caster record's switches); the hook on sub_826DF8E0 below
#include "scene_live/draw_camera_glue.h"   // S103 WC R5: the draw thread camera
#include "scene_live/weapon_rows_glue.h"  // S103 PW-2 (review fix 1): RawEntry, the weapons' per-call rows taken in the raw hook below, BEFORE its Ours test (both builds)
#include "scene_live/guest_model_contrib.h"  // S103 CW-2c: OnModelEntry, called from the raw hook on sub_82C04DF0 below
#include "scene_live/scene_skip_nodes.h"  // S103 H: the scene skips (--wwe2k14_rdr_scene=2): the cvar, the frame clock and the hooks the scene tasks did not have
#include "scene_live/ring_side_hook.h"  // S111 RINGLOD: the skirts' draw notes the ring-side object (the skirt state words the ring recompute reads)
#include "scene_live/quads2d_tap.h"  // S103 I1: the 2D layer's record (--wwe2k14_rdr_2d_record, default off; read only): the scope on the T_Rect / movie leaves, the vertices at the op-19 recorder below
#include "scene_live/own_node_hook.h"  // S102 P4P5: the node switch on the shadow module's (sub_827E9740) and the rim map's (sub_827EA7B8) draw nodes; compiled and reviewed, not run
#include "scene_live/walk_single.h"  // S110 WALKSINGLE: the game's single-worker walk (the setter sub_82BB4128 stores a null range table for the manager) + the caption detectors

REXCVAR_DECLARE(bool, wwe2k14_draw_origin);

namespace wwe2k14::draw_origin {

inline uint32_t Ld32(const uint8_t* base, uint32_t a WWE_FEED_LOC_PARAM) {
  WWE_FEED_NOTE(a, 4);
  const uint8_t* p = base + a;
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
inline void St32(uint8_t* base, uint32_t a, uint32_t v) {
  uint8_t* p = base + a;
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}

struct PartScope {
  uint32_t object = 0, part = 0, pass_site = 0;
  uint32_t widget = 0;  // S101 lane18: Widgets() id of the UI element + screen (2D scopes only)
  bool ui = false;      // S101 lane18: a 2D draw scope (a nested 2D scope keeps the outer one)
  uint32_t text = 0, run = 0;  // S101 U1: inside a text draw (a glyph quad) / the Runs() id of its whole string
};
inline thread_local PartScope t_part;

// Opened at the top of a recorder hook: tags the record for the copy, restores the caller's word when the hook returns.
class RecordTag {
 public:
  RecordTag(PPCContext& ctx, uint8_t* base, uint32_t op) : base_(base) {
    if (!rdr_adapter::origin::g_on.load(std::memory_order_relaxed) || !REXCVAR_GET(wwe2k14_draw_origin)) return;
    const uint32_t rec = ctx.r3.u32;
    if (rec < 0x10000u || rec >= 0xC0000000u) return;  // never a physical view: the scratch records live on stacks / heaps
    rdr_adapter::origin::Key k;
    k.op = op;
    k.call_site = uint32_t(ctx.lr) - 4;
    if (t_part.pass_site) k.pass_site = t_part.pass_site, k.object = t_part.object, k.part = t_part.part, k.widget = t_part.widget, k.text = t_part.text, k.run = t_part.run;  // S101 lane18: widget; U1: glyph + run
    rdr_adapter::origin::ApplyPostSite(k, op, uint32_t(ctx.lr) - 4);  // S101 lane PN: AFTER the t_part copy (it must not overwrite part): op 68 inside a post scope -> call_site = the effect, part = the generic queue site
    const uint32_t tag = rdr_adapter::origin::Global().Intern(k);
    at_ = rec + 12;
    saved_ = Ld32(base, at_);
    St32(base, at_, tag);
  }
  ~RecordTag() {
    if (at_) St32(base_, at_, saved_);
  }
  RecordTag(const RecordTag&) = delete;
  RecordTag& operator=(const RecordTag&) = delete;

 private:
  uint8_t* base_ = nullptr;
  uint32_t at_ = 0, saved_ = 0;
};

// Replay: the three record handlers each take r3 = the record (listings, S101 review). The tag is set for the handler's run and cleared
// after, so a draw made outside a tagged record's handler is never given another record's name, and an op-68 callback's several draws all
// share its tag. (Not the dispatcher sub_82BB53D0: ops 81 / 82 switch lists in place and dispatch the next record inline, review 2.)
class ReplayTag {
 public:
  ReplayTag(const PPCContext& ctx, const uint8_t* base, uint32_t op) {
    if (!rdr_adapter::origin::g_on.load(std::memory_order_relaxed) || !REXCVAR_GET(wwe2k14_draw_origin)) return;
    const uint32_t rec = ctx.r3.u32;
    if (rec < 0x10000u) return;
    rdr_adapter::origin::t_replay_tag = Ld32(base, rec + 12);
    rdr_adapter::origin::t_replay_op = op;
  }
  ~ReplayTag() {
    rdr_adapter::origin::t_replay_tag = 0;
    rdr_adapter::origin::t_replay_op = 0;
  }
  ReplayTag(const ReplayTag&) = delete;
  ReplayTag& operator=(const ReplayTag&) = delete;
};

// ---- S101 lane18: 2D draws (docs\renderer\NAMES.md "2D draws") -----------------------------------------------------------------------
// A UI text element's draw method (vtable 0x82065FF0 slot 15, sub_82B553F8: r3 = the text element; listing S101 lane18) opens
// t_element for its run: every 2D draw recorded inside it (on this thread) belongs to that element. [U: that the glyph draws are recorded
// inside this call, not queued - the live proof is the [rdr][names] "2D draws, with widget" line.]
struct ElementScope {
  uint32_t element = 0, node = 0, text_id = 0;
};
inline thread_local ElementScope t_element;

inline bool GuestPtr(uint32_t a) { return a >= 0x10000u && a < 0xC0000000u; }

// The screen: sequence id [[0x839400F8]+0]+48 (menu_ui.md, game_atlas.md "Layers"); inside sequence 75 also the SmartMenu's menu id
// [[0x8392945C]+364]. Same chains event_bus.h and guest_peek.h read.
inline void ReadScreen(const uint8_t* base, uint32_t& seq, uint32_t& menu) {
  seq = menu = 0xFFFFFFFFu;
  const uint32_t a = Ld32(base, 0x839400F8u);
  if (!GuestPtr(a)) return;
  const uint32_t b = Ld32(base, a);
  if (!GuestPtr(b)) return;
  seq = Ld32(base, b + 48);
  if (seq == 75) {
    const uint32_t sm = Ld32(base, 0x8392945Cu);
    if (GuestPtr(sm)) menu = Ld32(base, sm + 364);
  }
}

// The widget id for a 2D draw: the element being drawn (t_element, opened by ElementDraw), else the screen alone. (Review 2: no lookup of the
// scope object in the set-text registry - NAMES.md marks "a sprite is the text element itself" [U] - and Intern answers repeats from a
// thread-local cache with no lock.) 0 only if the table cannot hold even the screen entry.
// The label: the UTF-16BE string the text object's draw (sub_82BD06B8, r4) is drawing, held in t_label for that call only (see the
// LabelScope / FilterLabel comment in origin_intern.h; the old +524 read was removed after the review of a83e727d).

inline uint32_t WidgetFor(const uint8_t* base, uint32_t object, bool text_object) {
  uint32_t seq, menu;
  ReadScreen(base, seq, menu);
  const rdr_adapter::origin::OpenElement open{t_element.element, t_element.node, t_element.text_id};
  return rdr_adapter::origin::WidgetIdFor(open, seq, menu,
                                          rdr_adapter::origin::LabelFor(rdr_adapter::origin::g_labels.load(std::memory_order_relaxed), text_object));
}

// The set-text hook's note (mouse_menu.h calls this after the game's set-text ran): r3 element, r4 text id (listing of sub_82B53068 S101
// lane18: r4 goes straight to GetString, the result is stored at element+1136). The parent node word +16 is the element's node. The
// string word and node are kept so a later lookup can tell a recycled address (review 3).
inline void NoteText(const uint8_t* base, uint32_t element, uint32_t text_id) {
  if (!rdr_adapter::origin::g_on.load(std::memory_order_relaxed) || !GuestPtr(element)) return;
  rdr_adapter::origin::Widgets().NoteText(element, Ld32(base, element), Ld32(base, element + 16), Ld32(base, element + 1136), text_id);
}

class ElementDraw {
 public:
  ElementDraw(const PPCContext& ctx, const uint8_t* base) : saved_(t_element) {
    if (!rdr_adapter::origin::g_on.load(std::memory_order_relaxed) || !REXCVAR_GET(wwe2k14_draw_origin)) return;
    const uint32_t e = ctx.r3.u32;
    if (!GuestPtr(e)) return;
    rdr_adapter::origin::WidgetTable::Element known;
    const uint32_t node = Ld32(base, e + 16);
    const bool found = rdr_adapter::origin::Widgets().FindElement(e, Ld32(base, e), node, Ld32(base, e + 1136), known);
    rdr_adapter::origin::g_slot15_hits.fetch_add(1, std::memory_order_relaxed);
    if (found) rdr_adapter::origin::g_slot15_registered.fetch_add(1, std::memory_order_relaxed);
    t_element = {e, node, found ? known.text_id : 0};  // text 0 = set before recording began, or the address was recycled
  }
  ~ElementDraw() { t_element = saved_; }
  ElementDraw(const ElementDraw&) = delete;
  ElementDraw& operator=(const ElementDraw&) = delete;

 private:
  ElementScope saved_;
};

// A sprite-family draw function (r3 = the sprite object, the texture handle's key word at r3 + tex_off, each offset read from the function's
// own listing): the op-19 draws it records carry {object = the sprite, part = the handle key, pass_site = its caller} and the widget.
// A 2D scope inside another keeps the outer one (the gradient draw runs inside the variants draw).
class UiScope {
 public:
  UiScope(const PPCContext& ctx, const uint8_t* base, uint32_t tex_off, bool text_object = false) : saved_(t_part) {
    if (!rdr_adapter::origin::g_on.load(std::memory_order_relaxed) || t_part.ui) return;
    const uint32_t obj = ctx.r3.u32;
    if (!GuestPtr(obj)) return;
    const rdr_adapter::origin::RunTake rt = rdr_adapter::origin::RunFor(text_object);  // S101 U1: a glyph quad inside a text draw is class text
    t_part = {obj, tex_off ? Ld32(base, obj + tex_off) : 0u, uint32_t(ctx.lr) - 4, REXCVAR_GET(wwe2k14_draw_origin) ? WidgetFor(base, obj, text_object) : 0u, true, rt.text, rt.run};
  }
  ~UiScope() { t_part = saved_; }
  UiScope(const UiScope&) = delete;
  UiScope& operator=(const UiScope&) = delete;

 private:
  PartScope saved_;
};

}  // namespace wwe2k14::draw_origin

// S101 lane18: one hook per 2D draw function. tex_off 0 = the function draws no texture (a filled rectangle).
#define S101_UI_SCOPE(fn, tex_off)                              \
  REX_HOOK_RAW(fn) {                                            \
    wwe2k14::draw_origin::UiScope scope(ctx, base, tex_off);    \
    __imp__##fn(ctx, base);                                     \
  }
// The same for the functions a TEXT OBJECT's draw chain calls with r3 = the text object (sub_82BD0380 -> sub_82BC3518 / sub_82BC8180):
// the widget also carries the text the object shows.
#define S101_UI_TEXT_SCOPE(fn, tex_off)                               \
  REX_HOOK_RAW(fn) {                                                  \
    wwe2k14::draw_origin::UiScope scope(ctx, base, tex_off, true);    \
    __imp__##fn(ctx, base);                                           \
  }

// S103 I1 (REMNANT_MAP.md 5.1 T3): the two 2D leaves the first piece of landing 2 records as rows, through the SAME hook as above plus the 2D record's scope (default off: one relaxed load).
#define S103_I1_UI_SCOPE(fn, tex_off, kind)                      \
  REX_HOOK_RAW(fn) {                                            \
    wwe2k14::draw_origin::UiScope scope(ctx, base, tex_off);    \
    wwe2k14::q2d_tap::LeafScope rows(ctx, kind);                \
    __imp__##fn(ctx, base);                                     \
  }

// S103 I3 (REMNANT_MAP.md section 12): the two glyph leaves, through the SAME hook as S101_UI_TEXT_SCOPE plus the 2D record's glyph scope (default off: one relaxed load). One hook per function: these two were already hooked.
#define S103_I3_UI_TEXT_SCOPE(fn, tex_off)                              \
  REX_HOOK_RAW(fn) {                                                  \
    wwe2k14::draw_origin::UiScope scope(ctx, base, tex_off, true);    \
    wwe2k14::q2d_tap::LeafScope rows(ctx, rdr_scene::kQkGlyph);       \
    __imp__##fn(ctx, base);                                           \
  }

// hooks: draw_origin.hooks.cpp
// lane 202 (Caster D3 phase 1, SKIP_GAME_WORK_MAP.md 17.3 E1 / 17.7): the three caster pass entries. r3 = the model, r4 = the pass key, r5 = the palette pointer or 0, r13 = the guest thread.
// The tracker is read only (caster_hook.h records R, the key, the palette and the collapse flag at the entry); the skip is lane 228's CasterScope below (default off). Off = one relaxed load each.
// REX_HOOK_RAW on a function needs no codegen (no config entry): the hooks on sub_82C04DF0 / sub_82BDED40 above work the same way.
// lane 228 (Caster D3 live seam, SKIP_GAME_WORK_MAP.md 17.12): after the tracker's record, CasterScope decides (off = one relaxed load): in the verify arm it writes the marker and the original still runs; otherwise a proven pass
// on cache path 1 is replaced by the marker and this call returns 1 here.
// lane 299 (the plane skip arm, SKIP_GAME_WORK_MAP.md 17.15): a skipped plane call never reaches the part-draw hook above, so CasterScope replays its part draws to the plane tracker (the PlaneDraw entries plane_shadow_ours joins
// the mask draws by). The callbacks are always installed (static init); the plane skip asks g_plane_active before every skip: the tracker is registered (--wwe2k14_scene_plane or --wwe2k14_rdr_plane_shadow_ours) and the scene
// records are on, else the call is recorded in full (counted, first one logged). The replay returns whether the entry was made.
#define S101_CASTER_ENTRY(fn, pass)                                                                                                                                 \
  REX_HOOK_RAW(fn) {                                                                                                                                                 \
    const uint64_t entry_frame = wwe2k14::g_guest_frame.load(std::memory_order_relaxed);   /* N1: read once, used by the tracker and the decision */   \
    rdr_scene::live::casters::CallResult entry_result{}; (void)entry_result;                                                                                                             \
    if (rdr_scene::live::casters::CastersRegistered())                                                                                                               \
      entry_result = wwe2k14::casters::PassEntryHook(pass, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r13.u32, entry_frame);  \
                           \
                                                                                                                              \
    __imp__##fn(ctx, base);                                                                                                                                          \
  }

// S101 lane 83: the model draw (r3 = the model object): the game thread's whole recording span for a wrestler / arena / ring object. Counters only;
// nothing else. (The mid-asm hook wwe2k14_model_entry sits inside this function at 0x82C04E1C and is unchanged.)
// lane 245 (SKIP_GAME_WORK_MAP.md 18.9, 18.7 precondition 7): the wrestler scope asks the caster tracker whether this hook frame already holds the light camera (a map entry with a palette) and the rim depth.
// lane 245 (reviewer SF2): the sphere tracker's answer for an object the wrestler scope would skip (0 no sphere skeleton, 1 row this frame, 2 known but no row yet).

// S103 GBR: "the thread's shadow flag A (sub_82BA77A8 returns u32 [0x83929A48 + 4 * thread slot], r3 is ignored: PMW.md) is 0" (the colour pass), handed to the weapon rows' tracker as a callback and asked ONLY for a gm set object / a blood splat call; ctx is restored.
// (A named function, not a lambda in the hook: ours_feed_lint reads any `return` before the RawEntry feed as an early exit.)
struct GbrPassCtx { PPCContext* ctx; uint8_t* base; };
inline bool GbrPass0(void* p) {
  GbrPassCtx* pc = static_cast<GbrPassCtx*>(p);
  const PPCContext saved = *pc->ctx;
  pc->ctx->r3.u64 = wwe2k14::scene_skip_nodes::Rd(pc->base, wwe2k14::scene_skip_nodes::kCameraTablePtr);
  sub_82BA77A8(*pc->ctx, pc->base);
  const bool zero = pc->ctx->r3.u32 == 0;
  *pc->ctx = saved;
  return zero;
}

// The text object's draw (sub_82BD06B8: r3 = the object, r4 = the string to draw, UTF-16 big-endian: its listing calls wcslen sub_82C7C5C8 on r4
// at 0x82BD06F4 [C]). Reached from the vtable slots 49 / 51 tail-calls (sub_82BD0BD8 / 0BE8) and the narrow path after its conversion. The
// code units are read here once, ONLY while labels are on (a capture is active), and held in t_label for this call's duration.
inline void ReadUnitsBe(const uint8_t* base, uint32_t p, uint16_t* units, size_t cap, size_t& n) {
  n = 0;
  for (; n < cap; ++n) {
    const uint32_t a = p + uint32_t(2 * n);
    // A page boundary: check the page of BOTH bytes before reading (an odd start puts a unit across two pages; Opus re-review D1).
    if ((n == 0 || (a & 0xFFFu) < 2 || ((a + 1) & 0xFFFu) == 0) &&
        !(wwe2k14::GuestWordReadableFast(a) && wwe2k14::GuestWordReadableFast(a + 1))) break;
    units[n] = uint16_t((uint16_t(base[a]) << 8) | base[a + 1]);
    if (!units[n]) { ++n; break; }
  }
}

