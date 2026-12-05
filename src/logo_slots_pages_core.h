// wwe2k14 - S112 SLOTS100 (docs\research\s112\SLOTS100.md): the pure part of the last two places a custom logo stopped at 20 slots
// (LOGOREST rows 2 and 4): the Universe logo pickers and the Superstar Threads crowd-sign logo pages. No rex, no guest memory: the
// hooks in src\logo_slots_pages.h read the game's words and hand them here. Host unit: tools\tests\logo_slots_pages_test.cpp.
//
// The Universe pickers. Three page classes show a 3-column, 5-row window of logo cells: the WWE / CUSTOM / CUSTOM LOGO grid (grid object
// vtable 0x820439F4, ctor sub_828DF2D0, the page vt 0x82043968) and two clones (vtable 0x82043170, ctor sub_828DBE08; vtable 0x82044F10,
// ctor sub_828EFA70). Each cell's logo element points (+168) at a 480-byte picture record (vtable 0x8206A7B8) that holds the logo's
// texture pair; the custom logos' records are a fixed bank inside the object (20 records in the clones, the shared 77 in the grid
// object), the item count is set to 20 for the CUSTOM mode, and the draw shows a custom cell only while its item is below the bank
// (`<u 20`, the grid object `< 76`). At N slots the records of items past the bank live in one side block per object.
//
// The Threads crowd-sign page (vtable 0x821BD748, ctor sub_833D8CA8): after its catalogue pages (12 signs a page) come two logo pages of
// 16 cells, page L1 = cell k -> slot k and L2 = cell k -> slot 16 + k, read from three 20-word tables by slot (+964 texture, +1044 TGA,
// +1124 header byte) and shown while the slot is below 20. At N slots the logo pages become (N - 4) / 16 + 1 (100 -> 7, 20 -> 2): every
// logo page but the last is shown to the game as L1 and the last as L2, and the three tables hold a 20-slot window of the logos (base
// 16 x min(q, P - 2) for logo page q of P), so every reader the game compiled for L1 / L2 reads the right logos.
#pragma once

#include <cstdint>
#include <string>

