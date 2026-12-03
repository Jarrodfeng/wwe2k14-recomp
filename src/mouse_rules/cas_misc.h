// cas_misc: this family's adapters / constants (pure: the host unit compiles it) and, inside #ifndef WWE2K14_MOUSE_RULES_HOST, its SDK code (S114 MOUSECORE).
#pragma once

// S114 CASMISC (docs\research\s114\CASMISC.md): the Create a Superstar LETTERING pages (unit 26133). Both draw their cells from the CAS
// layout (CASI, the layout manager's word [[0x839294B4]+24]) that the page holds at its own word; the cursor is the mixin's (page+28):
// row P+48 of P+52, column P+64 of P+68.
//   - The lettering style page (page vt 0x821C0AF8, mixin 0x821C0A20; ctor sub_83401EE8 stores CASI at P+948): up to 20 items in five
//     columns (count P+10592), then two one-cell rows: DELETE (element 1265) and CONTINUE (1266). Its setup sub_83400DD0 sets 5 columns
//     and rows = (count + 4) / 5 + 2; its draw sub_83402768 colours item frame 1205 + i of the cursor cell i = 5 row + col (the backing
//     sprite 1225 + i sits under it, record 333), and 1265 / 1266 while the cursor row is rows - 2 / rows - 1, whatever the column.
//     Its post-move (mixin slot 24, sub_834025B8) turns the column axis off (mixin +48 = 0) on those two rows and steps again past an
//     empty cell.
//   - The lettering part page (page vt 0x821C0C88, mixin 0x821C0BB0; ctor sub_83403008 stores CASI at P+940, its kind at P+948): the
//     part array, count P+17776, five columns, rows = (count + 4) / 5 (sub_83401C78), seven rows shown from the top row P+17780 (its
//     post-move sub_83401700 keeps the cursor inside them). Its draw sub_83402B08 -> sub_83401DE0 colours frame 1281 + k of the visible
//     cell k = 5 (row - top) + col; the backing sprite is 1316 + k (record 334). Kind 53: a fixed 2 x 5 grid, frame 1404 + k, sprite
//     1414 + k, k = 5 row + col, no scrolling.
namespace wwe2k14::mouse_mixin_page_rules::cas_misc {

constexpr uint32_t kStyleLayout = 948, kStyleCount = 10592, kPageRows = 52;
constexpr int32_t kStyleCellFirst = 1225, kStyleCells = 20, kStyleDelete = 1265, kStyleContinue = 1266, kCols = 5;
constexpr uint32_t kPartLayout = 940, kPartKind = 948, kPartCount = 17776, kPartTop = 17780;
constexpr int32_t kPartCellFirst = 1316, kPartShownRows = 7, kPartFixedKind = 53, kPartFixedFirst = 1414, kPartFixedRows = 2;

// The lettering style page: cell (col, row) of the item grid = sprite 1225 + 5 row + col while it holds an item; the two last rows are
// one cell each (column 0 only: the button over every column).
inline int StyleCell(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (!page || col < 0 || col >= kCols || row < 0) return -1;
  const int rows = int(int32_t(rd(page + kPageRows)));
  if (rows < 2) return -1;
  if (row == rows - 2) return col == 0 ? kStyleDelete : -1;
  if (row == rows - 1) return col == 0 ? kStyleContinue : -1;
  if (row > rows - 2) return -1;
  const int n = int(int32_t(rd(page + kStyleCount)));
  const int i = row * kCols + col;
  return i < n && i < kStyleCells ? kStyleCellFirst + i : -1;
}
// DELETE / CONTINUE take no column (the game turns the column axis off there): their target column is the cursor's own.
inline int StyleTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (!col_axis) return row;
  const int rows = int(int32_t(rd(obj + kMRows)));
  return rows >= 2 && row >= rows - 2 ? int(int32_t(rd(obj + kMCol))) : col;
}
inline constexpr Adapter kStyleAdapter{.target = &StyleTarget, .element = &StyleCell};

