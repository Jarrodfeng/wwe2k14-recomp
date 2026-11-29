// S111 RCLICKBACK: unit for src/mouse_back.h (the right click = the screen's own back, read from the button legend on
// top). Pure: planted guest words in a map, no game, no SDK.
//   mouse_back_unit                 run every case (exit 0 = all pass)
//   mouse_back_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//                                   b_always    the old rule: B whatever the legends say
//                                   no_fallback a legend that names no way out, or no legend, holds nothing
//                                   no_exit     only BACK / CANCEL count (an EXIT on A is missed)
//                                   no_popup    the open help popup is not read (the bottom legend decides)
// The planted guest memory follows the game's own layout: the bottom legend is an object EMBEDDED in the HMCl object at
// +300 (sub_8290B430 passes HMCl +300 as the legend's this and loads its vtable word there), so the id the screen asked
// for is HMCl +364; the help popup's legend is a separate object POINTED to by HMCl +1292, open while its word +80 is set
// (sub_8290B0F8 / sub_8293AF88). The tables hold the shipped text ids (45002 = Y, 45003 = X: the on-screen keyboard's
// legend, sub_8292DB80, pairs 45002 with SPACE and 45003 with BACK, and the keyboard's Y / X handlers insert a space /
// delete: mixin bits 64 / 128 -> slots +48 / +52, sub_823BC300 / sub_823BC378 -> sub_82932708 / sub_82932518).
#include <cstdio>
#include <initializer_list>
#include <map>
#include <string>

#include "../../src/mouse_back.h"

using namespace wwe2k14::mouse_back;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
      std::fflush(stdout);                     \
    }                                          \
  } while (0)

static std::map<uint32_t, uint32_t> g_mem;
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

static std::string g_plant;

// no_exit: rules 1 and 2 only (the header's BackButtonOf without rule 3).
static uint16_t BackNoExit(const Pair* pairs, int n) {
  for (int i = 0; i < n; ++i)
    if (pairs[i].icon == kIconB) return kXB;
  for (int i = 0; i < n; ++i)
    if (IsBackLabel(pairs[i].label) && PadBitOfIcon(pairs[i].icon)) return PadBitOfIcon(pairs[i].icon);
  return 0;
}

static uint16_t ButtonUnderTest() {
  if (g_plant == "b_always") return kXB;
  if (g_plant == "no_fallback" || g_plant == "no_exit") {
    auto back = [](const Pair* p, int n) { return g_plant == "no_exit" ? BackNoExit(p, n) : BackButtonOf(p, n); };
    Pair pp[kPopupPairs];
    if (const uint32_t pid = OpenPopupId(rd))
      if (PopupPairs(rd, pid, pp))
        if (const uint16_t b = back(pp, kPopupPairs)) return b;
    Pair pairs[kPairs];
    const uint16_t b = LegendPairs(rd, AskedLegendId(rd), pairs) ? back(pairs, kPairs) : 0;
    return g_plant == "no_exit" && !b ? kXB : b;
  }
  if (g_plant == "no_popup") {
    Pair pairs[kPairs];
    const uint16_t b = LegendPairs(rd, AskedLegendId(rd), pairs) ? BackButtonOf(pairs, kPairs) : 0;
    return b ? b : kXB;
  }
  return RightClickButton(rd);
}

// The shipped text ids (help_data.py --legend / --popup; docs\formats\select_layout.md section 4), written as numbers so
// a wrong constant in the header cannot also move the plant.
constexpr uint16_t tA = 45000, tB = 45001, tY = 45002, tX = 45003, tLB = 45004, tLT = 45005, tRB = 45008;

// The planted front end, as the game lays it out: [0x839294B8] = ui; ui + 32 = the component list; its child chain
// holds a node tagged 'XXXX' then the HMCl node; HMCl node +24 = the HMCl object; the bottom legend is embedded at
// HMCl +300 (its first word the legend vtable 0x820486E8, whose slot 16 at +64 is the code address 0x8293AD60), so the
// asked id sits at HMCl +300 +64; HMCl +1292 points at the popup legend object (vtable 0x82048738), id at +64, shown +80.
constexpr uint32_t kUi = 0x40100000u, kOther = 0x40110000u, kHmclNode = 0x40120000u, kHmcl = 0x40130000u,
                   kPopup = 0x40140000u, kTable = 0x40150000u, kEntries = 0x40160000u, kPopTable = 0x40170000u,
                   kPopEntries = 0x40180000u;
constexpr uint32_t kLegendVtable = 0x820486E8u, kVtableSlot16 = 0x8293AD60u, kPopupVtable = 0x82048738u;

static void PlantFrontEnd(uint32_t asked_id) {
  put(kUiSystemPtr, kUi);
  put(kUi + 32 + 20, kOther), put(kOther + 4, 0x58585858u);
  put(kOther + 20, kHmclNode), put(kHmclNode + 4, kHmclTag);
  put(kHmclNode + 24, kHmcl);
  put(kHmcl + 300, kLegendVtable), put(kLegendVtable + 64, kVtableSlot16);  // the embedded legend's vtable word
  put(kHmcl + 300 + 64, asked_id);
}

