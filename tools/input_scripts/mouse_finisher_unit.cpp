// S114 MS_FINISHER: unit for the Create a Finisher rows (src\mouse_rules\finisher.h / finisher.inc, note docs\research\s114\MS_FINISHER.md).
// Pure: planted guest words in a map, no game, no SDK. Checks each row's facts, the layout each reads (the EDIT list through its
// row-list widget, the editor through the timeline global) and the editor's element adapter (steps 273 + c, the last column 283).
//   mouse_finisher_unit    run every case (exit 0 = all pass)
#include <cstdio>
#include <cstring>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;
namespace mf = wwe2k14::mouse_finisher;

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

static std::map<uint32_t, uint32_t> g_mem;
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }
struct Env {
  uint32_t Rd(uint32_t a) const {
    auto it = g_mem.find(a);
    return it == g_mem.end() ? 0u : it->second;
  }
};

static const mr::Rule* Row(const char* name) {
  for (int i = 0; i < mr::kRuleCount; ++i)
    if (std::strcmp(mr::kRules[i].name, name) == 0) return &mr::kRules[i];
  return nullptr;
}

int main() {
  const mr::Rule* FE = Row("finisher_edit");
  const mr::Rule* FM = Row("finisher_edit_menu");
  const mr::Rule* FD = Row("finisher_editor");
  CHECK(FE && FM && FD, "a finisher row is missing: edit %d menu %d editor %d", FE != nullptr, FM != nullptr, FD != nullptr);
  if (!FE || !FM || !FD) return 1;

  // The rows' facts.
  CHECK(FE->page_vt == mf::kEditVtable && FE->page_off == 28 && FE->row.cur == mr::kMRow && FE->col.cur == 0 && FE->item_stride == 10 &&
            FE->cells.settled && FE->cells.first == 57 && FE->cells.row_step == 1 && FE->cells.layout_off == 16 &&
            FE->cells.layout_via == 424 && !FE->adapter,
        "EDIT list row");
  CHECK(FM->page_vt == mf::kMenuVtable && FM->page_off == 28 && FM->row.cur == mr::kMRow && FM->col.cur == 0 && FM->cells.settled &&
            FM->cells.first == 374 && FM->cells.row_step == 1 && FM->cells.layout_off == 396 && FM->cells.layout_via == 0 && !FM->adapter,
        "accept menu row");
  CHECK(FD->page_vt == mf::kEditorVtable && FD->page_off == 28 && FD->row.cur == 0 && FD->col.cur == mr::kMCol && FD->cells.settled &&
            FD->cells.first == 273 && FD->cells.col_step == 1 && FD->cells.row_step == 0 && FD->cells.layout_off == 116 &&
            FD->cells.layout_global == 0x836F2B78 && FD->adapter == &mf::kEditorAdapter,
        "editor row");

  // The layouts: EDIT = [[page + 424] + 16]; menu = [menu + 396]; editor = [[0x836F2B78] + 116] (the timeline's, not the page's).
  Env e;
  const uint32_t P = 0x41000000u, W = 0x41100000u, M = 0x41200000u, T = 0x41300000u;
  put(P + 424, W), put(W + 16, 0x41A00000u), put(P + 16, 0x41B00000u);
  put(M + 396, 0x41C00000u);
  put(0x836F2B78u, T), put(T + 116, 0x41D00000u), put(P + 116, 0x41E00000u);
  CHECK(mr::LayoutOf(e, *FE, P) == 0x41A00000u, "EDIT layout %08x, want [[P+424]+16]", mr::LayoutOf(e, *FE, P));
  CHECK(mr::LayoutOf(e, *FM, M) == 0x41C00000u, "menu layout %08x, want [M+396]", mr::LayoutOf(e, *FM, M));
  CHECK(mr::LayoutOf(e, *FD, P) == 0x41D00000u, "editor layout %08x, want [[0x836F2B78]+116]", mr::LayoutOf(e, *FD, P));

  // The elements: EDIT row 9 = 66; menu row 2 = 376; editor with 4 filled steps + room (columns 0..5): steps 273..277, the last
  // column (5) the end cell 283; all ten filled, no room (columns 0..10): column 9 = 282, column 10 = 283.
  CHECK(mr::AskElement(e, *FE, P, 0, 9) == 66, "EDIT row 9 = %d", mr::AskElement(e, *FE, P, 0, 9));
  CHECK(mr::AskElement(e, *FM, M, 0, 2) == 376, "menu row 2 = %d", mr::AskElement(e, *FM, M, 0, 2));
  put(P + 68, 6);
  CHECK(mr::AskElement(e, *FD, P, 0, 0) == 273 && mr::AskElement(e, *FD, P, 4, 0) == 277, "editor steps");
  CHECK(mr::AskElement(e, *FD, P, 5, 0) == 283, "editor end cell = %d, want 283", mr::AskElement(e, *FD, P, 5, 0));
  put(P + 68, 11);
  CHECK(mr::AskElement(e, *FD, P, 9, 0) == 282 && mr::AskElement(e, *FD, P, 10, 0) == 283, "editor full strip");
  CHECK(mr::AskElement(e, *FD, 0u, 3, 0) == 276, "editor asked with no page = the step rule");

  // The two-choice page: elements 370 / 371 of [page+396]; the cursor is the shown choice P+424 (mixin + 396).
  const mr::Rule* FC = Row("finisher_choice");
  CHECK(FC && FC->page_vt == 0x82003BF8 && FC->page_off == 28 && FC->cells.first == 370 && FC->cells.layout_off == 396 &&
            FC->adapter == &mf::kChoiceAdapter,
        "choice row");
  if (FC) {
    const uint32_t C = 0x41400000u, obj = C + 28;
    put(C + 424, 1), put(obj + mr::kMRow, 0);
    CHECK(mr::AskElement(e, *FC, C, 0, 1) == 371, "choice row 1 = %d", mr::AskElement(e, *FC, C, 0, 1));
    CHECK(FC->adapter->cursor(mr::Reader::Of(e), *FC, obj, false) == 1, "choice cursor reads P+424, not the mixin row");
  }

  // ---- S114 SMALLS: the editor's character list (vt 0x82004610): rows 153 + s of [P+396], item = top P+536 + s, 17 shown (P+540),
  // LB / RB indicators 111 / 112.
  const mr::Rule* FL = Row("finisher_char_list");
  CHECK(FL && FL->page_vt == 0x82004610 && FL->page_off == 28 && FL->row.cur == mr::kMRow && FL->row.count_off == mr::kMRows &&
            FL->col.cur == 0 && FL->cells.settled && FL->cells.first == 153 && FL->cells.row_step == 1 && FL->cells.layout_off == 396 &&
            FL->cells.layout_via == 0 && FL->cells.lb_element == 111 && FL->cells.rb_element == 112 && FL->adapter == &mf::kListAdapter,
        "character list row");
  if (FL) {
    const uint32_t L = 0x41500000u, obj = L + 28;
    put(L, 0x82004610u);
    put(obj + mr::kMRow, 20), put(obj + mr::kMRows, 40), put(L + 536, 15), put(L + 540, 17);  // item 20 of 40, the window 15..31
    CHECK(mr::Find(e, obj, mr::Hook::MixinFill, mr::kRules, mr::kRuleCount) == int(FL - mr::kRules), "character list: Find");
    CHECK(mr::AskShown(e, *FL, obj, false) == 17, "character list: shown %d, want 17", mr::AskShown(e, *FL, obj, false));
    CHECK(mr::AskCursor(e, *FL, obj, false) == 20, "character list: the cursor is the item");
    CHECK(mr::AskTarget(e, *FL, obj, 0, 3, false) == 18, "character list: visible row 3 = item %d, want 18",
          mr::AskTarget(e, *FL, obj, 0, 3, false));
    CHECK(mr::AskElement(e, *FL, L, 0, 0) == 153 && mr::AskElement(e, *FL, L, 0, 16) == 169, "character list: rows 153..169");
    CHECK(mr::LayoutOf(e, *FL, L) == 0u && (put(L + 396, 0x41E80000u), mr::LayoutOf(e, *FL, L) == 0x41E80000u),
          "character list: the layout is [P+396]");
    put(obj + mr::kMRows, 5), put(L + 540, 5), put(L + 536, 0);
    CHECK(mr::AskShown(e, *FL, obj, false) == 5, "character list: five items, five rows");
  }

  std::printf(g_fail ? "mouse_finisher_unit: %d FAILED\n" : "mouse_finisher_unit: all pass\n", g_fail);
  return g_fail ? 1 : 0;
}