// The lettering part page: only the seven rows from the top row are drawn (kind 53: the fixed 2 x 5 grid). `row` is the VISIBLE row
// v (the core's numbering: CellAt walks 0 .. Shown - 1), which shows row top + v: cell = 1316 + 5 v + col while its part
// 5 (top + v) + col exists (sub_83402B08 -> sub_83401DE0: visible index 5 (row - top) + col, min(35, count - 5 top) cells).
inline int PartCell(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (!page || col < 0 || col >= kCols || row < 0) return -1;
  if (int32_t(rd(page + kPartKind)) == kPartFixedKind) return row < kPartFixedRows ? kPartFixedFirst + row * kCols + col : -1;
  const int top = int(int32_t(rd(page + kPartTop))), n = int(int32_t(rd(page + kPartCount)));
  if (row >= kPartShownRows || (top + row) * kCols + col >= n) return -1;
  return kPartCellFirst + row * kCols + col;
}
// Visible row v means row top + v (kind 53 does not scroll).
inline int PartTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t page = obj - 28;
  return int32_t(rd(page + kPartKind)) == kPartFixedKind ? row : int(int32_t(rd(page + kPartTop))) + row;
}
inline int PartShown(Reader rd, const Rule&, uint32_t obj, bool col) {
  const uint32_t page = obj - 28;
  if (col) return int(int32_t(rd(obj + kMCols)));
  if (int32_t(rd(page + kPartKind)) == kPartFixedKind) return int(int32_t(rd(obj + kMRows)));
  return kPartShownRows;
}
inline constexpr Adapter kPartAdapter{.shown = &PartShown, .target = &PartTarget, .element = &PartCell};

// S114 CASPAGES2 (docs\research\s114\CASPAGES2.md): the LAYER list page (unit 26079, page vt 0x821BEC70, mixin 0x821BEB98 at +28;
// the CAS layout at P+656 from the editor page base ctor sub_833B3628). The page keeps its layer records at P+2524 (24 bytes: +0 kind,
// +4 value), count P+2520. Its draw sub_833E31F0 shows 16 rows from the top record P+5600 (the selected record P+5596 - 8, clamped
// to 0 .. count - 16); window row v is record top + v, drawn by its kind: 0 = the name text 1880 + v; 1 = frame 1761 + 3 v; 2 =
// frame 1821 + 3 v; 3 = frame 1463 + 5 v; 4 / 5 = frame 1563 + 5 v; 6 = frame 1663 + 5 v (the frame tables at 0x821BE7B8 ..
// 0x821BE8B8 that sub_833E19F0 colours); a kind past 6 draws nothing on its row (the draw skips to the row's end), so it is no
// cell. The CURSOR (mixin row, P+48 of P+52) is not the window row: the post-move sub_833E62C8
// selects, while P+2504 is set, the first record whose value is P+2508 + row and whose kind is P+2516 (7 = any kind: sub_833E00F8),
// else the first record whose value is the row's word of the list P+1984 (P+1976 set) or P+1204. So a pointed window row means the
// cursor row that selects its record; a record no cursor row selects is no target.
constexpr uint32_t kLayerRecs = 2524, kLayerRecStride = 24, kLayerCount = 2520, kLayerTop = 5600, kLayerDirect = 2504,
                   kLayerDirectBase = 2508, kLayerDirectKind = 2516, kLayerUseB = 1976, kLayerListA = 1204, kLayerListB = 1984;
