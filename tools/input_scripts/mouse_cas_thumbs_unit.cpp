// S114 CASTHUMB: the Create a Superstar thumbnail carousels (pose, logo picker, parts panel, body templates) and the CHARACTER DATA
// page (src\mouse_rules\cas_grids.h / .inc) on planted guest words. Compile only: no game, no SDK.
//   pwsh -NoProfile -File tools\input_scripts\build_mouse_cas_thumbs_unit.ps1
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace cg = wwe2k14::mouse_mixin_page_rules::cas_grids;

static std::map<uint32_t, uint32_t> g_mem;
struct FakeEnv {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static int g_fail = 0;
static void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++g_fail;
  }
}

static const mr::Rule* Find(const char* name) {
  for (const mr::Rule& r : mr::kRules)
    if (r.name && std::strcmp(r.name, name) == 0) return &r;
  return nullptr;
}

// The pad table's slot-0 row as the image holds it (0x8200F510: up 1, right 8, down 2, left 4).
static void PlantPadTable() {
  g_mem[mr::kPadTable + 0] = 1, g_mem[mr::kPadTable + 4] = 8, g_mem[mr::kPadTable + 8] = 2, g_mem[mr::kPadTable + 12] = 4;
}

int main() {
  FakeEnv env;
  const mr::Reader rd = mr::Reader::Of(env);
  PlantPadTable();

  // ---- The registration rows: one per carousel page, no cells of the stepper's own (the family hook places the slots).
  struct Reg {
    const char* name;
    uint32_t vt;
  };
  for (const Reg& g : {Reg{"cas_thumb_pose", 0x821C0540}, Reg{"cas_thumb_logo", 0x821C1810}, Reg{"cas_thumb_parts", 0x821C08D8},
                       Reg{"cas_thumb_templates", 0x821BF0C8}}) {
    const mr::Rule* r = Find(g.name);
    Check(r != nullptr, g.name);
    if (!r) continue;
    Check(r->page_vt == g.vt && r->page_off == cg::kThumbMixin && r->hook == mr::Hook::MixinFill, "carousel row: page and mixin");
    Check(r->cells.first < 0 && !r->cells.settled, "carousel row: no stepper cells (a press is a scroll, not a cell)");
    Check(cg::ThumbPageOf(g.vt) != nullptr, "carousel row: its page is in kThumbPages");
  }
  Check(cg::ThumbPageOf(0x821BB3E8) == nullptr, "the CAS list is no carousel");

  // ---- Slot k shows item cursor - 2 + k, wrapped by the count.
  Check(cg::ThumbTarget(0, 10, 1) == 9 && cg::ThumbTarget(0, 10, 2) == 0 && cg::ThumbTarget(0, 10, 3) == 1, "slots 1..3 around item 0");
  Check(cg::ThumbTarget(9, 10, 3) == 0 && cg::ThumbTarget(5, 10, 0) == 3 && cg::ThumbTarget(5, 10, 4) == 7, "slots wrap");
  Check(cg::ThumbTarget(0, 1, 1) == 0 && cg::ThumbTarget(0, 1, 3) == 0, "one item: every slot is it");
  Check(cg::ThumbTarget(3, 0, 2) == -1, "no items: no target");
  Check(cg::ThumbTarget(4, 10, cg::kThumbCentre + 13 % 10) == 7, "a wheel burst of 13 notches over 10 items");
  // The short way when the mixin wraps, else straight.
  Check(!cg::ThumbDown(0, 9, 10, true) && cg::ThumbDown(0, 1, 10, true) && cg::ThumbDown(0, 9, 10, false), "walk direction");

  // ---- A click walk on the pose page: widget [P+960] (cursor +84, count +20), scroll P+976.
  {
    const uint32_t P = 0x40010000, W = 0x40020000, M = P + cg::kThumbMixin;
    g_mem[P] = 0x821C0540, g_mem[P + 960] = W, g_mem[W + 84] = 3, g_mem[W + 20] = 10, g_mem[M + mr::kMRowWrap] = 1;
    cg::ThumbWalk w{M, 4, true};
    bool done = false;
    Check(cg::ThumbStepBits(rd, M, w, done) == mr::kDown && !done, "pose: DOWN toward the next item");
    g_mem[P + 976] = 1;  // the scroll runs: no press
    Check(cg::ThumbStepBits(rd, M, w, done) == 0 && !done, "pose: wait while the scroll runs");
    g_mem[P + 976] = 0, g_mem[W + 84] = 4;  // the scroll ended on the item
    Check(cg::ThumbStepBits(rd, M, w, done) == mr::kAccept && done, "pose: A on arrival");
    // The player's own press wins.
    cg::ThumbWalk w2{M, 1, true};
    g_mem[M + mr::kMPressWord] = 2;
    Check(cg::ThumbStepBits(rd, M, w2, done) == 0 && done, "pose: a player's press ends the walk");
    g_mem[M + mr::kMPressWord] = 0;
    // UP the short way over the wrap: item 4 -> item 0 of 10 is four UP.
    cg::ThumbWalk w3{M, 0, false};
    Check(cg::ThumbStepBits(rd, M, w3, done) == mr::kUp && !done, "pose: UP the short way");
    // Another mixin than the walk's: nothing.
    cg::ThumbWalk w4{M + 4, 0, false};
    Check(cg::ThumbStepBits(rd, M, w4, done) == 0 && done, "pose: a walk of another mixin");
    // A target past the count (the list changed): nothing.
    cg::ThumbWalk w5{M, 12, true};
    Check(cg::ThumbStepBits(rd, M, w5, done) == 0 && done, "pose: a target past the count");
    // A scroll that never ends: the walk gives up.
    cg::ThumbWalk w6{M, 5, true};
    g_mem[P + 976] = 1;
    int fills = 0;
    done = false;
    while (!done && fills < 1000) cg::ThumbStepBits(rd, M, w6, done), ++fills;
    Check(done && fills == cg::kThumbWaitFills + 1, "pose: a stuck scroll ends the walk");
    g_mem[P + 976] = 0;
    // Presses the game never takes (the cursor never moves, no scroll starts): at most the count + the slack.
    cg::ThumbWalk w7{M, 6, true};
    int presses = 0;
    done = false;
    for (fills = 0; !done && fills < 1000; ++fills)
      if (cg::ThumbStepBits(rd, M, w7, done)) ++presses;
    Check(done && presses == 10 + mr::kPressSlack, "pose: a refused walk ends");
    // The pad table row of the mixin's slot gives the masks (slot 4: down 0x40002 on the CAS list's row).
    g_mem[M + mr::kMPadSlot] = 4, g_mem[mr::kPadTable + 16 * 4 + 8] = 0x40002;
    cg::ThumbWalk w8{M, 4, false};
    g_mem[W + 84] = 3;
    Check(cg::ThumbStepBits(rd, M, w8, done) == 0x40002u, "pose: the pad row's DOWN mask");
    g_mem[M + mr::kMPadSlot] = 0;
    // No widget: nothing.
    g_mem[P + 960] = 0;
    cg::ThumbWalk w9{M, 1, true};
    Check(cg::ThumbStepBits(rd, M, w9, done) == 0 && done, "pose: no widget");
  }

  // ---- The parts panel: A waits while the part is put on (P+984), the colour sub-mode (P+1028) refuses a step.
  {
    const uint32_t P = 0x40030000, W = 0x40040000, M = P + cg::kThumbMixin;
    g_mem[P] = 0x821C08D8, g_mem[P + 948] = W, g_mem[W + 84] = 7, g_mem[W + 20] = 30, g_mem[M + mr::kMRowWrap] = 1;
    g_mem[P + 984] = 1;
    cg::ThumbWalk w{M, 7, true};
    bool done = false;
    Check(cg::ThumbStepBits(rd, M, w, done) == 0 && !done, "parts: A waits for the put-on");
    g_mem[P + 984] = 0;
    Check(cg::ThumbStepBits(rd, M, w, done) == mr::kAccept && done, "parts: A once the part is on");
    g_mem[P + 1028] = 1;
    cg::ThumbWalk w2{M, 8, true};
    Check(cg::ThumbStepBits(rd, M, w2, done) == 0 && !done, "parts: no step in the colour sub-mode");
    g_mem[P + 1028] = 0;
    Check(cg::ThumbStepBits(rd, M, w2, done) == mr::kDown && !done, "parts: DOWN");
    // A wheel walk (no accept) ends on arrival with nothing pressed.
    g_mem[W + 84] = 8;
    cg::ThumbWalk w3{M, 8, false};
    Check(cg::ThumbStepBits(rd, M, w3, done) == 0 && done, "parts: a wheel walk ends on arrival");
  }

  // ---- The logo picker: widget [P+968], scroll P+992.
  {
    const uint32_t P = 0x40050000, W = 0x40060000, M = P + cg::kThumbMixin;
    g_mem[P] = 0x821C1810, g_mem[P + 968] = W, g_mem[W + 84] = 0, g_mem[W + 20] = 3, g_mem[M + mr::kMRowWrap] = 1;
    cg::ThumbWalk w{M, 2, true};
    bool done = false;
    Check(cg::ThumbStepBits(rd, M, w, done) == mr::kUp && !done, "logo: item 0 -> 2 of 3 is one UP");
    g_mem[P + 992] = 1;
    Check(cg::ThumbStepBits(rd, M, w, done) == 0 && !done, "logo: wait while the scroll runs");
  }

  // ---- The body templates: no widget, the cursor / count are the mixin's P+48 / P+52, scroll P+984.
  {
    const uint32_t P = 0x40070000, M = P + cg::kThumbMixin;
    g_mem[P] = 0x821BF0C8, g_mem[P + 48] = 2, g_mem[P + 52] = 5, g_mem[M + mr::kMRowWrap] = 1;
    const cg::ThumbPage* p = cg::ThumbPageOf(0x821BF0C8);
    Check(p && cg::ThumbCount(rd, *p, P) == 5 && cg::ThumbCursor(rd, *p, P) == 2, "templates: cursor / count are the mixin's");
    cg::ThumbWalk w{M, 1, true};
    bool done = false;
    Check(cg::ThumbStepBits(rd, M, w, done) == mr::kUp && !done, "templates: UP");
    g_mem[P + 984] = 2;
    Check(cg::ThumbStepBits(rd, M, w, done) == 0 && !done, "templates: wait while the scroll runs");
  }

  // ---- A click aims at the item the slot SHOWS, a wheel notch counts from the item the cursor LANDS on, while a scroll runs
  // (review S114 CASTHUMB): the widget pages move their cursor when the scroll ends; the body templates page moved its cursor (the
  // mixin row) at the press and refills its slots when the scroll ends.
  {
    const uint32_t P = 0x40090000, W = 0x400A0000;
    g_mem[P] = 0x821C0540, g_mem[P + 960] = W, g_mem[W + 84] = 3, g_mem[W + 20] = 10;
    const cg::ThumbPage& pose = *cg::ThumbPageOf(0x821C0540);
    Check(cg::ThumbClickTarget(rd, pose, P, 3) == 4 && cg::ThumbWheelTarget(rd, pose, P, -1, 1) == 4, "pose at rest: slot 3 / one notch");
    g_mem[P + 976] = 1;  // a DOWN scroll runs: the slots still show item 3 in the middle, the cursor lands on 4
    Check(cg::ThumbClickTarget(rd, pose, P, 3) == 4, "pose, DOWN scroll running: slot 3 is the item it shows (4)");
    Check(cg::ThumbWheelTarget(rd, pose, P, -1, 1) == 5, "pose, DOWN scroll running: one notch past the landing item (5)");
    g_mem[P + 976] = 2;  // UP
    Check(cg::ThumbWheelTarget(rd, pose, P, -1, -1) == 1, "pose, UP scroll running: one notch up from the landing item (1)");
    Check(cg::ThumbWheelTarget(rd, pose, P, 7, 1) == 8, "pose: notches during our own walk add to its target");
    g_mem[P + 976] = 0;

    const uint32_t T = 0x400B0000;
    g_mem[T] = 0x821BF0C8, g_mem[T + 48] = 3, g_mem[T + 52] = 5;
    const cg::ThumbPage& tpl = *cg::ThumbPageOf(0x821BF0C8);
    Check(cg::ThumbClickTarget(rd, tpl, T, 3) == 4 && cg::ThumbWheelTarget(rd, tpl, T, -1, 1) == 4, "templates at rest");
    g_mem[T + 984] = 1;  // DOWN: the mixin row is already 3 (was 2), the slots still show 2 in the middle
    Check(cg::ThumbClickTarget(rd, tpl, T, 3) == 3, "templates, DOWN scroll running: slot 3 is the item it shows (3)");
    Check(cg::ThumbClickTarget(rd, tpl, T, 1) == 1, "templates, DOWN scroll running: slot 1 (1)");
    Check(cg::ThumbWheelTarget(rd, tpl, T, -1, 1) == 4, "templates, DOWN scroll running: one notch past the landing item (4)");
    g_mem[T + 984] = 2;  // UP: the row is already 3 (was 4)
    Check(cg::ThumbClickTarget(rd, tpl, T, 2) == 4, "templates, UP scroll running: the middle slot shows 4");
    g_mem[T + 984] = 0;
    g_mem[T + 48] = 0;
    g_mem[T + 984] = 2;  // UP over the wrap: the row went 1 -> 0 (count 5), the middle still shows 1
    Check(cg::ThumbClickTarget(rd, tpl, T, 0) == 4, "templates, UP scroll running: slot 0 wraps (4)");
    g_mem[T + 984] = 0;
  }

  // ---- The CHARACTER DATA page: row k = question text 2335 + k (k < 12), row 12 = 2366, or 2348 while it is selected.
  {
    const mr::Rule* r = Find("cas_character_data");
    Check(r != nullptr, "cas_character_data");
    if (r && r->adapter && r->adapter->element) {
      const uint32_t P = 0x40080000;
      Check(r->page_vt == 0x821BFBD8 && r->page_off == 28 && r->cells.layout_off == 656 && r->cells.settled && r->cells.first >= 0,
            "character data row shape");
      Check(r->adapter->element(rd, *r, P, 0, 0) == 2335 && r->adapter->element(rd, *r, P, 0, 11) == 2346, "rows 0..11");
      g_mem[P + 48] = 3;
      Check(r->adapter->element(rd, *r, P, 0, 12) == 2366, "row 12 not selected");
      g_mem[P + 48] = 12;
      Check(r->adapter->element(rd, *r, P, 0, 12) == 2348, "row 12 selected");
      Check(r->adapter->element(rd, *r, P, 0, 13) == -1 && r->adapter->element(rd, *r, 0, 0, 0) == -1, "past the rows / no page");
    }
  }

  std::printf(g_fail ? "mouse_cas_thumbs_unit: %d FAILED\n" : "mouse_cas_thumbs_unit: all passed\n", g_fail);
  return g_fail ? 1 : 0;
}
