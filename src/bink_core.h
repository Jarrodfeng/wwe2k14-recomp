// wwe2k14 - the game's own Bink as a decoder: the pure part (S112 BINKSERVE1; docs\research\s112\TRONBUILD.md option 4).
//
// No rex / guest includes: the host unit tools\tests\bink_core_test.cpp runs THESE functions. The guest side (BinkOpen ... BinkClose
// through the game's recompiled RAD code) is src\bink_serve.h; the tron export (src\tron_export.h) and the headless self-test
// (--wwe2k14_bink_selftest) share both, so a movie is found, copied out of guest memory and turned into a picture one way only.
//   Planes        one decoded frame on the host (Y full size, U = cB / V = cR half size, optional alpha), tight rows
//   CopyRows      a pitched plane (Bink's rows are padded to 128) -> tight rows
//   ToRgba        Planes -> RGBA8 through the game's own movie matrix (src\renderer_scene\yuv_rgba.h YuvaToRgba)
//   TronNumbers / PickTron / TronPath      which titantron (GAME:\movies\titantron\NNN.bik2)
//   ParseMediaDir / PickMedia / SwapWords  the stage movies in the evtmov pacs (opened from memory, every word byte-swapped)
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "renderer_scene/yuv_rgba.h"

namespace wwe2k14::bink {

struct Planes {  // one decoded frame on the host
  uint32_t w = 0, h = 0;          // visible size
  std::vector<uint8_t> y, u, v;   // y: w*h; u (cB) / v (cR): (w/2)*(h/2), w and h even
  std::vector<uint8_t> a;         // w*h opacity (0 = clear) when the movie has alpha (the title reveals), else empty
};

// `rows` rows of `width` bytes from a source whose rows are `pitch` bytes apart into tight rows.
inline void CopyRows(uint8_t* dst, const uint8_t* src, uint32_t width, uint32_t rows, uint32_t pitch) {
  for (uint32_t r = 0; r < rows; ++r) std::memcpy(dst + size_t(r) * width, src + size_t(r) * pitch, width);
}

// The mean of the Y plane (16 = black in limited range).
inline double MeanLuma(const Planes& f) {
  if (f.y.empty()) return 0;
  uint64_t s = 0;
  for (uint8_t v : f.y) s += v;
  return double(s) / f.y.size();
}

// True when no luma byte was written: our plane buffers start zeroed (Memory::SystemHeapAlloc zeroes), and a decoded black is Y 16 (limited
// range), so an all-zero Y plane means Bink decoded nothing into the buffer it named (the self-test's "decode" check).
inline bool NoPicture(const Planes& f) {
  return std::all_of(f.y.begin(), f.y.end(), [](uint8_t v) { return v == 0; });
}

// Planes -> RGBA8 (w * h * 4, byte 0 = R) through the game's own movie matrix (BT.601 limited range with the game's constants,
// src\renderer_scene\yuv_rgba.h YuvaToRgba); u is the blue difference (cB), v the red (cR). False for an odd or empty size or a short plane.
inline bool ToRgba(const Planes& f, std::vector<uint8_t>& out) {
  if (f.w == 0 || f.h == 0 || (f.w & 1) || (f.h & 1)) return false;
  const size_t luma = size_t(f.w) * f.h, chroma = size_t(f.w / 2) * (f.h / 2);
  if (f.y.size() < luma || f.u.size() < chroma || f.v.size() < chroma || (!f.a.empty() && f.a.size() < luma)) return false;
  rdr_scene::rf::c::YuvPlanes p;
  p.w = f.w, p.h = f.h;
  p.y = f.y.data(), p.y_pitch = f.w;
  p.cb = f.u.data(), p.cb_pitch = f.w / 2;
  p.cr = f.v.data(), p.cr_pitch = f.w / 2;
  if (!f.a.empty()) p.a = f.a.data(), p.a_pitch = f.w;
  return rdr_scene::rf::c::YuvaToRgba(p, out);
}

// ---- titantrons

// The tron numbers in a listing of the titantron folder: every NNN.bik2 (digits only, the extension in any case).
inline std::set<int> TronNumbers(const std::vector<std::string>& names) {
  std::set<int> out;
  for (const std::string& name : names) {
    const std::filesystem::path p(name);
    const std::string stem = p.stem().string();
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (ext == ".bik2" && !stem.empty() && std::all_of(stem.begin(), stem.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
      out.insert(std::atoi(stem.c_str()));
  }
  return out;
}

// `want` when it is listed, the lowest listed number when want < 0, else -1.
inline int PickTron(const std::set<int>& have, int want) {
  if (want >= 0) return have.count(want) ? want : -1;
  return have.empty() ? -1 : *have.begin();
}

inline std::string TronPath(int tron) { return "GAME:\\movies\\titantron\\" + std::to_string(tron) + ".bik2"; }

// ---- stage movies (Session 97: pac\evt\evtmov*.pac hold Bink files the game opens from a buffer)

inline constexpr const char* kMediaPacs[] = {"evtmov", "evtmov2", "evtmov2_2", "evtmov3"};
inline std::string MediaPacPath(const char* name) { return std::string("game:\\pac\\evt\\") + name + ".pac"; }
inline constexpr size_t kMediaDirBytes = 0x4000;  // the pac's header

struct MediaEntry {
  std::string pac, group, key;  // pac: guest path; group: MOV / MOVT / MVSW / ...; key: M005
  uint64_t offset = 0;
};
inline std::string MediaStem(const MediaEntry& e) { return e.group + "_" + e.key; }

// The directory of one evtmov pac (16 KB header "EPAC"): at 0x800 group records {tag4, words, pad4} then words/3 records
// {name4, offset in 2 KB sectors from 0x4000, size/256} (S97 reader, stage_video.md section 1). Group "MOV " is written MOV.
inline void ParseMediaDir(const uint8_t* hd, size_t n, const std::string& pac, std::vector<MediaEntry>& out) {
  if (n < 0x800 + 12 || std::memcmp(hd, "EPAC", 4) != 0) return;
  auto le = [&](size_t o) { uint32_t v; std::memcpy(&v, hd + o, 4); return v; };
  size_t p = 0x800;
  while (p + 12 <= n && hd[p] == 'M') {
    std::string group(reinterpret_cast<const char*>(hd + p), 4);
    while (!group.empty() && (group.back() == ' ' || group.back() == '\0')) group.pop_back();
    const uint32_t words = le(p + 4);
    p += 12;
    for (uint32_t r = 0; r < words / 3 && p + 12 <= n; ++r, p += 12) {
      MediaEntry e;
      e.pac = pac, e.group = group, e.key.assign(reinterpret_cast<const char*>(hd + p), 4);
      e.offset = 0x4000 + uint64_t(le(p + 4)) * 2048;
      out.push_back(e);
    }
  }
}

// The index of the movie named `want` ("GROUP_Mnnn"), the first one when want is empty, else -1.
inline int PickMedia(const std::vector<MediaEntry>& list, const std::string& want) {
  if (want.empty()) return list.empty() ? -1 : 0;
  for (size_t i = 0; i < list.size(); ++i)
    if (MediaStem(list[i]) == want) return int(i);
  return -1;
}

// A memory movie's first 11 words start with a Bink tag (Bink 1 "BIK", Bink 2 "KB2").
inline bool IsBinkTag(const void* head) { return std::memcmp(head, "BIK", 3) == 0 || std::memcmp(head, "KB2", 3) == 0; }

// The guest copy of a memory movie: every 32-bit word byte-swapped (bytes 0<->3, 1<->2), as the game's loop in sub_82806020 does.
// `padded` is a multiple of 4.
inline void SwapWords(const uint8_t* src, uint8_t* dst, size_t padded) {
  for (size_t i = 0; i < padded; i += 4) dst[i] = src[i + 3], dst[i + 1] = src[i + 2], dst[i + 2] = src[i + 1], dst[i + 3] = src[i];
}

}  // namespace wwe2k14::bink