constexpr int kLayerShown = 16, kLayerMaxRecs = 128, kLayerMaxRows = 64, kLayerAnyKind = 7;
inline int LayerCount(Reader rd, uint32_t page) {
  const int n = int(int32_t(rd(page + kLayerCount)));
  return n < 0 ? 0 : n > kLayerMaxRecs ? kLayerMaxRecs : n;
}
inline uint32_t LayerRec(uint32_t page, int j) { return page + kLayerRecs + kLayerRecStride * uint32_t(j); }
// The record window row v shows, -1 = none.
inline int LayerRecOfRow(Reader rd, uint32_t page, int v) {
  if (!page || v < 0 || v >= kLayerShown) return -1;
  const int top = int(int32_t(rd(page + kLayerTop))), j = top + v;
  return top >= 0 && j < LayerCount(rd, page) ? j : -1;
}
inline int LayerCell(Reader rd, const Rule&, uint32_t page, int col, int row) {
  const int j = col == 0 ? LayerRecOfRow(rd, page, row) : -1;
  if (j < 0) return -1;
  switch (rd(LayerRec(page, j))) {
    case 0: return 1880 + row;
    case 1: return 1761 + 3 * row;
    case 2: return 1821 + 3 * row;
    case 3: return 1463 + 5 * row;
    case 4:
    case 5: return 1563 + 5 * row;
    case 6: return 1663 + 5 * row;
    default: return -1;
  }
}
// The record the post-move selects for a cursor value (sub_833E62C8); kind < 0 = the value only (the list modes).
inline int LayerFirst(Reader rd, uint32_t page, uint32_t value, int kind) {
  const int n = LayerCount(rd, page);
  for (int j = 0; j < n; ++j) {
    const uint32_t rec = LayerRec(page, j);
    if (rd(rec + 4) == value && (kind < 0 || kind == kLayerAnyKind || int(int32_t(rd(rec))) == kind)) return j;
  }
  return -1;
}
inline int LayerTarget(Reader rd, const Rule&, uint32_t obj, int col, int row, bool col_axis) {
  if (col_axis) return col;
  const uint32_t page = obj - 28;
  const int j = LayerRecOfRow(rd, page, row);
  if (j < 0) return -1;
  const uint32_t value = rd(LayerRec(page, j) + 4);
  int rows = int(int32_t(rd(obj + kMRows)));
  rows = rows < 0 ? 0 : rows > kLayerMaxRows ? kLayerMaxRows : rows;
  if (rd(page + kLayerDirect)) {
    const int k = int(int32_t(value - rd(page + kLayerDirectBase)));
    return k >= 0 && k < rows && LayerFirst(rd, page, value, int(int32_t(rd(page + kLayerDirectKind)))) == j ? k : -1;
  }
  const uint32_t list = page + (rd(page + kLayerUseB) ? kLayerListB : kLayerListA);
  for (int k = 0; k < rows; ++k)
    if (rd(list + 4u * uint32_t(k)) == value) return LayerFirst(rd, page, value, -1) == j ? k : -1;
  return -1;
}
// The window: 16 rows, fewer when the records end first.
inline int LayerShown(Reader rd, const Rule&, uint32_t obj, bool col) {
  if (col) return 1;
  const uint32_t page = obj - 28;
  const int left = LayerCount(rd, page) - int(int32_t(rd(page + kLayerTop)));
  return left <= 0 ? 0 : left < kLayerShown ? left : kLayerShown;
}
inline constexpr Adapter kLayerAdapter{.shown = &LayerShown, .target = &LayerTarget, .element = &LayerCell};

// S114 CASPAGES2: unit 26175's third page (page vt 0x821C1EE8, mixin 0x821C1E10 at +28; the CAS layout at P+656). Its kind P+936
// picks the rows (P+52 = the word of the table 0x821C18E8 by kind: sub_8340C4C8 / sub_8340C5B0 / sub_8340C710) and the row texts:
// row k's element is the word of the table 0x821C190C by kind, + k (sub_8340C460, every frame): kind 1 = 2409 + k (four answers
// 2409..2412 and the ACCEPT text 2413: sub_8340C0B8), kinds 2 / 3 = 2435 + k (the 16 items of the page P+952: item 16 P+952 + k:
// sub_8340D898 / sub_8340DA20), kind 4 = 2455 + k, kind 5 = 2463 + k; a kind whose word is 0 has no row texts. On the last page the
// post-move sub_8340B800 keeps the row below the count P+960 (row = count mod 16 - 1), so a row past the count is no cell. The column
// is the page (LEFT / RIGHT turn it): the rule's wheel turns it.
constexpr uint32_t kPick3Kind = 936, kPick3Page = 952, kPick3Count = 960, kPick3RowTable = 0x821C190C;
constexpr int kPick3PerPage = 16, kPick3Kinds = 8;
inline int Pick3Cell(Reader rd, const Rule&, uint32_t page, int col, int row) {
  if (!page || col != 0 || row < 0) return -1;
  const uint32_t kind = rd(page + kPick3Kind);
  if (kind >= uint32_t(kPick3Kinds)) return -1;
  const int base = int(int32_t(rd(kPick3RowTable + 4u * kind)));
  if (base <= 0 || row >= int(int32_t(rd(page + kPageRows)))) return -1;
  if ((kind == 2 || kind == 3) && int(int32_t(rd(page + kPick3Page))) * kPick3PerPage + row >= int(int32_t(rd(page + kPick3Count))))
    return -1;
  return base + row;
}
inline constexpr Adapter kPick3Adapter{.element = &Pick3Cell};

