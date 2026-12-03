// wwe2k14 - S114 MS_MATCHSETUP: the player slots' moves (the 1P / COM controller placement of the match setup's select
// screen) as the GAME makes them, pure, over an Env so a host unit drives it (tools\input_scripts\mouse_slot_graph_unit.cpp).
// src\mouse_menu.h OnSlotFrame is the SDK layer on it (the guest reads, the pad press, the log line).
//
// The game does not step the controller by where the slots are drawn. The per-pad slot step sub_8282EF50 reads the pad's
// four directions (the pad object's slots +384 up, +392 down, +396 left, +388 right: the same four sub_823BDDB8 turns into
// the menu press bits 1 / 2 / 4 / 8) and asks sub_8282ABF0 for the next seat from a table of 11 layouts at 0x820362A8
// (172 bytes each, found by its first word = the match's layout key [[record + 1096] + 24], record = the participant
// block sub_82921EF8). A layout holds, for each of 7 positions (seats 0..5, and 6 = not seated, the controller in the
// middle) and for pads 0 / 1 (+4) or pads 2 / 3 (+16), per direction 3 bytes = 6 candidate nibbles: 15 ends the list (no
// move), 6 = leave the seat, a seat number = that seat when no controller sits there (participant +60 = -1) and the
// screen's lock word for it (+56684 + 4 x seat) is 0, else the next candidate. So a direction from the top seat of a
// column can LEAVE the seat (6), and a controller that starts unseated is at position 6, which has no box on screen.
// The old step (S67 / S111 MOUSEGRID) chose LEFT / RIGHT / UP / DOWN from the slot boxes' centres and gave up when the
// player had no seat: it reached the 1-on-1 and tag layouts, not the ones where the geometric guess leaves the seat or
// the controller starts in the middle. This walks the table instead: the shortest press sequence from where the player
// is to the pointed seat, one press at a time, looking again after each (the seats others take can change).
// Env: uint8_t Byte(uint32_t guest_address); uint32_t Word(uint32_t guest_address).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_slot_graph {

constexpr uint32_t kTable = 0x820362A8, kEntryBytes = 172;  // sub_8282ABF0 +38..+64 (11 entries, ends 0x82036A0C)
constexpr int kEntries = 11;
constexpr uint32_t kHalfPads01 = 4, kHalfPads23 = 16;  // sub_8282ABF0 +80..+94: base 0x820362AC (pad < 2) / 0x820362B8
constexpr uint32_t kRowBytes = 24, kDirBytes = 3;      // position x 24 + direction x 3 (sub_8282ABF0 +A8..+C8)
constexpr int kSeats = 6, kUnseated = 6, kPositions = 7, kCandidates = 6, kEndMark = 15, kDirs = 4;
// The direction index the step passes (sub_8282EF50 +1D0 / +330 with r5 0..3).
enum Dir : int { kDirUp = 0, kDirDown = 1, kDirLeft = 2, kDirRight = 3 };
// The select screen's words the step reads (r3 of sub_8282EF50).
constexpr uint32_t kScreenLock = 56684;      // + 4 x seat: nonzero = the seat takes no controller (sub_8282ABF0 +108)
constexpr uint32_t kScreenNoMoves = 48428;   // 1 = the directions do not move the controller (sub_8282EF50 +F8..+110)
constexpr uint32_t kScreenOnePad = 56864;    // 1 / 2 = only the pad in kScreenPad moves (sub_8282EF50 +64..+80)
constexpr uint32_t kScreenPad = 48448;
// The screen's focus level (sub_82830190 +678 hands it to each panel, sub_8285F778 +4D8.. to the panels' input objects)
// against the global focus gate (2 while a message box is up, 1 while a SmartMenu is live): the step reads no direction
// while the level is below the gate (signed, sub_8282EF50 +D4..+E0), the input mixins' own rule (sub_823BD358 +B4..+C0).
constexpr uint32_t kScreenFocus = 48444;
constexpr uint32_t kFocusGate = 0x836F3AA4;
// The participant block (sub_82921EF8: manager + [manager + 11000] x 1100) holds the layout key at [[block + 1096] + 24].
constexpr uint32_t kBlockLayout = 1096, kLayoutKey = 24;

// The table entry whose first word is `key`, 0 when none (then the game's step never moves: sub_8282ABF0 returns the seat).
template <class Env>
inline uint32_t EntryOf(Env& e, uint32_t key) {
  for (int k = 0; k < kEntries; ++k) {
    const uint32_t a = kTable + kEntryBytes * uint32_t(k);
    if (e.Word(a) == key) return a;
  }
  return 0;
}

// Where one press of direction `dir` puts the player at position `cur` (sub_8282ABF0). `taken`: bit s = seat s is not a
// candidate (another controller sits there, or its lock word is set); the seat the player is on is never one.
template <class Env>
inline int Move(Env& e, uint32_t entry, int pad, int cur, int dir, uint32_t taken) {
  if (!entry || cur < 0 || cur >= kPositions || dir < 0 || dir >= kDirs) return cur;
  const uint32_t list =
      entry + (pad < 2 ? kHalfPads01 : kHalfPads23) + kRowBytes * uint32_t(cur) + kDirBytes * uint32_t(dir);
  for (int i = 0; i < kCandidates; ++i) {
    const uint8_t b = e.Byte(list + uint32_t(i / 2));
    const int n = (i & 1) ? (b & 15) : (b >> 4);
    if (n == kEndMark) return cur;
    if (n == kUnseated) return kUnseated;
    if (n < kSeats && n != cur && !((taken >> n) & 1u)) return n;
  }
  return cur;
}

// The first direction of the shortest press sequence from `cur` to seat `target` (-1 = none: already there, or the table
// has no way there now). Ties: up, down, left, right.
template <class Env>
inline int FirstDir(Env& e, uint32_t entry, int pad, int cur, int target, uint32_t taken) {
  if (!entry || cur < 0 || cur >= kPositions || target < 0 || target >= kSeats || cur == target) return -1;
  int first[kPositions];
  bool seen[kPositions] = {};
  int queue[kPositions];
  int head = 0, tail = 0;
  seen[cur] = true, first[cur] = -1, queue[tail++] = cur;
  while (head < tail) {
    const int at = queue[head++];
    for (int d = 0; d < kDirs; ++d) {
      const int to = Move(e, entry, pad, at, d, taken);
      if (to < 0 || to >= kPositions || seen[to]) continue;
      seen[to] = true;
      first[to] = at == cur ? d : first[at];
      if (to == target) return first[to];
      queue[tail++] = to;
    }
  }
  return -1;
}

// S114 SELECT2 (Jarrod's grace, 2026-12-03: "make the entire area, roster render and such be clickable"): the slot a left click
// on the slot screen asks for: the slot under the pointer (`at`, -1 = none); on none, the slot the mouse's controller sits in
// (`seated`, -1 = not seated) when its panel's slot handler ran last frame (`live`, bit p): a click anywhere is then that slot's
// A (src\mouse_menu.h OnSlotFrame: the walk is empty, A at once); else -1 (nothing).
inline int SlotClickTarget(int at, int seated, uint32_t live) {
  if (at >= 0) return at;
  return seated >= 0 && seated < kSeats && ((live >> seated) & 1u) ? seated : -1;
}

}  // namespace wwe2k14::mouse_slot_graph
