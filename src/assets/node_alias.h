// S103 W2B: the node-name alias table of the game's "find the owner's node by name", sub_82BD24C8 (docs\agents\s103\W2_ADV.md row 1b). The SUBM component maps each piece node through that lookup
// (sub_8259E720 0x8259EC3C / 0x8259EC6C): the name itself in the owner's node table first; when it is absent and its first byte is a-z (0x82BD2A2C-0x82BD2A44), the `to` name of the table's pair (a `to` of
// "null" = -1); not found = -1. 42 (from, to) pairs, table at 0x8392DDC0, stride 32 (from 16 bytes, to 16 bytes), filled once (guard word 0x8392DDA8 bit 2) from string constants of the image by the copy
// sub_82C35118 (at most 15 bytes into a zeroed 16-byte buffer). A name whose `to` is not a node of the owner is -1 as well; four `to`s are 16-byte copies of the "null" buffer 0x8392DDB0, which the fill's
// first copy fills. [U] whether the game chains a second alias on the retry: this port retries once (a mismatch shows up as a tag difference: a skipped piece, never a wrong pose).
// S111 NODENAMES (CLAUDE.md rule 1: this header keeps no copy of the game's alias names): kNodeAliasSources holds each slot's SOURCE string addresses as tools\scene\w2b_alias_table.py --addresses decodes them from the fill
// (tools\scene\w2b_alias_check.py compares the two, and the names the C++ reader reads with the decoder's); the names are read once, at the first lookup, from the game's own image: guest memory in the game
// exe (src\assets\node_alias_guest.cpp installs that reader before main), the player's own default.xex in the Arena Viewer and every rig that links its seam (src\assets\view\loader_seam_game.cpp
// installs a reader over assets\xex_image.h; NODENAMES review), else the player's out\harness\index\image.bin (the same image as guest memory holds it, src\image_dump.h), searched from the working
// folder up. No image: the table is empty (every alias lookup misses: a piece's aliased node is appended as its own bone) and one stderr line says so; the viewer refuses a wrestler / prop load then
// (ViewerLoad's error). tools\lint\reader_hook_lint.py checks that each binary we ship links exactly one installer of NodeAliasImageReader.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../diag_log.h"   // S115 DIAGLOG