// S114 CASMISC: the LOGO PLACEMENT tool (unit 26139, page vt 0x821C1370, mixin 0x821C1298 at +28; S113 LOGOSCALE). Its per-frame
// pass sub_83405620 runs three steps on the press word P+84 (= mixin +56) every frame:
//   - sub_83405228: d-pad UP / DOWN (bits 1 / 2) add +1 / -1 to the height word, LEFT / RIGHT (4 / 8) -1 / +1 to the width word of
//     each of the 8 layer records at P+1120 (16 bytes each), clamped by table 8 (sub_822D5810); UP / DOWN win over LEFT / RIGHT.
//   - sub_83405340: bits 0x80000 / 0x20000 move the offset P+1112 by -3 / +3 (wrapped by P+1244), bits 0x10000 / 0x40000 the offset
//     P+1114 by -3 / +3 (wrapped by P+1248), the x and the y bit in the SAME pass; the mirror offsets P+1128 / P+1130 move the other way.
//   - sub_834054A8: the HELD word P+88 turns the angle (not driven by the mouse).
// S114 LOGODRAG (docs\research\s114\LOGODRAG.md): a drag AIMS the position and walks the page's own move presses to it. P+1112 (x) /
// P+1114 (y) are u16 texel offsets inside the body part's region, wrapped by its width P+1244 / height P+1248 (sub_83404E80 sets them
// from the part's table). The page draws no box of the logo: the words' only readers are the move step and the apply sub_83404EF0 ->
// sub_822E5C38, which hands them to the layer that the rasteriser sub_822F4748 paints into the body texture, so where a texel lands on
// screen is the 3-D model's UV map and no page word ties a pointer point to a position. The aim is therefore RELATIVE: the target =
// the position at the press + the pointer's travel x kLogoTexelsPerUnit (OUR gain: the old 6 UI units per 3-texel press, the feel
// Jarrod drove). Each fill presses one move bit per axis toward the target, read against the live words, until both axes are within
// half a step: no queue, no overshoot, no cap. The direction of each bit on screen is Jarrod's (S114 10:1x, both axes right).
constexpr uint32_t kLogoPage = 0x821C1370, kLogoMixinOff = 28;
constexpr uint32_t kLogoLeft = 0x80000, kLogoRight = 0x20000, kLogoUp = 0x10000, kLogoDown = 0x40000;
constexpr uint32_t kSizeTaller = 0x1, kSizeShorter = 0x2, kSizeNarrower = 0x4, kSizeWider = 0x8;
constexpr uint32_t kLogoPos = 1112;                        // the word at P+1112: x (u16 P+1112) in its high half, y (u16 P+1114) low
constexpr uint32_t kLogoWrapX = 1244, kLogoWrapY = 1248;  // the region's width / height (u32)
constexpr int kLogoStep = 3;                               // texels per move press (sub_83405340)
constexpr float kLogoTexelsPerUnit = 0.5f;                 // OUR gain: texels per UI unit (1280 x 720) of pointer travel

