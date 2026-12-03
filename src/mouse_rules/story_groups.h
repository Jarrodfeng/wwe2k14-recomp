// story_groups: the Create-a-Story pages whose cells are children of a layout group / record node the game finds at run time (S114
// STORYREST, docs\research\s114\STORYREST.md). Each page answers only `Adapter::group` for the core's group form (Cells::group >= 0,
// src\mouse_mixin_page_rules.h GroupChildIndex): the cell's element is then the game's own child lookup (sub_82A1A2E8 for a record
// node, sub_823BE9A0 / sub_82A1BAC8 for the group table), read from words that do not move with the cursor. This replaces the
// story lanes' "recorded highlight [O+312] - cursor [O+48] + k" adapters, which read one row off while the game had moved the cursor
// but not yet redrawn (MS_STORY_C / MS_STORY_D reviews). Plus the 12290 row page's element adapter (its elements are page words).
// Pure: the host units compile it (included by story_b.h / story_c.h / story_d.h).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_rules_story_groups {

namespace mr = ::wwe2k14::mouse_mixin_page_rules;

// Story object words (story base ctor sub_82A1AA28): the layout X (sub_82A1C248), the page's record key (sub_82A6F140 / sub_82A84760
// +3EC: sub_823BF640(X, [O+288])). No adapter here reads the highlight slot [O+312] (sub_82A1B948): it moves with the cursor.
constexpr uint32_t kLayout = 280, kRecordKey = 288;
constexpr uint32_t kElemRecord = 140;  // an element's record node: sub_82A1BB48 reads [element + 140]

inline int32_t S(uint32_t w) { return int32_t(w); }

// The layout of story page O; 0 when none or when it has the id remap ([X+40] and [X+48]: the element numbers below would be keys
// sub_82411690 resolves; not modelled, as the S111 refusal).
inline uint32_t Layout(mr::Reader rd, uint32_t page) {
  const uint32_t X = page ? rd(page + kLayout) : 0;
  return X && !(rd(X + mr::kLayById) && rd(X + mr::kLayRemap)) ? X : 0;
}
// sub_823BF640: record node `key` of X (by the id word +0 when [X+40] is set, else records + 124 key), 0 = none.
inline uint32_t RecordAt(mr::Reader rd, uint32_t X, int32_t key) {
  const uint32_t arr = X ? rd(X + mr::kLayRecords) : 0;
  if (!arr) return 0;
  const int32_t n = S(rd(X + mr::kLayRecordCount));
  if (rd(X + mr::kLayById)) {
    for (int32_t k = 0; k < n && k < 4096; ++k)
      if (S(rd(arr + mr::kLayRecordStride * uint32_t(k))) == key) return arr + mr::kLayRecordStride * uint32_t(k);
    return 0;
  }
  return key >= 0 && key < n ? arr + mr::kLayRecordStride * uint32_t(key) : 0;
}
// sub_82A1A360 / sub_82A1BB48: the key of record node `node` = (node - record 0) / 124; -1 = none.
inline int32_t NodeKey(mr::Reader rd, uint32_t X, uint32_t node) {
  const uint32_t r0 = RecordAt(rd, X, 0);
  if (!r0 || !node || node < r0 || (node - r0) % mr::kLayRecordStride) return -1;
  return S((node - r0) / mr::kLayRecordStride);
}
// Element number n's pointer (sub_823BF6B8 on a layout without the remap: [X+8] + 192 n, n < [X+24]); 0 = none.
inline uint32_t ElemPtr(mr::Reader rd, uint32_t X, int32_t n) {
  const uint32_t arr = X ? rd(X + mr::kLayElems) : 0;
  return arr && n >= 0 && n < S(rd(X + mr::kLayElemCount)) ? arr + mr::kLayElemStride * uint32_t(n) : 0;
}
// The record node of child c of record node `node`: that child element's +140 word, [[node+100] + 192 c + 140]; 0 = none.
inline uint32_t ChildRecord(mr::Reader rd, uint32_t node, int32_t c) {
  const uint32_t kids = node ? rd(node + mr::kNodeChildren) : 0;
  return kids && c >= 0 ? rd(kids + mr::kLayElemStride * uint32_t(c) + kElemRecord) : 0;
}
// The 12271 scene editors' record: the record of child c of the record of element n (sub_82A738F0 +40..+50: n 1993, c 24).
inline int32_t SceneKey(mr::Reader rd, uint32_t page, int32_t n, int32_t c) {
  const uint32_t X = Layout(rd, page);
  const uint32_t e = ElemPtr(rd, X, n);
  return e ? NodeKey(rd, X, ChildRecord(rd, rd(e + kElemRecord), c)) : -1;
}

