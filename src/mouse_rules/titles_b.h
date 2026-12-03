// titles_b: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 TOURNEY (docs\research\s114\TOURNEY.md): the Tournament bracket pages and the created-title row popup.
//
// The bracket (tournament object T; its draw sub_828A79A8 / sub_828A6748): T+16 is the tournament data D; the current bracket
// record is R = D + 1684 x [D + 20208] (u16, 0..11; sub_82834FA8). R+4 (u16) is the size (4 / 8 / 16 entrants), R+6 (u16) the
// round being played (0 = the 16-entrant round, 1 = 8, 2 = 4, 3 = 2), R+10 (u8) the type (0..2; sub_828A3D58). The layout is the
// front-end layout [[0x839294B4] + 128] (sub_828A61C8 +58).
// A cell is an entrant's FRAME (KingWaku / Gold_waku ...), which sub_828A6748 draws for every entrant (+F3C..+1078: recoloured,
// never hidden). Not the select_* highlight elements (table word +36 / +40): +3B0 hides those for every entrant and +42C shows the
// highlighted one alone, so only the current cell would have a box (S114 TOURNEY review). The frame is child c of group g
// (sub_823BE9A0): g = sub_828A5C48(type, size class, round, slot) (type 0: one group per entrant from a table by size class and
// round; types 1 / 2: one group for the whole bracket); c = the row word +28 of the 44-byte row (3 x type + size class) of table
// 0x8203DF28 (+32 for the second half of a 16 bracket), plus, for types 1 / 2, the slot's offset in the group (the earlier rounds'
// slots + the slot).
//  - 9918, the match pick (page 0x8203E658, mixin +28, T at page +352; its ctor sub_828AA030 sets T+15880 = 1): the mixin's row
//    over sub_828A5818(T) rows and column over sub_828A5948(T) columns pick the MATCH rows x col + row (col alone with no rows); its
//    two entrants are highlighted. Each entrant is a cell here (screen row k = entrant k % 2 of match row k / 2), both aim the match.
//  - 9923, the entrant pick (page 0x8203E790, mixin +28, T at page +8560; its ctor sub_828AB5F8 sets T+15880 = 0): row / column
//    pick the ENTRANT rows x col + row.
// Unit: tools\input_scripts\mouse_titles_b_unit.cpp.
namespace wwe2k14::mouse_mixin_page_rules::titles_b_rules {

inline constexpr uint32_t kMatchPickVt = 0x8203E658;  // 9918 (sub_828AA030 +4C)
inline constexpr uint32_t kSeatPickVt = 0x8203E790;   // 9923 (sub_828AB5F8 +50)
inline constexpr uint32_t kMatchPickT = 352;           // page word: the tournament object (sub_828AA030 +20)
inline constexpr uint32_t kSeatPickT = 8560;           // page word: the tournament object (sub_828AB5F8 +98)
inline constexpr uint32_t kMatchPickState = 368;       // page word: the page state; the move gate sub_828A9DC8 opens in state 6
inline constexpr uint32_t kBracketLayoutHolder = 0x839294B4, kBracketLayoutOff = 128;  // sub_828A61C8 +58
inline constexpr uint32_t kTData = 16, kTMatchFlag = 15880;
inline constexpr uint32_t kDIndex = 20208, kRecordBytes = 1684, kRecords = 12;  // sub_82834FA8
inline constexpr uint32_t kRowTable = 0x8203DF28, kRowBytes = 44;               // sub_828A6748 +634 / +F3C (0x8203E0C0 - 408 / - 380)
inline constexpr uint32_t kRowFrame = 28, kRowFrameB = 32;                      // the frame child; a 16 bracket's second half (+F5C..+FA8)
inline constexpr int kRoundSlots[5] = {16, 8, 4, 2, 2};                          // sub_828A6748 +198..+1B4

// sub_828A5C48, type 0: the group of each entrant slot, one table per (size class, round).
struct SlotGroups {
  int size_class, round;
  uint32_t table;
  int slots;
};
inline constexpr SlotGroups kType0Groups[] = {
    {2, 0, 0x8203DB90, 16}, {2, 1, 0x8203DBD0, 8}, {2, 2, 0x8203DBF0, 4}, {2, 3, 0x8203DC00, 2}, {1, 1, 0x8203DC08, 8},
    {1, 2, 0x8203DC28, 4},  {1, 3, 0x8203DC38, 2}, {0, 2, 0x8203DC40, 4}, {0, 3, 0x8203DC50, 2}};

inline int S32(uint32_t w) { return int(int32_t(w)); }

struct Bracket {
  bool ok = false;
  int size = 0, round = 0, type = 0;
  bool match_pick = false;  // T+15880 != 0
};
// The current bracket record of tournament object t (sub_828A3248 -> sub_82834FA8; sub_828A3D58).
inline Bracket BracketOf(Reader rd, uint32_t t) {
  Bracket b;
  if (!t) return b;
  const uint32_t d = rd(t + kTData);
  if (!d) return b;
  const int idx = int(int16_t(uint16_t(rd(d + kDIndex) >> 16)));
  if (idx < 0 || idx >= int(kRecords)) return b;
  const uint32_t r = d + kRecordBytes * uint32_t(idx);
  const uint32_t w4 = rd(r + 4), w8 = rd(r + 8);
  b.size = int(w4 >> 16), b.round = int(w4 & 0xFFFF), b.type = int((w8 >> 8) & 0xFF);
  b.match_pick = rd(t + kTMatchFlag) != 0;
  b.ok = true;
  return b;
}
// sub_82834E68: the size class (4 -> 0, 8 -> 1, 16 -> 2, else 3).
inline int SizeClass(int size) { return size == 4 ? 0 : size == 8 ? 1 : size == 16 ? 2 : 3; }
// sub_828A5818: the cursor's row count.
inline int Rows(const Bracket& b) {
  if (!b.ok) return 0;
  const int q = b.round;
  if (b.match_pick) {
    if (b.size == 16) return q == 0 ? 4 : q == 1 ? 2 : 0;
    return q == 0 ? 8 : q == 1 ? 4 : q == 2 ? 2 : 0;
  }
  if (b.size == 16) return q == 0 ? 8 : q == 1 ? 4 : q == 2 ? 2 : 0;
  return q == 0 ? 16 : q == 1 ? 8 : q == 2 ? 4 : 0;
}
inline bool Drawable(const Bracket& b) {
  return b.ok && SizeClass(b.size) != 3 && b.type >= 0 && b.type <= 2 && b.round >= 0 && b.round <= 4;
}
// The group of entrant slot s of the current round (sub_828A5C48), -1 = none.
inline int EntrantGroup(Reader rd, const Bracket& b, int s) {
  if (!Drawable(b) || s < 0) return -1;
  const int sc = SizeClass(b.size);
  if (b.type == 1) return sc == 0 ? 87 : sc == 1 ? 89 : 92;
  if (b.type == 2) return sc == 0 ? 90 : sc == 1 ? 93 : -1;
  for (const SlotGroups& t : kType0Groups)
    if (t.size_class == sc && t.round == b.round) return s < t.slots ? S32(rd(t.table + 4u * uint32_t(s))) : -1;
  return -1;
}
// The child of that group that is the entrant's frame (sub_828A6748 +F3C..+FF0; the offset of +18C..+320), -1 = none.
inline int EntrantFrame(Reader rd, const Bracket& b, int s) {
  if (!Drawable(b) || s < 0) return -1;
  const int sc = SizeClass(b.size);
  const uint32_t row = kRowTable + kRowBytes * uint32_t(3 * b.type + sc);
  int c = S32(rd(row + kRowFrame));
  if (c < 0) return -1;
  if (b.type == 0) return c;  // one group per entrant: no offset
  const int half = kRoundSlots[b.round] / 2;
  if (sc == 2 && half > 0 && s >= half && S32(rd(row + kRowFrameB)) >= 0) c = S32(rd(row + kRowFrameB));
  int off = sc == 2 && half > 0 ? s % half : s;
  for (int q = sc == 0 ? 2 : sc == 1 ? 1 : 0; q < b.round; ++q) off += sc == 2 ? kRoundSlots[q] / 2 : kRoundSlots[q];
  return c + off;
}

// 9918 (the match pick): obj = the mixin (page + 28).
inline uint32_t MatchT(Reader rd, uint32_t page) { return rd(page + kMatchPickT); }
inline int MatchRows(Reader rd, uint32_t obj) { return Rows(BracketOf(rd, MatchT(rd, obj - 28))); }
inline int MatchCount(Reader rd, const Rule&, uint32_t obj, bool col) {
  if (col) return S32(rd(obj + kMCols));
  const int n = MatchRows(rd, obj), cur = S32(rd(obj + kMRow));
  return n > 0 ? n : (cur + 1 > 1 ? cur + 1 : 1);  // no rows: the row stays where it is (sub_828AA528 sets none)
}
inline int MatchShown(Reader rd, const Rule&, uint32_t obj, bool col) {
  if (col) return S32(rd(obj + kMCols));
  const int n = MatchRows(rd, obj);
  return n > 0 ? 2 * n : 2;  // two entrants a match
}
inline int MatchTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  return MatchRows(rd, obj) > 0 ? row / 2 : S32(rd(obj + kMRow));
}
inline int MatchSlot(const Bracket& b, int col, int row) {
  const int n = Rows(b);
  return 2 * (n > 0 ? n * col + row / 2 : col) + (row & 1);
}
inline int MatchElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const Bracket b = BracketOf(rd, MatchT(rd, page));
  return EntrantFrame(rd, b, MatchSlot(b, col, row));
}
inline int MatchGroup(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const Bracket b = BracketOf(rd, MatchT(rd, page));
  return EntrantGroup(rd, b, MatchSlot(b, col, row));
}
inline constexpr Adapter kMatchAdapter{.count = &MatchCount, .shown = &MatchShown, .target = &MatchTarget, .element = &MatchElement,
    .group = &MatchGroup};

// 9923 (the entrant pick).
inline int SeatSlot(const Bracket& b, int col, int row) {
  const int n = Rows(b);
  return n > 0 ? n * col + row : col;
}
inline int SeatElement(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const Bracket b = BracketOf(rd, rd(page + kSeatPickT));
  return EntrantFrame(rd, b, SeatSlot(b, col, row));
}
inline int SeatGroup(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const Bracket b = BracketOf(rd, rd(page + kSeatPickT));
  return EntrantGroup(rd, b, SeatSlot(b, col, row));
}
inline constexpr Adapter kSeatAdapter{.element = &SeatElement, .group = &SeatGroup};

// The created-title row popup (EDIT / COPY / DELETE; object 0x8203DB30, mixin 0x8203DA58 at +28, ctor sub_828A09C0: 3 rows, wrap):
// row k is the text line 24 + k of the title panel's layout [[page + 272] + 16] (sub_8289E918 colours from 24, panel +1716 = 24 + row).
inline constexpr uint32_t kRowPopupVt = 0x8203DB30;

}  // namespace wwe2k14::mouse_mixin_page_rules::titles_b_rules
