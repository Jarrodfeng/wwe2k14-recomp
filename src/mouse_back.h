// wwe2k14 - the mouse's right click = the screen's own BACK (S111 RCLICKBACK; Jarrod: "not ... explicitly a B press, but
// more call what B does in the menus, so 'Back'"). Note: docs\research\s111\RCLICKBACK.md.
//
// The button a right click holds is read from the button legend on top, the game's own statement of what each button
// does there (docs\formats\help_data.md): the help popup's legend while it is open (it is drawn over the bottom legend,
// which the HMCl update hides meanwhile), then the bottom legend the screen asked for. On each legend:
//   1. the legend has a B pair: B (every B label in the shipped tables is a way out: BACK, CANCEL, EXIT, EXIT SESSION,
//      SAVE PLAYLIST AND EXIT, a go-back-a-screen label, the timeline menu);
//   2. else a pair labelled BACK / CANCEL: that pair's button (the legends whose back is LB, or Y);
//   3. else a pair labelled with another way out (EXIT, EXIT SESSION, SAVE PLAYLIST AND EXIT, go back a screen,
//      Timeline Menu): that pair's button (legends 52, 344..346, 541: A EXIT; 56: A Timeline Menu);
//   4. else (no legend, a legend that names no way out, a button we cannot press): B, what B does on that screen.
// Where the game keeps it:
//   - the HMCl front-end object: get_word_24_of_hmcl_tagged_component_in_global_839294b8 (sub_8290A590) = word +24 of
//     component_find_by_tag (sub_82C31CB0) over the component list at [0x839294B8] + 32, tag 'HMCl' (0x484D436C);
//   - its bottom legend is an object EMBEDDED at HMCl +300, not a pointer (sub_8290B430 passes HMCl +300 itself as the
//     legend's this and loads its vtable word from there); the legend id the screen asked for is legend +64, i.e. HMCl
//     +364 (stored by sub_8293AE90, returned by the legend's slot +52 sub_8293AD58); ids 0 / 1 show no legend
//     (sub_8293E150);
//   - the legend table [0x839294E4] (CBottomHelpDataReader): entries at +48, their count at +52, 24 bytes each, the id u16
//     at +16 (find_24_byte_entry_by_halfword_16_and_copy, sub_82940D68), four {icon, label} u16 pairs from +0
//     (legend_lookup_icon_label_by_id, sub_8293E150), halfwords in guest order after the load's swap (sub_82940F08).
//   - the help popup's legend: a separate object POINTED to by HMCl +1292 (sub_8290B350 sets its id, the same +64 through
//     sub_8293BD10; sub_8290B430 clears it with id 0 before it sets the bottom legend). It is open while its word +80 is
//     set: the per-frame HMCl update sub_8290B0F8 sets it (slot +40 sub_8293AF88) while the pad's BACK is held and clears
//     it otherwise, its ctor sub_8293CCE8 starts it at 0, its own update sub_8293D9F8 settles it at the end of a fade;
//     the popup table [0x839294E8] (CPopupHelpDataReader): entries +48, count +52, 36 bytes each, the id u16 at +32
//     (sub_82940E80), eight {icon, label} pairs from +0 (sub_8293D928).
//   - A message box sets this legend itself (sub_8291FEF8, from the event's B flag at box +1852): a kind 0 / 1 box OK +
//     BACK or OK alone, kinds 2..5 SELECT + CANCEL or SELECT alone, kinds 6 / 7 none. So a right click on a box is the
//     box's own cancel where it has one, and a B the box itself turns off (it clears bit 0x20 of box +80) where not.
// Pure (no SDK): guest words come through rd(guest address) -> uint32_t, big-endian decoded, 0 where unreadable
// (tools\input_scripts\mouse_back_unit.cpp).
#pragma once

#include <atomic>
#include <cstdint>