// ---- 12271 scene editor (record form: Cells::group_kind = kGroupRecord).
// 0x8205C038 scene menu (sub_82A738F0 +40..+190): rows 0..4 = children 0..4 of the record of child 24 of element 1993's record.
inline int SceneMenuGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) { return SceneKey(rd, page, 1993, 24); }
// 0x8205BBF8 scene list (sub_82A740E0 +38..+248): row k = child 62 + k of the record of child 23 of element 1993's record.
inline int SceneListGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) { return SceneKey(rd, page, 1993, 23); }
// 0x8205C4E0 five-row menu (sub_82A7AD20 +64..+D4): row k = child 8 + k of the record of child 17 of element 1980's record.
inline int SceneRowsGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) { return SceneKey(rd, page, 1980, 17); }
// 0x8205C648 two-column pair, the moment type page (sub_82A7B0B0 +3C..+2C8): the record of child 16 of element 1980's record; column
// c = the tile picture, child 1 + c (the cell: Cells::first 1, col_step 1), joined with its label, child 5 + c (S114 STORYMISS: column
// 0 colours children 1 / 3 and records child 5 at +2B8, column 1 children 2 / 4 and child 6; the left tile is SCENE, text 22036).
inline int ScenePairGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) { return SceneKey(rd, page, 1980, 16); }
constexpr int kPairLabel = 5;
inline int ScenePairLabel(mr::Reader, const mr::Rule&, uint32_t, int col, int) { return col >= 0 && col < 2 ? kPairLabel + col : -1; }

// ---- 12269 Moment match setup 0x8205B928 (sub_82A6FFB8 +7C, +65C..+6FC): rows 0..4 = children 19 + k of record [O+288]
// (sub_82A6F140 = sub_823BF640(X, [O+288])).
inline int MomentGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) { return page ? S(rd(page + kRecordKey)) : -1; }

// ---- 12290 chapter page 0x8205CDE0 (sub_82A84760 +3EC, +4E0..+558, +A60..+A80): column c < 8 (and < [O+68]) = child 2 of the
// record of child c + 1 of record [O+288]; the column word O+64 is the highlight's tie.
constexpr int kChapterColumns = 8;
inline int ChapterGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int col, int) {
  if (col < 0 || col >= kChapterColumns) return -1;
  const uint32_t X = Layout(rd, page);
  const uint32_t r0 = X ? RecordAt(rd, X, S(rd(page + kRecordKey))) : 0;
  return r0 ? NodeKey(rd, X, ChildRecord(rd, r0, col + 1)) : -1;
}