// The signed distance from `cur` to `target` around a wrap of `wrap`, the shorter way (0 with no wrap: the move step would trap).
inline int WrapDist(int target, int cur, int wrap) {
  if (wrap <= 0) return 0;
  int d = (target - cur) % wrap;
  if (d < 0) d += wrap;
  return 2 * d > wrap ? d - wrap : d;
}
// One axis: the plus / minus bit toward the target; none within half a step (|d| <= 1 of a 3-texel step).
inline uint32_t AimAxis(int target, int cur, int wrap, uint32_t plus, uint32_t minus) {
  const int d = WrapDist(target, cur, wrap);
  return 2 * d > kLogoStep ? plus : 2 * d < -kLogoStep ? minus : 0;
}
// One fill's move bits from the live position (cx, cy), the wraps and the target: x and y together.
inline uint32_t AimBits(int cx, int cy, int wx, int wy, int tx, int ty) {
  return AimAxis(tx, cx, wx, kLogoRight, kLogoLeft) | AimAxis(ty, cy, wy, kLogoDown, kLogoUp);
}
// LOGODRAG review: one fill of the walk. `word` = the mixin's press word as the game's fill left it (our step runs after it): a move
// bit there is the player's own pad move this tick, so the walk ENDS (`end`) and presses nothing (sub_83405340 takes LEFT over RIGHT
// and UP over DOWN, so walking on would fight the pad and then undo its move). Else the bits toward the target; `end` once within
// half a step on both axes.
constexpr uint32_t kLogoMoveBits = kLogoLeft | kLogoRight | kLogoUp | kLogoDown;
inline uint32_t WalkBits(uint32_t word, int cx, int cy, int wx, int wy, int tx, int ty, bool& end) {
  const uint32_t bits = (word & kLogoMoveBits) ? 0u : AimBits(cx, cy, wx, wy, tx, ty);
  end = !bits;
  return bits;
}
// LOGODRAG review: the position a new drag starts from: the walk's target while a walk is still on (a re-grab keeps the travel the
// walk has not made yet), else the live position.
inline int DragBase(bool walking, int target, int live) { return walking ? target : live; }
// S114 ARMSERIAL: the target as ONE ask target (cas_misc_sdk.h g_aim): x in the high 16 bits, y in the low, each wrapped into its
// region first ([0, wrap), WrapDist reads a target only modulo the wrap; 0 with no wrap, where WrapDist presses nothing).
inline int WrapInto(int v, int wrap) { return wrap > 0 ? ((v % wrap) + wrap) % wrap : 0; }
inline int PackLogoAim(int tx, int ty, int wx, int wy) {
  return int32_t((uint32_t(WrapInto(tx, wx)) & 0xFFFFu) << 16 | (uint32_t(WrapInto(ty, wy)) & 0xFFFFu));
}
inline int LogoAimX(int target) { return int(uint32_t(target) >> 16); }
inline int LogoAimY(int target) { return int(uint32_t(target) & 0xFFFFu); }
inline int RoundToInt(float v) { return int(v < 0 ? v - 0.5f : v + 0.5f); }

// One drag of the logo (UI thread): anchored where the left button went down on the tool (the family hook's OnClick: the pointer and
// the live position) and ended at its release (mouse_creation OnRelease), so no timer decides where a drag starts. Every held move
// re-aims from that anchor. A held move the tool's press did not start (the press went to another handler first) only anchors.
struct LogoDrag {
  bool on = false;
  float ax = 0, ay = 0;  // the pointer at the press
  int bx = 0, by = 0;    // the position at the press
  void Start(float ux, float uy, int px, int py) { on = true, ax = ux, ay = uy, bx = px, by = py; }
  void End() { on = false; }
  // The target for the pointer at (ux, uy) (px / py: the live position, used when this move only anchors); false = anchored only.
  bool Aim(float ux, float uy, int px, int py, int& tx, int& ty) {
    if (!on) return Start(ux, uy, px, py), false;
    tx = bx + RoundToInt((ux - ax) * kLogoTexelsPerUnit), ty = by + RoundToInt((uy - ay) * kLogoTexelsPerUnit);
    return true;
  }
};

// The wheel's size presses still to make (0 height, 1 width), one per fill, the height first (sub_83405228 takes UP / DOWN over
// LEFT / RIGHT in one pass): the bit, and which counter it spends (`which`, -1 = nothing pending) by `unit` (+1 / -1).
inline uint32_t SizePick(const int pending[2], int& which, int& unit) {
  static constexpr uint32_t kPos[2] = {kSizeTaller, kSizeWider};
  static constexpr uint32_t kNeg[2] = {kSizeShorter, kSizeNarrower};
  for (int i = 0; i < 2; ++i) {
    if (!pending[i]) continue;
    which = i, unit = pending[i] > 0 ? 1 : -1;
    return unit > 0 ? kPos[i] : kNeg[i];
  }
  which = -1, unit = 0;
  return 0;
}
// The wheel: a notch up (detents < 0) = one step taller and one wider; down = one shorter and one narrower.
inline int WheelSize(int detents) { return -detents; }

}  // namespace wwe2k14::mouse_mixin_page_rules::cas_misc
