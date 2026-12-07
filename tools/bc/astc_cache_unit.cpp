// S115 ASTCDEVCHECK (docs\research\s115\ASTCDEVCHECK.md): the unit of the ASTC cache, the encode pool, the encoder's output golden and the device decode check's
// host half (std only: src\renderer\astc_cache.h, encode_pool.h, bc_astc.h, bc_astc_selfcheck.h, astc_decode.h). Built and run by tools\bc\bc_astc_check.py.
//   astc_cache_unit [--plant 1|2] plant 1 (the twin): the golden is taken of the encoder with its weights in reversed texel order (bc_astc.h plant 1): an
//                                 output change without a kOutputVersion / kOutputGolden bump; the golden line must FAIL.
//                                 plant 2 (the review's twin): the placeholder is transparent black (the landed form); the preview line must FAIL.
// Lines PASS / FAIL; the last "N checks, M failed".
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "../../src/renderer/astc_cache.h"
#include "../../src/renderer/bc_astc_selfcheck.h"
#include "../../src/renderer/encode_pool.h"

namespace {

int g_checks = 0, g_failed = 0, g_plant = 0;
void Report(const std::string& name, bool ok, const std::string& evidence) {
  ++g_checks;
  if (!ok) ++g_failed;
  std::printf("%s  %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), evidence.c_str());
}
std::string Hex64(uint64_t v) {
  char b[24];
  std::snprintf(b, sizeof b, "0x%016llxull", static_cast<unsigned long long>(v));
  return b;
}

namespace sc = rdr::bc::astc::selfcheck;
namespace cache = rdr::astc_cache;
namespace fs = std::filesystem;

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (std::string(argv[i]) == "--plant" && i + 1 < argc) g_plant = std::atoi(argv[++i]);
  const sc::Set set = sc::MakeSet();

  {  // the encoder's output golden: an output change cannot land without kOutputVersion and kOutputGolden moving together
    uint64_t h = sc::Fnv64(set.cpu.data(), set.cpu.size());
    if (g_plant == 1) {
      std::vector<uint8_t> moved;
      for (const sc::Level& l : set.levels) {
        const size_t at = moved.size();
        moved.resize(at + rdr::bc::astc::ConvertedBytes(l.w, l.h));
        rdr::bc::astc::Convert(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, moved.data() + at, 1);
      }
      h = sc::Fnv64(moved.data(), moved.size());
    }
    Report("golden", h == rdr::bc::astc::kOutputGolden,
           std::to_string(set.blocks()) + " blocks of MakeSet hash to " + Hex64(h) + ", bc_astc.h kOutputGolden " + Hex64(rdr::bc::astc::kOutputGolden) + " (version " +
               std::to_string(rdr::bc::astc::kOutputVersion) + "): " + (h == rdr::bc::astc::kOutputGolden ? "the encoder's output is unchanged" : "the OUTPUT CHANGED: bump kOutputVersion and set kOutputGolden to the new hash"));
  }
  {  // item 0 in code: every block the encoder makes is one of its known modes, and the spec decoder takes it as legal (no error colour)
    size_t other = 0, illegal = 0;
    uint32_t per_mode[sc::kModes + 1] = {};
    for (size_t n = 0; n < set.blocks(); ++n) {
      const int m = sc::ModeOf(&set.cpu[n * 16]);
      ++per_mode[m], other += m == sc::kModes;
      uint16_t out[64];
      illegal += rdr::astc_ref::Decode4x4(&set.cpu[n * 16], out) != rdr::astc_ref::kOk;
    }
    std::string modes;
    for (int m = 0; m < sc::kModes; ++m) modes += std::string(" ") + sc::ModeName(m) + " " + std::to_string(per_mode[m]);
    bool all = true;
    for (int m = 0; m < sc::kModes; ++m) all = all && per_mode[m] > 0;
    Report("modes.legal", other == 0 && illegal == 0 && all, std::to_string(illegal) + " illegal, " + std::to_string(other) + " of no known mode; per mode:" + modes);
    // the decoder's own illegal checks (planted blocks): it must give the error colour for them
    uint8_t b[16];
    uint16_t out[64];
    std::memcpy(b, &set.cpu[0], 16);
    for (size_t n = 0; n < set.blocks(); ++n)
      if (sc::ModeOf(&set.cpu[n * 16]) == sc::kDualW3) { std::memcpy(b, &set.cpu[n * 16], 16); break; }
    b[1] |= 0x18;   // partitions - 1 = 3 (bits 11-12) on a dual-plane block: dual plane with 4 partitions
    const int e1 = rdr::astc_ref::Decode4x4(b, out);
    uint8_t r[16] = {};   // bits 0-3 = 0 with bits 0-1 = 0: a reserved block mode
    const int e2 = rdr::astc_ref::Decode4x4(r, out);
    const bool magenta = out[0] == 0xFFFF && out[1] == 0 && out[2] == 0xFFFF && out[3] == 0xFFFF;
    Report("modes.illegal_caught", e1 == rdr::astc_ref::kDualFourPartitions && e2 == rdr::astc_ref::kReservedMode && magenta,
           "dual plane with 4 partitions -> error " + std::to_string(e1) + ", reserved mode -> error " + std::to_string(e2) + (magenta ? ", the error colour" : ", NOT the error colour"));
  }
  {  // S115 ASTCDEVCHECK review: what a cache miss shows while the pool encodes it (bc_astc.h PreviewRange, astc_encode.inc AstcLevel): every block ONE colour (a void-extent
     // block), the alpha-weighted mean of its 16 texels as bc_decode.h decodes them (worked out here apart), so never a hole where the block has texels; a block the
     // encoder makes one colour gets the very bytes Convert makes (the level does not change look when the real one lands).
    size_t blocks = 0, not_void = 0, off = 0, one_colour = 0, one_differs = 0, odd = 0;
    double worst = 0;
    for (const sc::Level& l : set.levels) {
      const size_t nb = rdr::bc::astc::ConvertedBytes(l.w, l.h) / 16;
      odd += (l.w % 4) != 0 || (l.h % 4) != 0;
      std::vector<uint8_t> prev(nb * 16), conv(nb * 16), rgba(size_t(l.w) * l.h * 4);
      if (g_plant == 2) {
        static constexpr uint8_t kClear[4] = {0, 0, 0, 0};
        for (size_t n = 0; n < nb; ++n) rdr::bc::astc::detail::EmitConstant(kClear, &prev[n * 16]);
      } else {
        rdr::bc::astc::PreviewRange(l.format, l.blocks.data(), l.blocks.size(), 0, nb, prev.data());
      }
      rdr::bc::astc::Convert(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, conv.data());
      rdr::bc::Decode(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, rgba.data());
      const size_t bw = (l.w + 3) / 4;
      for (size_t n = 0; n < nb; ++n, ++blocks) {
        not_void += sc::ModeOf(&prev[n * 16]) != sc::kVoidExtent;
        uint16_t got[64];
        rdr::astc_ref::Decode4x4(&prev[n * 16], got);
        double sa = 0, sw[3] = {}, s[3] = {};
        for (int p = 0; p < 16; ++p) {
          const uint8_t* t = &rgba[(((n / bw) * 4 + size_t(p / 4)) * l.w + (n % bw) * 4 + size_t(p % 4)) * 4];
          sa += t[3];
          for (int c = 0; c < 3; ++c) sw[c] += double(t[3]) * t[c], s[c] += t[c];
        }
        const double want[4] = {sa > 0 ? sw[0] / sa : s[0] / 16, sa > 0 ? sw[1] / sa : s[1] / 16, sa > 0 ? sw[2] / sa : s[2] / 16, sa / 16};
        double d = 0;
        for (int c = 0; c < 4; ++c) d = std::fmax(d, std::fabs(got[c] / 257.0 - want[c]));
        worst = std::fmax(worst, d), off += d > 1.0;
        const bool one = sc::ModeOf(&conv[n * 16]) == sc::kVoidExtent;
        one_colour += one, one_differs += one && std::memcmp(&conv[n * 16], &prev[n * 16], 16) != 0;
      }
    }
    char w[32];
    std::snprintf(w, sizeof w, "%.2f", worst);
    Report("preview", odd == 0 && not_void == 0 && off == 0 && one_colour > 0 && one_differs == 0,
           std::to_string(blocks) + " blocks: " + std::to_string(not_void) + " not one colour, " + std::to_string(off) + " off the texels' alpha-weighted mean by more than 1 level (worst " + w +
               "); " + std::to_string(one_differs) + " of the " + std::to_string(one_colour) + " one-colour blocks differ from Convert's bytes");
  }
  {  // the pool's ranges give the same bytes as one Convert, and every task runs
    rdr::EncodePool pool(4);
    const sc::Level& l = set.levels[2];
    const size_t blocks = rdr::bc::astc::ConvertedBytes(l.w, l.h) / 16;
    std::vector<uint8_t> whole(blocks * 16), parts(blocks * 16);
    rdr::bc::astc::Convert(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, whole.data());
    std::atomic<size_t> left{(blocks + 99) / 100};
    for (size_t first = 0; first < blocks; first += 100) {
      const size_t count = first + 100 < blocks ? 100 : blocks - first;
      pool.Submit([&, first, count] {
        rdr::bc::astc::ConvertRange(l.format, l.blocks.data(), l.blocks.size(), first, count, parts.data() + first * 16);
        left.fetch_sub(1);
      });
    }
    for (int i = 0; i < 10000 && left.load() != 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Report("pool.ranges", left.load() == 0 && whole == parts, std::to_string(blocks) + " blocks in ranges of 100 over 4 workers: " + (whole == parts ? "the same bytes as one Convert" : "DIFFERENT bytes"));
    std::atomic<int> ran{0};
    rdr::EncodePool stop(2);
    stop.Stop();
    stop.Submit([&] { ran.fetch_add(1); });
    Report("pool.stopped", ran.load() == 0 && stop.Stopping(), "a task submitted after Stop never runs");
  }
  {  // the cache: miss, hit, damaged, short, another version, leftovers, the cap
    const fs::path root = fs::temp_directory_path() / ("astc_cache_unit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const sc::Level& l = set.levels[0];
    const size_t expect = rdr::bc::astc::ConvertedBytes(l.w, l.h);
    const cache::Key k = cache::KeyOf(uint32_t(l.format), l.w, l.h, l.blocks.data(), l.blocks.size());
    std::vector<uint8_t> enc(expect), got;
    rdr::bc::astc::Convert(l.format, l.blocks.data(), l.blocks.size(), l.w, l.h, enc.data());
    cache::Open(root, 1);
    const bool miss = cache::Read(root, 1, k, expect, got) == cache::Got::kAbsent;
    const bool wrote = cache::Write(root, 1, k, enc.data(), enc.size());
    const bool hit = cache::Read(root, 1, k, expect, got) == cache::Got::kHit && got == enc;
    Report("cache.miss_then_hit", miss && wrote && hit, std::string("absent before the write: ") + (miss ? "yes" : "NO") + "; written: " + (wrote ? "yes" : "NO") + "; read back the same bytes: " + (hit ? "yes" : "NO"));
    bool no_tmp = true;
    for (const auto& e : fs::recursive_directory_iterator(root)) no_tmp = no_tmp && e.path().string().find(".tmp") == std::string::npos;
    Report("cache.no_half_file", no_tmp, "no .tmp file left after a write (written as .tmp, then renamed)");
    const fs::path file = cache::PathOf(root, 1, k);
    {
      std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
      f.seekp(std::streamoff(sizeof(cache::Header) + 100));
      const char x = 0x5A;
      f.write(&x, 1);
    }
    const bool damaged = cache::Read(root, 1, k, expect, got) == cache::Got::kDamaged && !fs::exists(file);
    Report("cache.damaged", damaged, "a payload byte changed: read as damaged and the file deleted (the level is encoded again, never shown)");
    cache::Write(root, 1, k, enc.data(), enc.size());
    fs::resize_file(file, fs::file_size(file) - 16);
    const bool shortened = cache::Read(root, 1, k, expect, got) == cache::Got::kDamaged && !fs::exists(file);
    Report("cache.short", shortened, "a file 16 bytes short: read as damaged and deleted");
    cache::Write(root, 1, k, enc.data(), enc.size());
    const cache::Key other_src = cache::KeyOf(uint32_t(l.format), l.w, l.h, l.blocks.data(), l.blocks.size() - 8);
    const bool keyed = cache::Read(root, 1, other_src, expect, got) == cache::Got::kAbsent;
    Report("cache.keyed_by_source", keyed && k.hash != other_src.hash, "other source bytes: another key, a miss");
    { std::ofstream(cache::VersionDir(root, 1) / "00" / "left.astc.tmp7") << "x"; }
    const uint64_t files = cache::Open(root, 1);
    const bool kept = cache::Read(root, 1, k, expect, got) == cache::Got::kHit && files == 1 && !fs::exists(cache::VersionDir(root, 1) / "00" / "left.astc.tmp7");
    Report("cache.same_version_kept", kept, std::to_string(files) + " file(s) counted at start with the same encoder version (an app update with the same encoder): kept and read; a killed run's .tmp removed");
    cache::Open(root, 2);
    const bool version = !fs::exists(cache::VersionDir(root, 1)) && cache::Read(root, 2, k, expect, got) == cache::Got::kAbsent;
    Report("cache.version_change", version, "a new encoder output version: the old version's folder removed, the level a miss (encoded once again)");
    cache::g_used.store(cache::kCapBytes, std::memory_order_relaxed);
    const bool capped = !cache::Write(root, 2, k, enc.data(), enc.size()) && !fs::exists(cache::PathOf(root, 2, k));
    cache::g_used.store(0, std::memory_order_relaxed);
    Report("cache.cap", capped, "at the cap nothing more is written (the level is still encoded and shown)");
    std::error_code ec;
    fs::remove_all(root, ec);
  }
  {  // the device decode check's host half: a device that decodes as the reference passes; a planted texel is named with its mode
    std::vector<uint8_t> rgba(size_t(sc::kRowBlocks) * 4 * 4 * ((set.blocks() + sc::kRowBlocks - 1) / sc::kRowBlocks) * 4, 0);
    const size_t pitch = size_t(sc::kRowBlocks) * 16;
    for (size_t n = 0; n < set.blocks(); ++n) {
      uint16_t ref[64];
      rdr::astc_ref::Decode4x4(&set.cpu[n * 16], ref);
      for (int p = 0; p < 16; ++p)
        for (int c = 0; c < 4; ++c) rgba[((n / sc::kRowBlocks) * 4 + size_t(p >> 2)) * pitch + ((n % sc::kRowBlocks) * 4 + size_t(p & 3)) * 4 + size_t(c)] = uint8_t((ref[p * 4 + c] * 255u + 32767u) / 65535u);
    }
    sc::Check clean;
    sc::CompareDecode(clean, set, rgba.data());
    const std::string line = sc::Line(clean);
    Report("decode.clean", clean.decode_bad == 0 && clean.blocks == set.blocks() && line.find("modes decoded otherwise: none") != std::string::npos, line);
    const int planted = sc::PlantDecode(set, rgba.data());
    sc::Check bad;
    sc::CompareDecode(bad, set, rgba.data());
    const std::string bline = sc::Line(bad);
    Report("decode.planted", planted != sc::kModes && bad.decode_bad == 1 && bline.find(std::string(sc::ModeName(planted)) + " 1/") != std::string::npos && !bad.first.empty(),
           bline + " | first: " + bad.first);
    sc::Check off;
    off.not_run = "no blit from ASTC 4x4";
    Report("decode.not_run", sc::Line(off) == "[rdr][astc-selfcheck] device decode not checked (no blit from ASTC 4x4)", sc::Line(off));
  }
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
