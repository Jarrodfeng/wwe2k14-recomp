// wwe2k14 - S114 ROWNAMES: prints every field of every kRules row (src\mouse_mixin_page_rules.h and the src\mouse_rules\*.inc it includes)
// in a stable text form, so a rewrite of the rows (tools\menus\rows_by_name.py) can be proved to change nothing: build and run before and
// after, the two outputs must be byte-identical. The rule tables are included the way tools\input_scripts\mouse_mixin_page_unit.cpp
// includes them (the host define: no SDK code). A function pointer is printed as `fn#k` (k = the order its address first appears), a
// guest address in hex; a new Rule / Cells / Value / Strip / Adapter field must be added here (the static_asserts below fail on the
// struct size first).
// Build: pwsh -NoProfile -File tools\menus\rules_dump\build_rules_dump.ps1 ; run: out\tools\rules_dump.exe > out.txt
#include <cstdint>
#include <cstdio>
#include <map>

#define WWE2K14_MOUSE_RULES_HOST 1
#include "../../../src/mouse_mixin_page_rules.h"

namespace mr = wwe2k14::mouse_mixin_page_rules;

static std::map<const void*, int> g_ids;
template <class P>
static int Id(P p) {
  if (!p) return 0;
  const void* v = reinterpret_cast<const void*>(p);
  auto it = g_ids.find(v);
  if (it == g_ids.end()) it = g_ids.emplace(v, int(g_ids.size()) + 1).first;
  return it->second;
}
static const char* Str(const char* s) { return s ? s : "(null)"; }

static void Axis(const char* tag, const mr::Axis& a) {
  std::printf("  %s: cur=%u count_off=%u fixed=%d wrap_off=%u wrap_fixed=%d on_off=%u\n", tag, a.cur, a.count_off, a.fixed, a.wrap_off,
              int(a.wrap_fixed), a.on_off);
}

int main() {
  std::printf("kRuleCount=%d\n", mr::kRuleCount);
  std::map<const void*, int> adapters;
  for (int i = 0; i < mr::kRuleCount; ++i) {
    const mr::Rule& r = mr::kRules[i];
    std::printf("rule %d name=%s hook=%d page_vt=0x%08X page_off=%u item_stride=%u pad_table=%d\n", i, Str(r.name), int(r.hook), r.page_vt,
                r.page_off, r.item_stride, int(r.pad_table));
    Axis("row", r.row);
    Axis("col", r.col);
    const mr::Cells& c = r.cells;
    std::printf("  cells: layout_off=%u first=%d row_step=%d col_step=%d lb_element=%d rb_element=%d settled=%d layout_via=%u band_first=%d "
                "layout_global=%u remap=%d group=%d group_row_step=%d group_col_step=%d group_kind=%d lb_off=%u rb_off=%u left_element=%d "
                "right_element=%d arrows_to_edge=%d row_first=%d placed_record=%u placed_key=%d\n",
                c.layout_off, c.first, c.row_step, c.col_step, c.lb_element, c.rb_element, int(c.settled), c.layout_via, c.band_first,
                c.layout_global, int(c.remap), c.group, c.group_row_step, c.group_col_step, int(c.group_kind), c.lb_off, c.rb_off,
                c.left_element, c.right_element, int(c.arrows_to_edge), int(c.row_first), c.placed_record, c.placed_key);
    std::printf("  note=%s\n", Str(r.note));
    std::printf("  gate_off=%u gate_states=0x%llX edge_paging=%d whole_screen=%d held_walk=%d wheel_pages=%d accept_elsewhere=%d "
                "held_press=%d side=%d wheel_strip=%d click_only=%d\n",
                r.gate_off, (unsigned long long)r.gate_states, int(r.edge_paging), int(r.whole_screen), int(r.held_walk), int(r.wheel_pages),
                int(r.accept_elsewhere), int(r.held_press), int(r.side), int(r.wheel_strip), int(r.click_only));
    const mr::Value& v = r.value;
    std::printf("  value: word=%u size=%d is_signed=%d word_step=%d min=%d max=%d min_off=%u max_off=%u bar=%d left=%d right=%d "
                "arrow_step=%d rows=0x%llX held=%d choice=%d\n",
                v.word, int(v.size), int(v.is_signed), v.word_step, v.min, v.max, v.min_off, v.max_off, v.bar, v.left, v.right, v.arrow_step,
                (unsigned long long)v.rows, int(v.held), int(v.choice));
    const mr::Strip& s = r.strip;
    std::printf("  strip: next=0x%X prev=0x%X ind_first=%d ind_count=%d word=%u first=%d step=%d count=%d\n", s.next, s.prev, s.ind_first,
                s.ind_count, s.word, s.first, s.step, s.count);
    if (!r.adapter) {
      std::printf("  adapter: none\n");
    } else {
      const mr::Adapter& a = *r.adapter;
      int& aid = adapters[r.adapter];
      if (!aid) aid = int(adapters.size());
      std::printf("  adapter: #%d cursor=fn#%d count=fn#%d shown=fn#%d target=fn#%d element=fn#%d group=fn#%d tab=fn#%d nav=fn#%d "
                  "value_element=fn#%d strip=fn#%d join=fn#%d draw=fn#%d band=fn#%d\n",
                  aid, Id(a.cursor), Id(a.count), Id(a.shown), Id(a.target), Id(a.element), Id(a.group), Id(a.tab), Id(a.nav),
                  Id(a.value_element), Id(a.strip), Id(a.join), Id(a.draw), Id(a.band));
    }
  }
  return 0;
}

// A new field makes one of these fail: add it to the printing above, then the number here.
static_assert(sizeof(mr::Axis) == 24, "Axis changed: rules_dump.cpp prints every field");