namespace wwe2k14::mouse_back {

constexpr uint32_t kUiSystemPtr = 0x839294B8;      // the front end (sub_8290A590)
constexpr uint32_t kComponentListOffset = 32;      // its component list (sub_8290A590: addic r3, r11, 32)
constexpr uint32_t kHmclTag = 0x484D436C;          // 'HMCl' (sub_8290A590: lis / ori r4)
constexpr uint32_t kComponentObjectOffset = 24;    // the component's object (sub_8290A590: lwz r3, 24(r3))
constexpr uint32_t kTagOffset = 4, kChildOffset = 20, kSiblingOffset = 16;  // component_find_by_tag (sub_82C31CB0)
constexpr int kChildWalk = 255;                    // its child walk stops after 255 steps
// Its sibling walk has no bound in the game (the game thread owns the list); ours reads from the UI thread while the
// game may relink it, so a torn read must not loop for ever: a guard, standing in for reading on the game thread.
constexpr int kSiblingWalk = 255;
constexpr uint32_t kLegendOffset = 300;            // the bottom legend object, embedded at HMCl +300 (sub_8290B430 +5C)
constexpr uint32_t kLegendIdOffset = 64;           // the legend id asked for (sub_8293AE90 stores, sub_8293AD58 returns)
constexpr uint32_t kLegendTablePtr = 0x839294E4;   // CBottomHelpDataReader (sub_8293E150 +40)
constexpr uint32_t kTableEntriesOffset = 48, kTableCountOffset = 52;  // sub_82940D68
constexpr uint32_t kEntrySize = 24, kEntryIdOffset = 16;               // sub_82940D68
constexpr int kPairs = 4;                                              // sub_8293E150's loop (4 pairs)
constexpr uint32_t kPopupPtrOffset = 1292;         // HMCl +1292 = the help popup's legend object (sub_8290B350)
constexpr uint32_t kShownOffset = 80;              // a legend's shown word (sub_8293AF88 sets it; HMCl update sub_8290B0F8)
constexpr uint32_t kPopupTablePtr = 0x839294E8;    // CPopupHelpDataReader (sub_8293D928 +40)
constexpr uint32_t kPopupEntrySize = 36, kPopupEntryIdOffset = 32;     // sub_82940E80
constexpr int kPopupPairs = 8;                                         // sub_8293D928's loop (8 pairs)
constexpr uint32_t kMaxEntries = 4096;             // a guard against a torn read (the shipped table holds 309)
constexpr uint16_t kNone = 0xFFFF;                 // an empty icon / label (sub_8293E150)

// The legend's icon text ids (docs\formats\select_layout.md section 4). 45002 (U+E015) is Y and 45003 (U+E016) is X, not
// the A B X Y order: the on-screen keyboard's legend (sub_8292DB80) pairs 45002 with SPACE and 45003 with BACK, and the
// keyboard's Y (mixin bit 64 -> slot +48, sub_823BC300) inserts a space (sub_82932708) while X (bit 128 -> slot +52,
// sub_823BC378) deletes (sub_82932518).
constexpr uint16_t kIconA = 45000, kIconB = 45001, kIconY = 45002, kIconX = 45003, kIconLB = 45004, kIconRB = 45008;
// The label text ids whose text is BACK (45040, 45203, 45252) or CANCEL (the rest) (string.pac, language 0).
inline constexpr uint16_t kBackLabels[] = {45040, 45203, 45252, 45041, 45201, 45218, 45219, 45220, 45221, 45251, 45311};
// The other way-out labels (rule 3): EXIT (45061, 45204, 45320), EXIT SESSION (45206), Exit Session (45253), the
// go-back-a-screen labels (45050, 45271), SAVE PLAYLIST AND EXIT (45450), Timeline Menu (45433). Each but 45320 is also on B
// somewhere in the shipped tables (the game's own way-out words); 45320 reads EXIT (string.pac, language 0).
inline constexpr uint16_t kWayOutLabels[] = {45061, 45204, 45320, 45206, 45253, 45050, 45271, 45450, 45433};

// XInput buttons (the pad the right click holds).
constexpr uint16_t kXA = 0x1000, kXB = 0x2000, kXX = 0x4000, kXY = 0x8000, kXLB = 0x0100, kXRB = 0x0200;

// The button the right click holds (UI thread -> the pad filter, src\mouse_menu.h PadFilter).
inline std::atomic<uint16_t> g_right_click_button{kXB};

struct Pair {
  uint16_t icon = kNone, label = kNone;
};

// The XInput bit of a legend icon; 0 = not one button we can hold (triggers, sticks, pairs, the d-pad).
constexpr uint16_t PadBitOfIcon(uint16_t icon) {
  switch (icon) {
    case kIconA: return kXA;
    case kIconB: return kXB;
    case kIconX: return kXX;
    case kIconY: return kXY;
    case kIconLB: return kXLB;
    case kIconRB: return kXRB;
    default: return 0;
  }
}

constexpr bool IsBackLabel(uint16_t label) {
  for (uint16_t l : kBackLabels)
    if (l == label) return true;
  return false;
}

constexpr bool IsWayOutLabel(uint16_t label) {
  for (uint16_t l : kWayOutLabels)
    if (l == label) return true;
  return false;
}

// Rules 1 to 3 on one legend's `n` pairs; 0 = the legend names no way out we can press.
inline uint16_t BackButtonOf(const Pair* pairs, int n) {
  for (int i = 0; i < n; ++i)
    if (pairs[i].icon == kIconB) return kXB;
  for (int i = 0; i < n; ++i)
    if (IsBackLabel(pairs[i].label) && PadBitOfIcon(pairs[i].icon)) return PadBitOfIcon(pairs[i].icon);
  for (int i = 0; i < n; ++i)
    if (IsWayOutLabel(pairs[i].label) && PadBitOfIcon(pairs[i].icon)) return PadBitOfIcon(pairs[i].icon);
  return 0;
}

// component_find_by_tag (sub_82C31CB0): the list's child chain (+20, at most 255 steps) for a node whose tag (+4) is
// `tag`; when that chain ends, the list node itself, then its sibling chain (+16). 0 = none.
template <class Rd>
inline uint32_t FindComponent(uint32_t list, uint32_t tag, Rd&& rd) {
  if (!list) return 0;
  uint32_t node = list;
  for (int i = 0; i < kChildWalk; ++i) {
    node = rd(node + kChildOffset);
    if (!node) {
      uint32_t n = list;
      for (int k = 0; n && k < kSiblingWalk; ++k, n = rd(n + kSiblingOffset))
        if (rd(n + kTagOffset) == tag) return n;
      return 0;
    }
    if (rd(node + kTagOffset) == tag) return node;
  }
  return 0;
}

// The HMCl object (sub_8290A590); 0 when there is no front end or no HMCl component.
template <class Rd>
inline uint32_t HmclObject(Rd&& rd) {
  const uint32_t ui = rd(kUiSystemPtr);
  if (!ui) return 0;
  const uint32_t comp = FindComponent(ui + kComponentListOffset, kHmclTag, rd);
  return comp ? rd(comp + kComponentObjectOffset) : 0;
}

// The legend id the screen asked for (the legend embedded at HMCl +300, its +64); 0 when there is no front end or no HMCl.
template <class Rd>
inline uint32_t AskedLegendId(Rd&& rd) {
  const uint32_t hmcl = HmclObject(rd);
  return hmcl ? rd(hmcl + kLegendOffset + kLegendIdOffset) : 0;
}

// The help popup's legend id while it is open (its shown word +80 set), else 0.
template <class Rd>
inline uint32_t OpenPopupId(Rd&& rd) {
  const uint32_t hmcl = HmclObject(rd);
  const uint32_t popup = hmcl ? rd(hmcl + kPopupPtrOffset) : 0;
  return popup && rd(popup + kShownOffset) ? rd(popup + kLegendIdOffset) : 0;
}

// Legend `id`'s `n` pairs from the table object at [table_ptr] (sub_82940D68 / sub_82940E80's search: the first entry
// whose id matches); false = not found.
template <class Rd>
inline bool TablePairs(Rd&& rd, uint32_t table_ptr, uint32_t entry_size, uint32_t id_offset, uint32_t id, Pair* pairs,
                       int n) {
  if (id <= 1 || id > 0xFFFF) return false;  // 0 / 1: no legend (sub_8293E150 +30..+38); the id is a u16
  const uint32_t table = rd(table_ptr);
  if (!table) return false;
  const uint32_t entries = rd(table + kTableEntriesOffset), count = rd(table + kTableCountOffset);
  if (!entries || count > kMaxEntries) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t e = entries + entry_size * i;
    if ((rd(e + id_offset) >> 16) != id) continue;
    for (int k = 0; k < n; ++k) {
      const uint32_t w = rd(e + 4 * uint32_t(k));  // {icon, label}: the high half is the icon
      pairs[k].icon = uint16_t(w >> 16), pairs[k].label = uint16_t(w & 0xFFFF);
    }
    return true;
  }
  return false;
}

