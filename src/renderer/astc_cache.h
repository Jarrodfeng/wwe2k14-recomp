// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): the player's ASTC cache. On a device that samples ASTC but not BC, every BC1-BC3 level is made ASTC 4x4 by
// bc_astc.h ONCE on this device, from the player's own files, and kept here for good (never shipped: rule 1): every later load of that level reads its blocks from
// here with no encode. The cache lives in the game's cache root (runtime()->cache_root() / renderer_astc: <save folder>\cache on Android, beside the shader caches;
// <user data or shared root>\cache on a PC), which no update of the app, the launcher or the release zip removes.
// Layout: <root>\v<kOutputVersion>\<first two hex of the hash>\<16 hex hash>_<format>_<w>x<h>.astc = a 48-byte Header, then the level's ASTC blocks. The key is the
// hash of the BC source bytes with the format and size; the version is bc_astc.h kOutputVersion (the encoder's OUTPUT, not the app's): an encoder whose bytes
// change re-encodes once, an app update with the same encoder keeps every file. A file is written as <name>.tmp<n> then renamed: never a half file under its name.
// A file whose size, header or payload hash does not match is deleted and the level encoded again (a miss), never shown. Folders of other versions are removed at
// start (DropOtherVersions). The cache stops growing at kCapBytes (a full game's BC textures are ~1.3 GB of ASTC; the note's section "Size").
// Std only (the unit tools\bc\astc_cache_unit.cpp runs every case: hit, miss, damaged, short, another version).
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace rdr::astc_cache {

// The encode pool's own UpdateImage (astc_encode.inc AstcFinish): the job's serial (0 = an ordinary call). The data is the level's ASTC blocks already, and it is staged only
// while that serial is still its level's newest (Renderer::Impl::AstcClaim, decided with the push under astc_mu).
inline thread_local uint64_t t_level_serial = 0;
inline std::atomic<uint32_t> g_pending{0};         // encode jobs alive (impl_state.inc AstcJob: made at a miss, gone once its level is staged, found stale or dropped at shutdown): the scene start waits for 0 (live_scene_draw.cpp PublishStartWait)
inline std::atomic<uint64_t> g_hits{0}, g_misses{0}, g_inline{0}, g_writes{0}, g_damaged{0}, g_superseded{0}, g_unwritten{0};
inline std::atomic<uint64_t> g_used{0};            // bytes under this version's folder (counted at start, then by each write)

constexpr size_t kInlineBlocks = 64;      // a level under this (16 x 16 texels and less: at most 21 blocks a texture) is encoded on the caller, never cached
constexpr size_t kChunkBlocks = 1024;     // the encode pool's range (~1 ms on a PC core, a few on a phone's)
constexpr uint64_t kCapBytes = 3ull << 30;

// 64-bit hash of the BC source (not a security hash): 8-byte words through a multiply-rotate mix, the tail bytes, then a final avalanche.
inline uint64_t Hash64(const uint8_t* p, size_t n, uint64_t seed) {
  constexpr uint64_t k1 = 0x9E3779B185EBCA87ull, k2 = 0xC2B2AE3D27D4EB4Full;
  uint64_t h = seed ^ (uint64_t(n) * k1);
  size_t i = 0;
  for (; i + 8 <= n; i += 8) {
    uint64_t w;
    std::memcpy(&w, p + i, 8);
    w *= k2, w = (w << 31) | (w >> 33), w *= k1;
    h ^= w, h = ((h << 27) | (h >> 37)) * k1 + 0x52DCE729;
  }
  for (; i < n; ++i) h = (h ^ (uint64_t(p[i]) * k1)) * k2, h = (h << 11) | (h >> 53);
  h ^= h >> 33, h *= k2, h ^= h >> 29, h *= k1, h ^= h >> 32;
  return h;
}

struct Key {
  uint64_t hash = 0;
  uint32_t format = 0, w = 0, h = 0, src_bytes = 0;
};
inline Key KeyOf(uint32_t format, uint32_t w, uint32_t h, const uint8_t* src, size_t src_bytes) {
  Key k;
  k.format = format, k.w = w, k.h = h, k.src_bytes = uint32_t(src_bytes);
  k.hash = Hash64(src, src_bytes, (uint64_t(format) << 48) ^ (uint64_t(w) << 24) ^ h);
  return k;
}

struct Header {
  char magic[4] = {'R', 'A', 'S', 'T'};
  uint32_t version = 0, format = 0, w = 0, h = 0, src_bytes = 0;
  uint64_t src_hash = 0, payload_bytes = 0, payload_hash = 0;
};
static_assert(sizeof(Header) == 48, "the file's header is 48 bytes");

inline std::filesystem::path VersionDir(const std::filesystem::path& root, uint32_t version) { return root / ("v" + std::to_string(version)); }
inline std::filesystem::path PathOf(const std::filesystem::path& root, uint32_t version, const Key& k) {
  char name[96];
  std::snprintf(name, sizeof name, "%016llx_%u_%ux%u.astc", static_cast<unsigned long long>(k.hash), k.format, k.w, k.h);
  char shard[4];
  std::snprintf(shard, sizeof shard, "%02x", unsigned(k.hash >> 56));
  return VersionDir(root, version) / shard / name;
}

enum class Got { kHit, kAbsent, kDamaged };

// The level's blocks (exactly `expect` bytes) into `out`. A file that is there but wrong is deleted (kDamaged): the caller encodes again.
inline Got Read(const std::filesystem::path& root, uint32_t version, const Key& k, size_t expect, std::vector<uint8_t>& out) {
  const std::filesystem::path path = PathOf(root, version, k);
  std::error_code ec;
  const uintmax_t size = std::filesystem::file_size(path, ec);
  if (ec) return Got::kAbsent;
  bool ok = size == sizeof(Header) + expect;
  Header head;
  if (ok) {
    std::ifstream in(path, std::ios::binary);
    out.resize(expect);
    ok = in.read(reinterpret_cast<char*>(&head), sizeof head) && in.read(reinterpret_cast<char*>(out.data()), std::streamsize(expect));
  }
  ok = ok && std::memcmp(head.magic, "RAST", 4) == 0 && head.version == version && head.format == k.format && head.w == k.w && head.h == k.h &&
       head.src_bytes == k.src_bytes && head.src_hash == k.hash && head.payload_bytes == expect && head.payload_hash == Hash64(out.data(), expect, 0);
  if (ok) return Got::kHit;
  out.clear();
  std::filesystem::remove(path, ec);
  return Got::kDamaged;
}

// Written as <name>.tmp<n> and renamed into place. False (nothing left behind) when the folder or the file cannot be written, or the cap is reached.
inline bool Write(const std::filesystem::path& root, uint32_t version, const Key& k, const uint8_t* data, size_t n) {
  if (g_used.load(std::memory_order_relaxed) + n + sizeof(Header) > kCapBytes) return false;
  static std::atomic<uint64_t> serial{0};
  // S115 ASTCDEVCHECK review: the .tmp name carries a per-process salt too, so two processes on one cache never write the same .tmp (a mixed file would only be read as damaged).
  static const uint64_t salt = [] {
    const uint64_t t = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) ^ uint64_t(reinterpret_cast<uintptr_t>(&serial));
    return Hash64(reinterpret_cast<const uint8_t*>(&t), sizeof t, 0x7A57);
  }();
  const std::filesystem::path path = PathOf(root, version, k);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path tmp = path;
  char tag[40];
  std::snprintf(tag, sizeof tag, ".tmp%08x_%llu", unsigned(salt), static_cast<unsigned long long>(serial.fetch_add(1, std::memory_order_relaxed)));
  tmp += tag;
  Header head;
  head.version = version, head.format = k.format, head.w = k.w, head.h = k.h, head.src_bytes = k.src_bytes;
  head.src_hash = k.hash, head.payload_bytes = n, head.payload_hash = Hash64(data, n, 0);
  bool ok;
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    ok = bool(o.write(reinterpret_cast<const char*>(&head), sizeof head)) && bool(o.write(reinterpret_cast<const char*>(data), std::streamsize(n)));
    o.close();
    ok = ok && !o.fail();
  }
  if (ok) std::filesystem::rename(tmp, path, ec), ok = !ec;
  if (!ok) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  g_used.fetch_add(n + sizeof(Header), std::memory_order_relaxed);
  return true;
}

// At start: the folders of other encoder versions go (their files can never be read again), and this version's bytes are counted for the cap. A ".tmp" left by a
// killed run is removed. Returns the files counted.
inline uint64_t Open(const std::filesystem::path& root, uint32_t version) {
  std::error_code ec;
  const std::string keep = "v" + std::to_string(version);
  for (std::filesystem::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    const bool ours = name.size() > 1 && name[0] == 'v' && name.find_first_not_of("0123456789", 1) == std::string::npos;
    if (ours && name != keep) std::filesystem::remove_all(it->path(), ec), ec.clear();
  }
  uint64_t files = 0, bytes = 0;
  for (std::filesystem::recursive_directory_iterator it(VersionDir(root, version), ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    if (it->path().filename().string().find(".tmp") != std::string::npos) {   // (the file's own name: a cache root whose path holds ".tmp" keeps its files)
      std::error_code rm;
      std::filesystem::remove(it->path(), rm);
      continue;
    }
    ++files, bytes += it->file_size(ec);
    ec.clear();
  }
  g_used.store(bytes, std::memory_order_relaxed);
  return files;
}

}  // namespace rdr::astc_cache