// The help popup legend object with id `popup_id`, open or not.
static void PlantPopup(uint32_t popup_id, bool open) {
  put(kHmcl + 1292, kPopup), put(kPopup, kPopupVtable);
  put(kPopup + 64, popup_id), put(kPopup + 80, open ? 1u : 0u);
}

static uint32_t g_count = 0, g_pop_count = 0;
// One bottom entry: four {icon, label} pairs (kNone for an empty pair) and the id u16 at +16 (the high half of word +16).
static void PlantEntry(uint16_t id, std::initializer_list<Pair> pairs) {
  const uint32_t e = kEntries + kEntrySize * g_count++;
  int k = 0;
  for (const Pair& p : pairs) put(e + 4 * uint32_t(k++), (uint32_t(p.icon) << 16) | p.label);
  for (; k < kPairs; ++k) put(e + 4 * uint32_t(k), 0xFFFFFFFFu);
  put(e + 16, (uint32_t(id) << 16) | 0x2810u);  // +18 / +19 bytes: the shipped table's 40 / 16
  put(kLegendTablePtr, kTable), put(kTable + 48, kEntries), put(kTable + 52, g_count);
}

// One popup entry: eight pairs and the id u16 at +32.
static void PlantPopupEntry(uint16_t id, std::initializer_list<Pair> pairs) {
  const uint32_t e = kPopEntries + kPopupEntrySize * g_pop_count++;
  int k = 0;
  for (const Pair& p : pairs) put(e + 4 * uint32_t(k++), (uint32_t(p.icon) << 16) | p.label);
  for (; k < kPopupPairs; ++k) put(e + 4 * uint32_t(k), 0xFFFFFFFFu);
  put(e + 32, (uint32_t(id) << 16) | 0xFF00u);  // +34 / +35 bytes: the shipped table's 255 / 0
  put(kPopupTablePtr, kPopTable), put(kPopTable + 48, kPopEntries), put(kPopTable + 52, g_pop_count);
}

