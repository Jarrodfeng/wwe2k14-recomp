// S111 MOUSESCROLL: unit for src/menu_scroll.h (the SmartMenu list scroll at SM + 1388 + 5292 * [SM+268]); S111 MOUSEBOX
// review: also its item map (list position -> item) and src/ui_list_rules.h (a UI list's shown records, the items the
// cursor cannot rest on). Pure: planted guest words in a map, no game, no SDK.
//   menu_scroll_unit                 run every case (exit 0 = all pass)
//   menu_scroll_unit --plant NAME    NAME = fixed_1388 (the old rule: +1388 whatever the context) | no_range (no context
//                                    check) | identity_map (the old row rule: item = scroll + row) | no_hidden_skip (a UI
//                                    list's item i = record i, hidden records counted): the checks must SEE the plant,
//                                    so it exits 1 (prove: expect-fail)
#include <cstdio>
#include <map>
#include <string>

#include "../../src/menu_scroll.h"
#include "../../src/ui_list_rules.h"

using namespace wwe2k14::menu_scroll;
namespace ulr = wwe2k14::ui_list_rules;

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
static uint32_t rd(uint32_t a) {
  auto it = g_mem.find(a);
  return it == g_mem.end() ? 0u : it->second;
}
static void put(uint32_t a, uint32_t v) { g_mem[a] = v; }

static std::string g_plant;

static bool ScrollUnderTest(uint32_t sm, int& scroll) {
  if (g_plant == "fixed_1388") {
    scroll = int(rd(sm + 1388));
    return true;
  }
  if (g_plant == "no_range") {
    scroll = int(rd(sm + kListRecordOffset + kListRecordStride * rd(sm + kContextOffset)));
    return true;
  }
  return ListScroll(sm, rd, scroll);
}

static int ItemAtUnderTest(uint32_t sm, int pos) {
  if (g_plant == "identity_map") {
    int count = 0;
    return ListItemCount(sm, rd, count) && pos >= 0 && pos < count ? pos : -1;
  }
  return ListItemAt(sm, rd, pos);
}

static uint32_t ShownRecordUnderTest(uint32_t list, int item) {
  if (g_plant == "no_hidden_skip")
    return item >= 0 && item < int(rd(list + ulr::kShownCountOffset)) ? rd(list + ulr::kRecordsOffset) + 80u * uint32_t(item)
                                                                      : 0u;
  return ulr::ShownRecord(list, rd, item);
}
static bool RefusedUnderTest(uint32_t list, int item) {
  if (g_plant == "no_hidden_skip") {
    const uint32_t rec = ShownRecordUnderTest(list, item), state = rec ? rd(rec + 48) : 0;
    return state && (rd(state + 20) & 0x00010000u);
  }
  return ulr::Refused(list, rd, item);
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = argv[++i];

  const uint32_t sm = 0x40100000u;
  CHECK(ListRecord(sm, 0) == sm + 1388 && ListRecord(sm, 1) == sm + 6680, "record addresses");

  // 1. Context 0: the word at +1388.
  {
    g_mem.clear();
    put(sm + 268, 0), put(sm + 1388, 1), put(sm + 6680, 5);
    int s = -1;
    CHECK(ScrollUnderTest(sm, s) && s == 1, "context 0 reads +1388 (got %d)", s);
  }
  // 2. Context 1: the word at +1388 + 5292, not the stale context-0 word.
  {
    g_mem.clear();
    put(sm + 268, 1), put(sm + 1388, 1), put(sm + 6680, 3);
    int s = -1;
    CHECK(ScrollUnderTest(sm, s) && s == 3, "context 1 reads +6680 (got %d)", s);
  }
  // 3. A context word outside 0 / 1 (2, -1): no scroll, as the game's readers skip the record.
  for (uint32_t bad : {2u, 0xFFFFFFFFu}) {
    g_mem.clear();
    put(sm + 268, bad), put(sm + 1388, 1), put(sm + 6680, 3);
    int s = -7;
    CHECK(!ScrollUnderTest(sm, s) && s == -7, "context 0x%X gives no scroll", bad);
  }

  // 4. The item map (S111 MOUSEBOX review): the list holds the items sub_8283E710 accepts, packed (record +20 = their count,
  //    record +188 = their item indices in order). Items 0, 2, 3 of a list whose item 1 is refused: row 1 shows item 2.
  {
    g_mem.clear();
    const uint32_t rec = sm + 6680;  // context 1
    put(sm + 268, 1), put(rec + 0, 0), put(rec + 20, 3);
    put(rec + 188, 0), put(rec + 192, 2), put(rec + 196, 3), put(rec + 200, 3);  // (entries past the count: identity)
    CHECK(ItemAtUnderTest(sm, 0) == 0, "position 0 = item 0 (got %d)", ItemAtUnderTest(sm, 0));
    CHECK(ItemAtUnderTest(sm, 1) == 2, "position 1 = item 2, past the refused item 1 (got %d)", ItemAtUnderTest(sm, 1));
    CHECK(ItemAtUnderTest(sm, 2) == 3, "position 2 = item 3 (got %d)", ItemAtUnderTest(sm, 2));
    CHECK(ItemAtUnderTest(sm, 3) == -1 && ItemAtUnderTest(sm, -1) == -1, "positions outside the count: none");
    CHECK(ListPosOf(sm, rd, 3) == 2 && ListPosOf(sm, rd, 0) == 0, "item 3 sits at position 2");
    CHECK(ListPosOf(sm, rd, 1) == -1, "the refused item 1 is not in the list (got %d)", ListPosOf(sm, rd, 1));
    put(sm + 268, 2);
    CHECK(ItemAtUnderTest(sm, 0) == -1 && ListPosOf(sm, rd, 0) == -1, "no live context: no item");
  }
  // 5. A UI list's item i is its i-th shown record (hidden: u16 [record+32] bit 0, sub_82B45CE8); the cursor cannot rest on
  //    an item whose record +48 object has u16 +20 bit 0 (sub_82B480B8). Records 0..3, record 1 hidden, record 2 refused:
  //    items 0, 1, 2 = records 0, 2, 3, and item 1 is the refused one.
  {
    g_mem.clear();
    const uint32_t list = 0x40200000u, recs = 0x40300000u, state = 0x40400000u;
    put(list + 612, 3), put(list + 760, recs), put(list + 764, 4);
    put(recs + 80 * 1 + 32, 0x00010000u);                                // record 1 hidden
    put(recs + 80 * 2 + 48, state), put(state + 20, 0x00010000u);        // record 2 refused
    put(recs + 80 * 3 + 48, state + 64), put(state + 64 + 20, 0x0000FFFEu);  // record 3: other bits only
    CHECK(ShownRecordUnderTest(list, 1) == recs + 160, "item 1 = record 2, past the hidden record 1");
    CHECK(ShownRecordUnderTest(list, 3) == 0 && ShownRecordUnderTest(list, -1) == 0, "items outside the shown count: none");
    CHECK(!RefusedUnderTest(list, 0), "item 0 (no +48 object) takes the cursor");
    CHECK(RefusedUnderTest(list, 1), "item 1 (record 2) is refused");
    CHECK(!RefusedUnderTest(list, 2), "item 2 (record 3, bit 0 clear) takes the cursor");
  }

  std::printf("menu_scroll_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ",
              g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;  // a planted twin is caught when this is 1 (the proof runs it as expect-fail)
}