// The bottom legend `id`'s four pairs.
template <class Rd>
inline bool LegendPairs(Rd&& rd, uint32_t id, Pair (&pairs)[kPairs]) {
  return TablePairs(rd, kLegendTablePtr, kEntrySize, kEntryIdOffset, id, pairs, kPairs);
}

// The help popup legend `id`'s eight pairs.
template <class Rd>
inline bool PopupPairs(Rd&& rd, uint32_t id, Pair (&pairs)[kPopupPairs]) {
  return TablePairs(rd, kPopupTablePtr, kPopupEntrySize, kPopupEntryIdOffset, id, pairs, kPopupPairs);
}

// The button a right click holds: the open help popup's way out, else the bottom legend's, else B (rules 1-4 above).
// *legend_id = the id of the legend that decided (the bottom legend's when none did); *from_popup = it was the popup's.
template <class Rd>
inline uint16_t RightClickButton(Rd&& rd, uint32_t* legend_id = nullptr, bool* from_popup = nullptr) {
  if (from_popup) *from_popup = false;
  if (const uint32_t pid = OpenPopupId(rd)) {
    Pair pp[kPopupPairs];
    const uint16_t b = PopupPairs(rd, pid, pp) ? BackButtonOf(pp, kPopupPairs) : 0;
    if (b) {
      if (legend_id) *legend_id = pid;
      if (from_popup) *from_popup = true;
      return b;
    }
  }
  const uint32_t id = AskedLegendId(rd);
  if (legend_id) *legend_id = id;
  Pair pairs[kPairs];
  const uint16_t b = LegendPairs(rd, id, pairs) ? BackButtonOf(pairs, kPairs) : 0;
  return b ? b : kXB;
}

}  // namespace wwe2k14::mouse_back
