// Session 98 (stance): the game's per-character in-ring stance table, read at run time from the player's own default.xex.
//
// What the table is (out\s98\stance\notes.md): sub_8273AE20 (called from sub_8273C1C0, in the ring) gives each wrestler at the match
// start one act of mot00 CA01 top 30 (29000-29022) from rows {u16 character id, u16 act, u16 act, u16 act} (big-endian) at guest
// 0x82029A58 (the function's lis+addi), ended by an id of 0xFFFF; its scan assumes the first row's id is 100.
//
// How it is read: assets\xex_image.h (the XEX2 container, its decryption and the retail key the build passes as WWE_XEX_RETAIL_KEY;
// S111 NODENAMES review moved that reader there so the viewer reads other guest ranges with it too). Built without the key, FromXex fails
// and the viewer falls back.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "xex_image.h"

namespace assets::stance_table {

constexpr uint32_t kImageBase = 0x82000000;  // (the image base the guest addresses assume; FromXex reads the header's own)
constexpr uint32_t kTableAddr = 0x82029A58;
constexpr size_t kMaxRows = 200;              // the end marker must come within this many rows (this disc: 103)

// Rows from `n` bytes at the table's start. Strict: first id 100, every act 0 or 29000-29022, ids ascending, the 0xFFFF end within
// kMaxRows rows; anything else = not this table (nothing is kept).
inline bool ParseRows(const uint8_t* p, size_t n, std::map<int, std::vector<int>>& rows, std::string& why) {
  rows.clear();
  int prev = -1;
  for (size_t r = 0; r < kMaxRows && (r + 1) * 8 <= n; ++r) {
    auto h = [&](int k) { return int(p[r * 8 + 2 * k]) << 8 | p[r * 8 + 2 * k + 1]; };
    if (h(0) == 0xFFFF) {
      if (r == 0) break;
      return true;
    }
    if ((r == 0 && h(0) != 100) || h(0) <= prev) break;
    prev = h(0);
    std::vector<int>& acts = rows[h(0)];
    for (int k = 1; k < 4; ++k) {
      if (h(k) == 0) continue;
      if (h(k) < 29000 || h(k) > 29022) return rows.clear(), why = "stance table: act " + std::to_string(h(k)) + " out of range", false;
      acts.push_back(h(k));
    }
  }
  rows.clear();
  why = "stance table not found (first id / order / end marker)";
  return false;
}

// The table's bytes (kMaxRows * 8) from a whole default.xex. False + why when the file is not a supported XEX2.
inline bool FromXex(const std::vector<uint8_t>& x, std::vector<uint8_t>& out, std::string& why) {
  xex::Layout layout;
  if (!xex::Parse(x, layout, why)) return false;
  std::vector<uint8_t> img(kMaxRows * 8, 0);
  if (!xex::Read(x, layout, kTableAddr, img.size(), img.data(), why)) return false;
  out = std::move(img);
  return true;
}

}  // namespace assets::stance_table