// ---- Group-table form (Cells::group_kind = kGroupTable: sub_823BE9A0 / sub_82A1BAC8, groups [X+12] + 16 g).
// 12246 casting editor 0x82059FD8 (sub_82A52768 +50..+100, +1140): row k = child 19 + k of group table[ [O+496] - 1 ] of the
// stack table {44, 45, 46, 47, 48, 49}, i.e. group 43 + [O+496] for [O+496] = 1..6.
constexpr uint32_t kCastingSet = 496;
inline int CastingGroup(mr::Reader rd, const mr::Rule&, uint32_t page, int, int) {
  const int32_t s = page ? S(rd(page + kCastingSet)) : 0;
  return s >= 1 && s <= 6 ? 43 + s : -1;
}
// 12291 expression picker 0x8205D508 (sub_82A89850 +68..+98, +B0C): row k = child 19 + k of group table[ byte - 1 ] of the stack
// table {51 .. 56}, the byte = [sub_82A3F100() + 5], the game's own chain (S114 STORYREST review), read here word by word:
// S = [[0x839295CC] + 40] (sub_82A266C0; 0 = none), link = u16 [S + 88] (sub_82A27008; 0xFFFF = none), entry = u16 [S + 1248 +
// 8 link], record = S + 21248 + 4112 entry (sub_82A271F0), + 8 (sub_83216400), byte at +5. None of these words moves with the cursor.
constexpr uint32_t kStoryRoot = 0x839295CC, kStoryData = 40, kStoryLink = 88, kStoryLinks = 1248, kStoryLinkStride = 8;
constexpr uint32_t kStoryRecs = 21248, kStoryRecStride = 4112, kExpressionByte = 8 + 5;
constexpr int32_t kExpressionFirst = 51, kExpressionLast = 56;
inline uint32_t U16(mr::Reader rd, uint32_t a) { return (rd(a & ~3u) >> ((2u - (a & 2u)) * 8u)) & 0xFFFFu; }
inline uint32_t U8(mr::Reader rd, uint32_t a) { return (rd(a & ~3u) >> ((3u - (a & 3u)) * 8u)) & 0xFFu; }
inline int ExpressionGroup(mr::Reader rd, const mr::Rule&, uint32_t, int, int) {
  const uint32_t root = rd(kStoryRoot), s = root ? rd(root + kStoryData) : 0;
  if (!s) return -1;
  const uint32_t link = U16(rd, s + kStoryLink);
  if (link == 0xFFFFu) return -1;
  const uint32_t entry = U16(rd, s + kStoryLinks + kStoryLinkStride * link);
  const int32_t b = int32_t(U8(rd, s + kStoryRecs + kStoryRecStride * entry + kExpressionByte));
  return b >= 1 && b <= kExpressionLast - kExpressionFirst + 1 ? kExpressionFirst - 1 + b : -1;
}

inline constexpr mr::Adapter kSceneMenu{.group = &SceneMenuGroup};
inline constexpr mr::Adapter kSceneList{.group = &SceneListGroup};
inline constexpr mr::Adapter kSceneRows{.group = &SceneRowsGroup};
inline constexpr mr::Adapter kScenePair{.group = &ScenePairGroup, .join = &ScenePairLabel};
inline constexpr mr::Adapter kMoment{.group = &MomentGroup};
inline constexpr mr::Adapter kChapter{.group = &ChapterGroup};
inline constexpr mr::Adapter kCasting{.group = &CastingGroup};
inline constexpr mr::Adapter kExpression{.group = &ExpressionGroup};

// ---- 12290 row page 0x8205D3A0 (sub_82A87C98 +2C..+30, +C30..+DE8): the draw ties row k to [O+48] for k < 6 and records row 0 =
// [O+1128], row 1 = [O+1120], rows 2..4 = [O+1140 + 4 k], row 5 = element 120 (its switch at 0x82A889F4..0x82A88A5C); -1 = none.
inline int RowPageElement(mr::Reader rd, const mr::Rule&, uint32_t page, int, int row) {
  if (!page) return -1;
  int32_t e = -1;
  if (row == 0) e = S(rd(page + 1128));
  else if (row == 1) e = S(rd(page + 1120));
  else if (row >= 2 && row <= 4) e = S(rd(page + 1140 + 4 * uint32_t(row)));
  else if (row == 5) e = 120;
  return e >= 0 ? e : -1;
}
inline constexpr mr::Adapter kRowPage{.element = &RowPageElement};

}  // namespace wwe2k14::mouse_rules_story_groups