namespace wwe2k14::logo_slots::pages {

// ---- The Universe logo pickers

inline constexpr uint32_t kRecordBytes = 480;  // one picture record (sub_82BC2F80 constructs, sub_82BC2260 ends, sub_82BC1928 keys it)
inline constexpr uint32_t kFirstLogoElement = 758, kElementRow = 18, kElementCol = 6;  // logo of cell (v, c) = 758 + 18 v + 6 c + mode
inline constexpr uint32_t kWindowRows = 5, kColumns = 3;
inline constexpr uint32_t kCursorTextElement = 737, kCustomLogoText = 27640;  // the grid object's cursor caption in the CUSTOM mode
inline constexpr uint32_t kHdWord = 0x8392DC3C;                              // picks the mode-1 logo child (sub_828D8930 +0x1F8..+0x220)
inline constexpr uint32_t kCustomMode = 1;
inline constexpr uint32_t kGridCursorCol = 37488, kGridCursorRow = 37492;  // the grid object's copy of the cursor (sub_828D8870)

struct LogoGrid {
  uint32_t layout;    // the layout whose elements the draw sets
  uint32_t mode;      // 0 = the WWE logos, 1 = the custom ones
  uint32_t top;       // the window's first row
  int32_t top_base;   // the first row's number (item = 3 (top - top_base + v) + c)
  uint32_t count;     // the item count (20 in the custom mode)
  uint32_t bank;      // the custom logos' records: item k at bank + 480 k
  uint32_t in_bank;   // the items whose record is inside the object (the draw's own bound)
  uint32_t rows;      // the rows word the count setter writes (0: none)
  uint32_t window;    // the visible-rows word it writes when the rows are 5 or fewer (0: none)
  uint32_t list_rows; // the input mixin's row count word, rows + 1 (0: none)
  bool hd_is_one;     // the mode-1 child: +1 when [kHdWord] == 1 (else +2); false: +1 when [kHdWord] != 0
};
// The grid object (vtable 0x820439F4): fill sub_828DE0C8, draw sub_828D8930 (item < 76; records at +48, the custom ones items 0..19).
inline constexpr LogoGrid kGridPicker{4, 37508, 37500, 0, 37496, 48, 76, 0, 0, 0, false};
// The clones: count setters sub_828D58D0 / sub_828EF2A0, draws sub_828D5518 / sub_828EEEE0 (custom items `<u 20`).
inline constexpr LogoGrid kPicker2{308, 46432, 46436, 1, 46444, 36832, 20, 46440, 46456, 52, true};
inline constexpr LogoGrid kPicker3{328, 46448, 46452, 1, 46460, 36848, 20, 46456, 46472, 52, true};

inline uint32_t SideRecords(const LogoGrid& g, uint32_t slots) { return slots > g.in_bank ? slots - g.in_bank : 0; }
// Item k's record: in the object below in_bank, else in the side block (0 when there is none).
inline uint32_t RecordAt(const LogoGrid& g, uint32_t obj, uint32_t side, uint32_t k) {
  if (k < g.in_bank) return obj + g.bank + kRecordBytes * k;
  return side ? side + kRecordBytes * (k - g.in_bank) : 0u;
}
inline int32_t CellItem(const LogoGrid& g, int32_t top, uint32_t v, uint32_t c) {
  return int32_t(kColumns) * (top - g.top_base + int32_t(v)) + int32_t(c);
}
inline uint32_t ModeChild(const LogoGrid& g, uint32_t hd) {
  return g.hd_is_one ? (hd == 1 ? 1u : 2u) : (hd != 0 ? 1u : 2u);
}
inline uint32_t CellElement(uint32_t v, uint32_t c, uint32_t child) {
  return kFirstLogoElement + kElementRow * v + kElementCol * c + child;
}
// The cells the game's draw left blank in the custom mode that hold a logo item: item at or past in_bank, below the count.
inline bool CellNeedsUs(const LogoGrid& g, int32_t item, uint32_t count) {
  return item >= int32_t(g.in_bank) && item < int32_t(count);
}
// The count setter's rows for c items (sub_828D58D0 +0x6C..+0xA8): c / 3 + 1, one more when c is not a multiple of 3.
inline uint32_t GridRows(uint32_t c) { return c / kColumns + 1 + (c % kColumns ? 1u : 0u); }

// ---- The Threads crowd-sign logo pages

inline constexpr uint32_t kSignTex = 964, kSignTga = 1044, kSignHeader = 1124, kSignWords = 20, kSignCells = 16;
inline constexpr uint32_t kSignPage = 936, kSignCount = 948, kSignLabelPage = 940, kSignLabelPages = 944;
inline constexpr uint32_t kSignsPerPage = 12;
// The input mixin is at page + 28: its pad index +12 and pressed mask +56 pick the LEFT bit from the table sub_833D7170 tests before it
// turns the page back (+0xA8 / +0x1E8: [0x8200F51C + 16 pad] & mask).
inline constexpr uint32_t kSignPad = 28 + 12, kSignPressed = 28 + 56, kSignBackTable = 0x8200F51C;

// The first logo page: the catalogue pages are 0 .. (count - 1) / 12 (signed, as the game's divw), L1 the next.
inline int32_t SignFirstLogoPage(uint32_t sign_count) { return (int32_t(sign_count) - 1) / int32_t(kSignsPerPage) + 1; }
// The logo pages at n slots: 16 a page and 4 on the last, as the game's 2 pages show 20 (0 = a count this shape cannot take).
inline uint32_t SignLogoPages(uint32_t n) {
  if (n < kSignWords || (n - (kSignWords - kSignCells)) % kSignCells) return 0;
  return (n - (kSignWords - kSignCells)) / kSignCells + 1;
}
// The first slot of the 20-slot window the tables hold for logo page q of pages.
inline uint32_t SignWindowBase(uint32_t q, uint32_t pages) { return kSignCells * (q + 2 < pages ? q : pages - 2); }
// The page word the game is shown for logo page q: L1 for every page but the last, which is L2.
inline int32_t SignGamePage(uint32_t q, uint32_t pages, int32_t l1) { return q + 1 < pages ? l1 : l1 + 1; }

// The mixin's row (page + 48, 0 = the page row), column (page + 64) and column count (page + 1212, 8 on a logo page) as sub_833D7170 reads
// them: a LEFT turns the page back on the page row always (+0x98..+0xC8) and on a grid row only when the move left the column at
// cols - 1 (+0x1F4..+0x220); any other LEFT stays on the page, and the UP / DOWN searches after it in the same call (+0x650, +0x6E0)
// read the cells of the page word as it stands.
inline constexpr uint32_t kSignRow = 28 + 20, kSignCol = 28 + 36, kSignCols = 28 + 1184;
inline bool SignLeftTurns(uint32_t row, uint32_t col, uint32_t cols) { return row == 0 || col + 1 == cols; }
// Before the page's post-move (sub_833D7170): a LEFT that turns the page (SignLeftTurns) on a logo page shown as L1 that is not the first
// shows the game L2, so the game's own L2 -> L1 turn (its cursor rules included) is what runs. A LEFT that stays on the page is not
// shown as L2: the UP / DOWN searches of the same call would read the page's cells as L2's (only 4 filled).
inline int32_t SignPresent(int32_t w0, int32_t l1, uint32_t q0, bool left) { return w0 == l1 && q0 > 0 && left ? l1 + 1 : w0; }

struct SignView {
  int32_t page;  // the page word to keep
  uint32_t q;    // the logo page shown (0 on a catalogue page)
};
// After it: the game moved the page word from `shown` to `w1` (w0 = the word before SignPresent, q0 = the logo page then).
inline SignView SignAfter(int32_t w0, int32_t shown, int32_t w1, int32_t l1, uint32_t q0, uint32_t pages) {
  const int32_t l2 = l1 + 1;
  if (shown != w0) {  // a LEFT shown as L2
    if (w1 == l2) return {l1, q0};
    if (w1 == l1) return {l1, q0 - 1};
    return {w1, 0};
  }
  if (w1 == l2) {
    if (w0 != l1) return {l2, pages - 1};  // the backward wrap from page 0
    const uint32_t q = q0 + 1;            // forward from a page shown as L1
    return {SignGamePage(q, pages, l1), q};
  }
  if (w1 == l1) {
    if (w0 == l1) return {l1, q0};
    if (w0 == l2) return {l1, pages - 2};  // back from the last logo page
    return {l1, 0};                         // forward from the last catalogue page
  }
  return {w1, 0};
}
// The page label (sub_833D6D18 +0x28..+0x68 and +0x98..+0xB8): "page / pages", the page with a leading 0 while it is 9 or less.
inline uint32_t SignLabelPage(int32_t w, int32_t l1, uint32_t q) { return uint32_t((w >= l1 ? l1 + int32_t(q) : w) + 1); }
inline uint32_t SignLabelPages(int32_t l1, uint32_t pages) { return uint32_t(l1) + pages; }
inline std::string SignLabelText(uint32_t value, bool pad) { return (pad && value <= 9 ? "0" : "") + std::to_string(value); }

}  // namespace wwe2k14::logo_slots::pages
