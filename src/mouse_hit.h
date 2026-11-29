// wwe2k14 - S111 MOUSEBOX: where a UI layout element is on the screen, read from the game's own per-frame transform, and
// what it is (its layout name, text id, the item it stands for). docs\systems\menu_ui.md section 3b.
//
// An element's per-frame update (sub_82B42DC0, slot 14 of the element classes) leaves its WORLD matrix at +720..+783 in the
// game's 1280 x 720 2D space: rotation and skew, rows 0 / 1 scaled by the element's scale (+416 / +420 times the tween at
// +1124: sub_82B41BC0; kinds 2 and 4 are not scaled there), the translation = the local position less the anchor offset,
// then multiplied by the parent element's world matrix. So the box = centre (+768, +772) +- half the size (+448, +452) times
// the axis lengths |row 0| / |row 1| (a text element, kind 2, also times its scale): every parent offset, scale, tween and
// the SmartMenu row slide is already in it. Hidden: the hide word +704 = 0 (sub_82B07808).
// Nodes: a node (272 bytes, sub_82B3E8F0) keeps +4 = a record whose +12 is the element count and +12 = the element word
// array (sub_82B3E258's rule). The SmartMenu's row widget reaches its node through its bound layout's +12 word, not the
// layout itself (src\mouse_hit_core.h RowNode, S111 MAINMENUBOX). A node's record +16 / +68 is its item-link table
// (sub_82B3D100: 16-byte entries, +0 the item, +4 the element index). An element's +16 is its node, the node's +0 the
// scene, the scene's +172 the layout name table (sub_82B3DA28), the element's +364 its name index.
// The pure rules (box, element array, row node) are src\mouse_hit_core.h, unit tools\input_scripts\mouse_hit_unit.cpp.
// Reads only: every word goes through the guest page check (a freed page reads 0), from any thread.
#pragma once

#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "guest_read.h"  // GuestWordReadableFast
#include "mouse_hit_core.h"  // S111 MAINMENUBOX: the pure box / element / row-node rules (host unit)

namespace wwe2k14::mouse_hit {

// The offsets the box and the element array read are mouse_hit_core's (one copy: src\mouse_hit_core.h); the rest are this
// layer's own (S111 MAINMENUBOX review).
using mouse_hit_core::kElemKind, mouse_hit_core::kKindText, mouse_hit_core::kHolderRecord;
constexpr uint32_t kElemNode = 16, kElemNameIndex = 364, kElemTextId = 580, kElemTextStr = 584, kElemShown = 704,
                   kElemString = 1136;
constexpr uint32_t kRecordLinkCount = 16, kRecordLinkTable = 68, kLinkStride = 16, kNodeScene = 0, kSceneNames = 172;

struct Rect {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool set = false;
  bool Contains(float x, float y) const { return set && x >= x0 && x < x1 && y >= y0 && y < y1; }
  void Add(const Rect& r) {  // the union (mouse_layout.h SlotBox: a name bar's pieces)
    if (!r.set) return;
    if (!set) {
      *this = r;
      return;
    }
    x0 = std::min(x0, r.x0), y0 = std::min(y0, r.y0), x1 = std::max(x1, r.x1), y1 = std::max(y1, r.y1);
  }
  float Cx() const { return (x0 + x1) / 2; }
  float Cy() const { return (y0 + y1) / 2; }
};

inline uint32_t Word(uint32_t a) {
  if (!a || (a & 3) || !GuestWordReadableFast(a)) return 0;
  return rex::memory::load_and_swap<uint32_t>(REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(a));
}
inline float Float(uint32_t a) {
  const uint32_t w = Word(a);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}

// Element i of a node (sub_82B3E258), 0 when out of range (src\mouse_hit_core.h).
inline int32_t ElementCount(uint32_t node) { return mouse_hit_core::ElementCount(node, Word); }
inline uint32_t ElementAt(uint32_t node, int32_t i) { return mouse_hit_core::ElementAt(node, i, Word); }
// The SmartMenu row widget's element node, [[widget + 64] + 12] (src\mouse_hit_core.h RowNode), 0 when unbound.
inline uint32_t RowNode(uint32_t widget) { return mouse_hit_core::RowNode(widget, Word); }

inline bool Shown(uint32_t e) { return e && Word(e + kElemShown) != 0; }

// The element's box in the 1280 x 720 screen (not set: no element, or a degenerate / absurd box; src\mouse_hit_core.h
// ElementBox).
inline Rect Box(uint32_t e) {
  Rect r;
  if (const mouse_hit_core::Box b = mouse_hit_core::ElementBox(e, Word, Float); b.set) r = {b.x0, b.y0, b.x1, b.y1, true};
  return r;
}

// The element's layout name (the scene's name table at its +364), empty when none.
inline std::string Name(uint32_t e) {
  const uint32_t node = Word(e + kElemNode), scene = Word(node + kNodeScene), table = Word(scene + kSceneNames);
  const int32_t i = int32_t(Word(e + kElemNameIndex));
  if (!table || i < 0 || i >= int32_t(Word(table))) return {};
  const uint32_t offs = Word(table + 8), base = Word(table + 12);
  if (!offs || !base) return {};
  const uint32_t s = base + Word(offs + 4 * uint32_t(i));
  std::string out;
  for (uint32_t k = 0; k < 64; ++k) {
    if (!GuestWordReadableFast((s + k) & ~3u)) break;
    const char c = char(*REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(s + k));
    if (!c) break;
    out += (c >= 32 && c < 127) ? c : '?';
  }
  return out;
}

// A text element's text id (record +216) when it shows GetString of it (record +220 == -1), else -1.
inline int32_t TextId(uint32_t e) {
  return e && int32_t(Word(e + kElemTextStr)) == -1 ? int32_t(Word(e + kElemTextId)) : -1;
}

// The element shows text: its string (+1136) holds a non-space character in its first 8.
inline bool HasText(uint32_t e) {
  const uint32_t s = e ? Word(e + kElemString) : 0;
  if (!s) return false;
  for (uint32_t k = 0; k < 8; ++k) {
    if (!GuestWordReadableFast((s + k) & ~3u)) return false;
    const char c = char(*REX_KERNEL_MEMORY()->TranslateVirtual<uint8_t*>(s + k));
    if (!c) return false;
    if (c != ' ') return true;
  }
  return true;
}

// The node's item-link table (sub_82B3D100): its entry count, and the first element linked to item `item` (0 = none).
inline int32_t LinkCount(uint32_t node) {
  const uint32_t rec = Word(node + kHolderRecord);
  return rec ? int32_t(Word(rec + kRecordLinkCount)) : 0;
}
inline uint32_t LinkedElement(uint32_t node, int32_t item) {
  const uint32_t rec = Word(node + kHolderRecord), table = rec ? Word(rec + kRecordLinkTable) : 0;
  const int32_t n = LinkCount(node);
  for (int32_t k = 0; table && k < n && k < 256; ++k) {
    const uint32_t entry = table + uint32_t(k) * kLinkStride;
    if (int32_t(Word(entry)) == item) return ElementAt(node, int32_t(Word(entry + 4)));
  }
  return 0;
}

}  // namespace wwe2k14::mouse_hit