namespace assets {

// The `to` the game gives a pair with no node (its "null" buffer 0x8392DDB0, filled by the fill's first copy): the caller treats it as -1.
inline constexpr const char* kNodeAliasNone = "null";

struct NodeAliasSource { uint32_t from, to; };   // guest addresses of the two strings slot k copies
inline constexpr NodeAliasSource kNodeAliasSources[] = {
    {0x82004F70u, 0x82008E60u},  // slot 0
    {0x820087C0u, 0x82008E54u},  // slot 1
    {0x8200EEF0u, 0x82008E48u},  // slot 2
    {0x8200EEE8u, 0x82008E3Cu},  // slot 3
    {0x82008748u, 0x82008E28u},  // slot 4
    {0x8200EEDCu, 0x82008E18u},  // slot 5
    {0x8200EED0u, 0x82008E08u},  // slot 6
    {0x8200EEC8u, 0x82008DE8u},  // slot 7
    {0x8200EEC0u, 0x82008DC4u},  // slot 8
    {0x8200EEB4u, 0x82008DB4u},  // slot 9
    {0x8200EEA8u, 0x82008DA4u},  // slot 10
    {0x8200EEA0u, 0x82008D84u},  // slot 11
    {0x8200EE98u, 0x82008D60u},  // slot 12
    {0x8200EE90u, 0x82008D54u},  // slot 13
    {0x82008788u, 0x82008D3Cu},  // slot 14
    {0x82008740u, 0x82008D30u},  // slot 15
    {0x8200EE84u, 0x820088C8u},  // slot 16
    {0x8200EE7Cu, 0x82008D24u},  // slot 17
    {0x8200EE74u, 0x82008D0Cu},  // slot 18
    {0x82008738u, 0x82008D00u},  // slot 19
    {0x8200EE68u, 0x820088BCu},  // slot 20
    {0x820088B4u, 0x82007FA0u},  // slot 21
    {0x82004F5Cu, 0x82007FA0u},  // slot 22
    {0x820088ACu, 0x82007FA0u},  // slot 23
    {0x820088A4u, 0x82007FA0u},  // slot 24
    {0x82008898u, 0x82008DF8u},  // slot 25
    {0x8200888Cu, 0x82008D94u},  // slot 26
    {0x82008880u, 0x82008DDCu},  // slot 27
    {0x82008874u, 0x82008D78u},  // slot 28
    {0x82008868u, 0x82008D48u},  // slot 29
    {0x8200885Cu, 0x82008D18u},  // slot 30
    {0x82008850u, 0x82008DD0u},  // slot 31
    {0x82008844u, 0x82008D6Cu},  // slot 32
    {0x8200883Cu, 0x82008E34u},  // slot 33
    {0x8200EFECu, 0x8200F074u},  // slot 34
    {0x8200EFE0u, 0x8200F064u},  // slot 35
    {0x8200EFD4u, 0x8200F058u},  // slot 36
    {0x8200EFC8u, 0x8200F04Cu},  // slot 37
    {0x8200EFF8u, 0x8200F084u},  // slot 38
    {0x8200F004u, 0x8200F094u},  // slot 39
    {0x8200EFB0u, 0x8200F02Cu},  // slot 40
    {0x8200EFBCu, 0x8200F03Cu},  // slot 41
};
inline constexpr int kNodeAliasCount = int(sizeof kNodeAliasSources / sizeof kNodeAliasSources[0]);

// The guest range [lo, hi) that holds every source string's 16 read bytes (a reader that decodes a window once, assets\xex_image.h Window).
inline void NodeAliasSpan(uint32_t& lo, uint32_t& hi) {
  lo = 0xFFFFFFFFu, hi = 0;
  for (const NodeAliasSource& s : kNodeAliasSources)
    for (const uint32_t a : {s.from, s.to}) lo = a < lo ? a : lo, hi = a + 16 > hi ? a + 16 : hi;
}

// Reads the 16 bytes at a guest address of the game's image into `out`; false when it cannot. The game exe installs a guest-memory reader (node_alias_guest.cpp); unset = out\harness\index\image.bin.
using NodeAliasImageRead = bool (*)(uint32_t address, uint8_t out[16]);
inline NodeAliasImageRead& NodeAliasImageReader() {
  static NodeAliasImageRead read = nullptr;
  return read;
}

namespace node_alias_detail {

inline constexpr uint32_t kImageBase = 0x82000000u;   // image.bin byte 0 = guest address 0x82000000 (src\image_dump.h)

struct Names {
  char from[kNodeAliasCount][16] = {};
  char to[kNodeAliasCount][16] = {};
  bool ok = false;
};

inline std::FILE* OpenImageFile() {
  std::string dir = ".";
  for (int up = 0; up < 8; ++up, dir += "/..")
    if (std::FILE* f = std::fopen((dir + "/out/harness/index/image.bin").c_str(), "rb")) return f;
  return nullptr;
}

// One pass over the 42 slots with one source; false when a read fails or a `from` is empty.
inline bool ReadAll(Names& n, NodeAliasImageRead read, std::FILE* f) {
  const auto get = [&](uint32_t a, char dst[16]) -> bool {
    uint8_t b[16] = {};
    if (read) {
      if (!read(a, b)) return false;
    } else if (!f || std::fseek(f, long(a - kImageBase), SEEK_SET) != 0 || std::fread(b, 1, 16, f) != 16) {
      return false;
    }
    std::memset(dst, 0, 16);
    for (int i = 0; i < 15 && b[i]; ++i) dst[i] = char(b[i]);   // sub_82C35118: zero the 16 bytes, copy up to 15
    return true;
  };
  for (int k = 0; k < kNodeAliasCount; ++k)
    if (!get(kNodeAliasSources[k].from, n.from[k]) || !get(kNodeAliasSources[k].to, n.to[k]) || n.from[k][0] == 0) return false;
  return true;
}

inline Names Load() {
  Names n;
  if (const NodeAliasImageRead read = NodeAliasImageReader()) n.ok = ReadAll(n, read, nullptr);
  if (!n.ok) {
    if (std::FILE* f = OpenImageFile()) {
      n.ok = ReadAll(n, nullptr, f);
      std::fclose(f);
    }
  }
  if (!n.ok) {
    n = Names{};
    wwe2k14::diag::Print("[node_alias] the node-name alias pairs could not be read (no guest image, no out\\harness\\index\\image.bin): alias lookups miss");
  }
  return n;
}

inline const Names& Table() {
  static const Names names = Load();
  return names;
}

}  // namespace node_alias_detail

// The pairs read from the image: kNodeAliasCount, or 0 when the image could not be read.
inline int NodeAliasCount() { return node_alias_detail::Table().ok ? kNodeAliasCount : 0; }
inline const char* NodeAliasFrom(int k) { return node_alias_detail::Table().from[k]; }
inline const char* NodeAliasTo(int k) { return node_alias_detail::Table().to[k]; }

// The `to` name for `name`, or nullptr when the table has none for it (or the name does not start with a-z, the game's gate). kNodeAliasNone is returned as is: the caller treats it as -1.
inline const char* NodeAliasOf(const char* name) {
  if (!name || name[0] < 'a' || name[0] > 'z') return nullptr;
  const node_alias_detail::Names& t = node_alias_detail::Table();
  if (!t.ok) return nullptr;
  for (int k = 0; k < kNodeAliasCount; ++k)
    if (std::strncmp(t.from[k], name, 16) == 0) return t.to[k];
  return nullptr;
}

}  // namespace assets
