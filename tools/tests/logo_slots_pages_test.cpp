// S112 SLOTS100: host unit of src\logo_slots_pages_core.h (the Universe logo pickers' records, cells and rows; the Threads crowd-sign
// logo pages' page turns, window and label) against models of the game's own code, and static checks of the hooks in
// src\logo_slots_pages.h, their include and the hook moved out of src\logo_slots_cas.h. 0 game runs.
// Build: tools\tests\logo_slots_pages_test.ps1.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "logo_slots_pages_core.h"

namespace lp = wwe2k14::logo_slots::pages;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static std::string Read(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static int Count(const std::string& s, const std::string& w) {
  int n = 0;
  for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++n;
  return n;
}

// ---- Models of the game's pickers (the listings, 20 custom logos).
// sub_828D8930 +0x24C..+0x2A8: cell (v, c) of the grid object, item 3 (top + v) + c, shown below 76, record G + 48 + 480 item.
static bool GridShows(int32_t item) { return item >= 0 && item < 76; }
// sub_828D5518 +0x250..+0x2D4 / sub_828EEEE0 +0x25C..+0x2E0 in mode 1: item 3 top + k - 3, shown `<u 20`, record page + bank + 480 item.
static bool CloneShows(int32_t item) { return uint32_t(item) < 20u; }
// The mode-1 logo child: sub_828D8930 r24 (1, then 2 when [0x8392DC3C] == 0); sub_828D5518 / sub_828EEEE0 (759 when == 1, else 760).
static uint32_t GridChild(uint32_t hd) { return hd == 0 ? 2 : 1; }
static uint32_t CloneChild(uint32_t hd) { return hd == 1 ? 1 : 2; }
// The element tables the draws build on the stack: 758, 764, .. 842 (+1 / +2 for the custom children), one per cell k = 3 v + c.
static uint32_t TableElement(uint32_t k, uint32_t child) { return 758 + 6 * k + child; }
// sub_828D58D0 +0x6C..+0xA8 (and sub_828EF2A0): rows = c / 3 + 1, or c / 3 + 2 when c - 3 (c / 3) != 0.
static uint32_t GameRows(uint32_t c) { return (c - (c / 3) * 3) != 0 ? c / 3 + 2 : c / 3 + 1; }

// ---- A model of the Threads page's page word (sub_833D7170 on the page row; the grid rows turn it the same ways): RIGHT +1, past L2 to
// 0; LEFT -1, below 0 to L2 (+0xC0 / +0xC8, +0x154 / +0x160).
static int32_t GameTurn(int32_t w, int32_t l1, bool left) {
  const int32_t l2 = l1 + 1;
  if (left) return w - 1 < 0 ? l2 : w - 1;
  return w + 1 > l2 ? 0 : w + 1;
}
// sub_833D7A20 / sub_833D82B8 / sub_833D8920 on a logo page: cell k reads table word (w - l1) 16 + k, shown when it is below 20.
static int32_t GameWord(int32_t w, int32_t l1, uint32_t k) { return (w - l1) * 16 + int32_t(k); }
// sub_833D7170 turns the page back on a LEFT on the page row always (+0x98..+0xC8) and on a grid row only when the move left the column
// at cols - 1 (+0x1F4..+0x220); its UP / DOWN searches that follow in the same call (+0x650..+0x6D0, +0x6E0..+0x768) take a logo-page
// cell (row r of the grid, column c) as filled when 16 (w - l1) + cols r + c <u 20, w the page word as it stands then.
static bool GameLeftTurns(uint32_t row, uint32_t col, uint32_t cols) { return row == 0 || col == cols - 1; }
static bool GameCellFilled(int32_t w, int32_t l1, uint32_t cols, uint32_t r, uint32_t c) {
  return uint32_t(16 * (w - l1) + int32_t(cols * r + c)) < 20u;
}
// The text of one hook's body: from REX_HOOK_RAW(fn) to the next REX_HOOK_RAW (or the end).
static std::string HookBody(const std::string& s, const std::string& fn) {
  const size_t at = s.find("REX_HOOK_RAW(" + fn + ")");
  if (at == std::string::npos) return "";
  const size_t end = s.find("REX_HOOK_RAW(", at + 1);
  return s.substr(at, end == std::string::npos ? std::string::npos : end - at);
}
static std::string FnBody(const std::string& s, const std::string& head) {
  const size_t at = s.find(head);
  if (at == std::string::npos) return "";
  // the function's closing line, LF or CRLF (S115 SPLIT: the header is no longer the whole text; a CRLF header made the body run on into its part)
  const size_t lf = s.find("\n}\n", at), crlf = s.find("\n}\r\n", at);
  const size_t end = lf < crlf ? lf : crlf;
  return s.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

struct Ours {
  int32_t w = 0;
  uint32_t q = 0;
};
static void Press(Ours& s, int32_t l1, uint32_t pages, bool left) {
  const int32_t shown = lp::SignPresent(s.w, l1, s.q, left);
  const int32_t w1 = GameTurn(shown, l1, left);
  const lp::SignView v = lp::SignAfter(s.w, shown, w1, l1, s.q, pages);
  s.w = v.page;
  s.q = v.q;
}

int main(int argc, char** argv) {
  const std::string root = argc > 1 ? argv[1] : ".";

  // 1. The pickers' records, cells, children and rows.
  for (const lp::LogoGrid* g : {&lp::kGridPicker, &lp::kPicker2, &lp::kPicker3}) {
    const bool grid = g == &lp::kGridPicker;
    const std::string name = grid ? "grid object" : g == &lp::kPicker2 ? "page 0x82043170" : "page 0x82044F10";
    bool rec_ok = true, cells_ok = true, console_ok = true;
    for (uint32_t k = 0; k < g->in_bank; ++k) rec_ok = rec_ok && lp::RecordAt(*g, 0x40000000u, 0x50000000u, k) == 0x40000000u + g->bank + 480 * k;
    for (uint32_t k = g->in_bank; k < 100; ++k)
      rec_ok = rec_ok && lp::RecordAt(*g, 0x40000000u, 0x50000000u, k) == 0x50000000u + 480 * (k - g->in_bank);
    rec_ok = rec_ok && lp::RecordAt(*g, 0x40000000u, 0, g->in_bank) == 0;
    Check(rec_ok, name + ": records below the bank are the game's (bank + 480 k), the rest side + 480 (k - bank)");
    for (int32_t top = g->top_base; top < g->top_base + 40; ++top) {
      for (uint32_t v = 0; v < 5; ++v)
        for (uint32_t c = 0; c < 3; ++c) {
          const int32_t item = lp::CellItem(*g, top, v, c);
          const int32_t game_item = grid ? 3 * (top + int32_t(v)) + int32_t(c) : 3 * top + int32_t(3 * v + c) - 3;
          cells_ok = cells_ok && item == game_item;
          const bool game = grid ? GridShows(item) : CloneShows(item);
          if (item >= 0 && item < 100) cells_ok = cells_ok && (game != lp::CellNeedsUs(*g, item, 100));  // exactly one of the two
          console_ok = console_ok && !lp::CellNeedsUs(*g, item, 20);
        }
    }
    Check(cells_ok, name + ": cell items as the draw computes them; at 100 every item 0..99 is shown by the game or by us, never both");
    Check(console_ok, name + ": at 20 we show no cell (the game's own draw)");
    bool child_ok = true;
    for (uint32_t hd : {0u, 1u, 2u}) child_ok = child_ok && lp::ModeChild(*g, hd) == (grid ? GridChild(hd) : CloneChild(hd));
    for (uint32_t v = 0; v < 5; ++v)
      for (uint32_t c = 0; c < 3; ++c)
        for (uint32_t ch = 0; ch < 3; ++ch) child_ok = child_ok && lp::CellElement(v, c, ch) == TableElement(3 * v + c, ch);
    Check(child_ok, name + ": the custom child and the element ids are the draw's");
  }
  bool rows_ok = true;
  for (uint32_t c : {13u, 14u, 20u, 76u, 99u, 100u}) rows_ok = rows_ok && lp::GridRows(c) == GameRows(c);
  Check(rows_ok, "rows for 13 / 14 / 20 / 76 / 99 / 100 items as the count setter makes them");
  Check(lp::SideRecords(lp::kGridPicker, 100) == 24 && lp::SideRecords(lp::kPicker2, 100) == 80 && lp::SideRecords(lp::kPicker3, 20) == 0,
        "side records: 24 for the grid object, 80 for a page, none at 20");
  Check(lp::kGridPicker.bank + 480 * 77 == 37008 && lp::kPicker2.bank + 480 * 20 == 46432 && lp::kPicker3.bank + 480 * 20 == 46448,
        "the banks end where the objects' next words start (+37008, +46432, +46448)");

  // 2. The Threads logo pages.
  Check(lp::SignLogoPages(20) == 2 && lp::SignLogoPages(100) == 7 && lp::SignLogoPages(50) == 0 && lp::SignLogoPages(19) == 0,
        "logo pages: 2 at 20, 7 at 100, none for another count");
  Check(lp::SignFirstLogoPage(0) == 1 && lp::SignFirstLogoPage(12) == 1 && lp::SignFirstLogoPage(13) == 2 && lp::SignFirstLogoPage(25) == 3,
        "the first logo page after the catalogue pages (divw: 0 signs -> 1)");
  for (uint32_t n : {20u, 100u}) {
    const uint32_t pages = lp::SignLogoPages(n);
    for (int32_t l1 : {1, 2, 5}) {
      const std::string tag = " (" + std::to_string(n) + " slots, L1 " + std::to_string(l1) + ")";
      // RIGHT from page 0 round to page 0, then LEFT round.
      for (bool left : {false, true}) {
        Ours s;
        std::vector<std::pair<int32_t, uint32_t>> seen;
        std::set<uint32_t> slots;
        bool cells_ok = true, game_ok = true, label_ok = true;
        uint32_t label_expect = 1;
        for (int i = 0; i < l1 + int32_t(pages); ++i) {
          if (s.w >= l1) {
            // what the game draws on the page word it is shown, with our window in its tables
            const uint32_t b = lp::SignWindowBase(s.q, pages);
            game_ok = game_ok && s.w == lp::SignGamePage(s.q, pages, l1) && (s.w == l1 || s.w == l1 + 1);
            for (uint32_t k = 0; k < 16; ++k) {
              const int32_t word = GameWord(s.w, l1, k);
              if (word < 0 || word >= 20) continue;
              const uint32_t slot = b + uint32_t(word);
              cells_ok = cells_ok && slot == 16 * s.q + k;
              if (slot < n) slots.insert(slot);
            }
          }
          const uint32_t shown = lp::SignLabelPage(s.w, l1, s.q);
          const uint32_t want = left ? (i == 0 ? 1 : uint32_t(l1) + pages + 1 - uint32_t(i)) : label_expect;
          label_ok = label_ok && shown == want;
          ++label_expect;
          seen.push_back({s.w, s.q});
          Press(s, l1, pages, left);
        }
        Check(s.w == 0 && s.q == 0, std::string(left ? "LEFT" : "RIGHT") + " goes round every page back to page 0" + tag);
        Check(game_ok, std::string(left ? "LEFT" : "RIGHT") + ": every logo page is shown to the game as L1, the last as L2" + tag);
        Check(cells_ok && slots.size() == n, std::string(left ? "LEFT" : "RIGHT") + ": cell k of logo page q is slot 16 q + k and every slot is on a page" + tag);
        Check(label_ok, std::string(left ? "LEFT" : "RIGHT") + ": the label counts 1.." + std::to_string(l1 + int32_t(pages)) + tag);
      }
      // At 20 the game's own turns are never changed.
      if (n == 20) {
        bool same = true;
        for (int32_t w0 = 0; w0 <= l1 + 1; ++w0)
          for (bool left : {false, true}) {
            const uint32_t q0 = w0 == l1 + 1 ? 1 : 0;
            const int32_t shown = lp::SignPresent(w0, l1, q0, left);
            const int32_t w1 = GameTurn(shown, l1, left);
            same = same && shown == w0 && lp::SignAfter(w0, shown, w1, l1, q0, pages).page == w1;
          }
        Check(same, "at 20 slots no page word is changed before or after the game's post-move" + tag);
      }
    }
  }
  // A LEFT on a middle logo page is shown to the game as L2 only when the game turns the page on it: a LEFT that stays on the page leaves
  // the page word L1, so the UP / DOWN searches of the same call see every cell of the page filled (S112 SLOTS100 review).
  {
    const uint32_t pages = lp::SignLogoPages(100), cols = 8;
    bool turns_ok = true, stay_ok = true, turn_ok = true;
    for (int32_t l1 : {1, 2, 5})
      for (uint32_t q0 = 1; q0 + 1 < pages; ++q0)
        for (uint32_t row = 0; row < 3; ++row)
          for (uint32_t col = 0; col < cols; ++col) {
            const bool turns = GameLeftTurns(row, col, cols);
            turns_ok = turns_ok && lp::SignLeftTurns(row, col, cols) == turns;
            const int32_t shown = lp::SignPresent(l1, l1, q0, lp::SignLeftTurns(row, col, cols));
            if (!turns) {
              stay_ok = stay_ok && shown == l1;
              for (uint32_t r = 0; r < 2; ++r)
                for (uint32_t c = 0; c < cols; ++c) stay_ok = stay_ok && GameCellFilled(shown, l1, cols, r, c);
            } else {
              const lp::SignView v = lp::SignAfter(l1, shown, GameTurn(shown, l1, true), l1, q0, pages);
              turn_ok = turn_ok && shown == l1 + 1 && v.page == l1 && v.q == q0 - 1;
            }
          }
    Check(turns_ok, "a LEFT turns the page on the page row and on a grid row at column cols - 1 only, as the game's post-move");
    Check(stay_ok, "a LEFT that stays on a middle logo page leaves the game L1: its UP / DOWN searches see all 16 cells filled");
    Check(turn_ok, "a LEFT that turns a middle logo page is shown as L2 and lands on the page before (L1)");
  }
  Check(lp::SignLabelText(3, true) == "03" && lp::SignLabelText(10, true) == "10" && lp::SignLabelText(9, false) == "9",
        "the label text: a leading 0 for the page while it is 9 or less, none for the page count");

  // 3. Static checks of the hooks and their include.
  // S115 SPLIT: the hooks live in <stem>.hooks.cpp (tools/compile/hook_units.py); a module's text is the header + its part
  const std::string hooks = Read(root + "\\src\\logo_slots_pages.h") + Read(root + "\\src\\logo_slots_pages.hooks.cpp");
  bool all = !hooks.empty();
  for (const char* fn : {"sub_828DF2D0", "sub_828DF430", "sub_828DE0C8", "sub_828D8930", "sub_828DBE08", "sub_828D51A8", "sub_828D58D0",
                         "sub_828D5518", "sub_828EFA70", "sub_828EEB68", "sub_828EF2A0", "sub_828EEEE0", "sub_833D8CA8", "sub_833D7078",
                         "sub_833D7170", "sub_833D6D18"}) {
    const std::string h = std::string("REX_HOOK_RAW(") + fn + ")";
    const std::string orig = std::string("__imp__") + fn + "(ctx, base)";
    all = all && Count(hooks, h) == 1 && Count(hooks, orig) >= 1;
  }
  Check(all, "16 hooks, each once, each calling the game's function");
  Check(Count(hooks, "Wide()") >= 16, "every hook asks Wide() (Count() > 20) before it does anything of its own");
  // The pages' constructors run the count setter and the draw themselves when the item holds a custom logo (sub_828DBE08 +0x338..+0x3EC,
  // sub_828EFA70 +0x2C0..+0x374), before the side block exists: after them the count and rows of Count() items and the cells past the bank.
  const std::string made = FnBody(hooks, "inline void PageMade(");
  bool ctor_ok = Count(made, "MakeRecords(") == 1 && Count(made, "KeyCustom(") == 1 && Count(made, "CountCustom(") == 1 &&
                 Count(made, "DrawPastBank(") == 1 && made.find("MakeRecords(") < made.find("CountCustom(") &&
                 made.find("CountCustom(") < made.find("DrawPastBank(");
  for (const char* fn : {"sub_828DBE08", "sub_828EFA70"}) {
    const std::string b = HookBody(hooks, fn);
    ctor_ok = ctor_ok && Count(b, "PageMade(") == 1 && b.find("__imp__" + std::string(fn)) < b.find("PageMade(");
  }
  Check(ctor_ok, "the pages' constructor hooks make, key, count and draw the side records after the game's constructor (PageMade)");
  // The select-screen cache's builder reads slot [+40] of the blob with no bound: a slot at or past Count() answers 0 (no picture).
  const std::string cache = HookBody(hooks, "sub_834165E0");
  Check(Count(cache, "+ 40") == 1 && Count(cache, ">= wwe2k14::logo_slots::Count()") == 1 && Count(cache, "ctx.r3.u64 = 0") == 1 &&
            Count(cache, "SKIP-ORIGINAL") == 1 && Count(cache, "__imp__sub_834165E0(ctx, base)") == 1 &&
            cache.find("ctx.r3.u64 = 0") < cache.find("__imp__sub_834165E0(ctx, base)"),
        "the select-screen cache's builder answers 0 for a slot at or past Count() and runs the game's function for the rest");
  Check(Count(HookBody(hooks, "sub_833D7170"), "SignLeftTurns(") == 1, "the Threads post-move hook asks SignLeftTurns before it shows a LEFT as L2");
  const std::string cas = Read(root + "\\src\\logo_slots_cas.h") + Read(root + "\\src\\logo_slots_cas.hooks.cpp");
  Check(!cas.empty() && Count(cas, "REX_HOOK_RAW(sub_833D8CA8)") == 0 && Count(cas, "__imp__sub_833D8CA8") == 0,
        "the crowd-sign constructor's hook moved out of logo_slots_cas.h (one hook per function)");
  const std::string app = Read(root + "\\CMakeLists.txt");
  Check(app.find("src/logo_slots_pages.hooks.cpp") != std::string::npos, "its part (src/logo_slots_pages.hooks.cpp) is a unit of the game (S115 S3)");

  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