static void PlantTable() {
  g_count = 0, g_pop_count = 0;
  PlantEntry(2, {{tA, 45038}});                                    // SELECT only: no way out named
  PlantEntry(4, {{tA, 45038}, {tB, 45041}});                       // SELECT, B CANCEL (a message box's)
  PlantEntry(8, {{tA, 45039}, {tB, 45040}});                       // OK, B BACK (a message box's)
  PlantEntry(21, {{tRB, 45172}, {tLB, 45040}, {tX, 45088}});       // RB next, LB BACK, X default
  PlantEntry(26, {{tA, 45038}, {tB, 45061}, {tY, 45060}});         // B EXIT (a way out not called BACK)
  PlantEntry(52, {{tA, 45320}, {45023, 45038}});                   // A EXIT, no B
  PlantEntry(56, {{tA, 45433}});                                   // A Timeline Menu, no B
  PlantEntry(344, {{45016, 45100}, {tA, 45204}});                  // A EXIT (the second pair), no B
  PlantEntry(717, {{tY, 45040}, {45025, 45422}, {45026, 45423}});  // Y BACK, sticks
  PlantEntry(800, {{tA, 45038}, {tLT, 45040}});                    // BACK on a trigger: not one button
  PlantEntry(801, {{tX, 45061}, {tLB, 45040}});                    // X EXIT before LB BACK: BACK wins (rule 2 first)
  PlantPopupEntry(401, {{tA, 45038}, {tB, 45041}, {tY, 45210}, {tX, 45211}});  // SELECT, B CANCEL, Y / X
  PlantPopupEntry(35, {{tLB, 45093}, {45007, 45097}});             // no way out named (MOVE TO PREVIOUS FRAME ...)
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = argv[++i];

  // 0. The glyph text ids -> XInput buttons (45002 is Y, 45003 is X: see the header of this file).
  CHECK(PadBitOfIcon(45000) == 0x1000 && PadBitOfIcon(45001) == 0x2000, "A / B glyphs");
  CHECK(PadBitOfIcon(45002) == 0x8000, "45002 (U+E015) is Y (got %04X)", PadBitOfIcon(45002));
  CHECK(PadBitOfIcon(45003) == 0x4000, "45003 (U+E016) is X (got %04X)", PadBitOfIcon(45003));
  CHECK(PadBitOfIcon(45004) == 0x0100 && PadBitOfIcon(45008) == 0x0200, "LB / RB glyphs");

  // 1. component_find_by_tag's walk (sub_82C31CB0): the child chain, then the list node itself, then its siblings.
  {
    g_mem.clear();
    const uint32_t list = 0x40200000u, a = 0x40210000u, b = 0x40220000u, s = 0x40230000u;
    put(list + 20, a), put(a + 4, 1), put(a + 20, b), put(b + 4, 2);
    CHECK(FindComponent(list, 2, rd) == b, "tag 2 at child depth 2");
    CHECK(FindComponent(list, 9, rd) == 0, "no tag 9: none");
    put(list + 4, 9);
    CHECK(FindComponent(list, 9, rd) == list, "the chain ends: the list node itself");
    put(list + 16, s), put(s + 4, 7);
    CHECK(FindComponent(list, 7, rd) == s, "then its sibling chain");
    CHECK(FindComponent(0, 7, rd) == 0, "no list: none");
    put(b + 20, list);  // a cycle: the walk stops after 255 steps
    CHECK(FindComponent(list, 0x1234, rd) == 0, "a child cycle ends at 255 steps");
  }

  // 2. The rule per bottom legend, no popup open (ids as in the shipped table; labels the shipped ids where they matter).
  struct Case {
    uint32_t id;
    uint16_t want;
    const char* what;
  };
  const Case cases[] = {
      {8, kXB, "B BACK -> B"},
      {4, kXB, "B CANCEL -> B (a message box with B on)"},
      {26, kXB, "B EXIT -> B (B is the way out whatever its word)"},
      {21, kXLB, "LB BACK, no B -> LB"},
      {717, 0x8000, "Y BACK (45002), no B -> Y"},
      {52, kXA, "A EXIT (45320), no B -> A"},
      {56, kXA, "A Timeline Menu (45433), no B -> A"},
      {344, kXA, "A EXIT (45204) in the second pair, no B -> A"},
      {801, kXLB, "X EXIT and LB BACK -> LB (BACK / CANCEL before the other way-out words)"},
      {2, kXB, "SELECT only (no way out named; a message box with B off) -> B, what B does there"},
      {800, kXB, "BACK on a trigger (no one button to hold) -> B"},
      {0, kXB, "legend 0 (none shown) -> B"},
      {1, kXB, "legend 1 (none shown) -> B"},
      {555, kXB, "an id the table does not hold -> B"},
  };
  for (const Case& c : cases) {
    g_mem.clear();
    PlantFrontEnd(c.id);
    PlantTable();
    const uint16_t got = ButtonUnderTest();
    CHECK(got == c.want, "legend %u: %s (got %04X)", c.id, c.what, got);
  }

  // 3. The help popup on top: open, its way out wins; closed, or naming no way out, the bottom legend decides.
  {
    g_mem.clear();
    PlantFrontEnd(21);
    PlantTable();
    PlantPopup(401, true);
    CHECK(ButtonUnderTest() == kXB, "popup 401 open over legend 21 -> the popup's B CANCEL (got %04X)", ButtonUnderTest());
    uint32_t id = 0;
    bool from_popup = false;
    CHECK(RightClickButton(rd, &id, &from_popup) == kXB && id == 401 && from_popup, "the popup's id handed back (%u)", id);
    PlantPopup(401, false);
    CHECK(ButtonUnderTest() == kXLB, "popup 401 closed (+80 = 0) -> legend 21's LB (got %04X)", ButtonUnderTest());
    PlantPopup(35, true);
    CHECK(ButtonUnderTest() == kXLB, "popup 35 open, no way out named -> legend 21's LB (got %04X)", ButtonUnderTest());
    PlantPopup(0, true);
    CHECK(ButtonUnderTest() == kXLB, "popup id 0 (cleared) -> legend 21's LB");
    put(kHmcl + 1292, 0);
    CHECK(ButtonUnderTest() == kXLB, "no popup object -> legend 21's LB");
  }

  // 4. No front end / no HMCl component / no table: B.
  {
    g_mem.clear();
    PlantTable();
    CHECK(ButtonUnderTest() == kXB, "no front end -> B");
    PlantFrontEnd(21);
    put(kHmclNode + 4, 0x11111111u);
    CHECK(ButtonUnderTest() == kXB, "no HMCl component -> B");
    put(kHmclNode + 4, kHmclTag);
    CHECK(ButtonUnderTest() == kXLB, "HMCl back: legend 21 -> LB");
    put(kLegendTablePtr, 0);
    CHECK(ButtonUnderTest() == kXB, "no legend table -> B");
    put(kLegendTablePtr, kTable), put(kTable + 52, kMaxEntries + 1);
    CHECK(ButtonUnderTest() == kXB, "a torn count -> B");
  }

  // 5. The legend id read is handed back.
  {
    g_mem.clear();
    PlantFrontEnd(717);
    PlantTable();
    uint32_t id = 0;
    bool from_popup = true;
    CHECK(RightClickButton(rd, &id, &from_popup) == 0x8000 && id == 717 && !from_popup, "legend id handed back (%u)", id);
  }

  // 6. A sibling cycle (a torn read of a list being relinked on the game thread) ends: the read runs on the UI thread.
  {
    g_mem.clear();
    const uint32_t list = 0x40300000u, s1 = 0x40310000u, s2 = 0x40320000u;
    put(list + 16, s1), put(s1 + 16, s2), put(s2 + 16, s1);
    CHECK(FindComponent(list, 0x1234, rd) == 0, "a sibling cycle ends");
  }

  std::printf("mouse_back_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
