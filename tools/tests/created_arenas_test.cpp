// S115 TECAA (docs\research\s115\TECAA.md): the created-arena save reader (src\assets\created_arenas.h), proved without a game.
//   1. The frozen save mirror (out\bench\userdata_frozen, read in place, never written: its two save files are compared byte for byte before
//      and after): one created arena, slot 0 = id 200, "CUSTOM ARENA", CAEN 13 / CASD 3 / CARL 0, presentation arena 75, switches from the .car.
//   2. The TEST mirror out\bench\userdata_caa (when present): the part-switch word 0x12 (bits 1 and 4) switches screens 806 / 807 / 801 / 804 off.
//   3. RealBgOfCasd on our own bytes (byte 4 * CASD + 3; 99 past the table).
//   4. Planted twins, written to a scratch folder under out\ from the frozen mirror's bytes: a changed CASD byte, a cleared in-use word and a
//      truncated main save; each must make its NAMED check fail (or be refused with an error, never a crash). Then the user-data twins (S115
//      TECAA review): a bad ZLIB stream, a .car of the wrong size, a name without a terminator, and a second profile under a folder name
//      outside the ANSI code page (path::string() throws there: the reader names paths in UTF-8).
// tools\tests\created_arenas_test.ps1 builds and runs it: created_arenas_test.exe BENCH_ROOT (the folder holding out\bench) [SCRATCH].
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "assets/created_arenas.h"
#include "assets/stage_media.h"   // S115 TEVIEW: StageKeys (a created arena's screen keys)
#include "importer/deflate.h"

namespace fs = std::filesystem;
using assets::car::CreatedArena;
using assets::car::CreatedArenas;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}

static std::vector<uint8_t> Bytes(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static void Put(const fs::path& f, const std::vector<uint8_t>& b) {
  fs::create_directories(f.parent_path());
  std::ofstream out(f, std::ios::binary);
  out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
static void Le(std::vector<uint8_t>& b, size_t o, uint32_t v) {
  for (int i = 0; i < 4; ++i) b[o + size_t(i)] = uint8_t(v >> (8 * i));
}
// A save file's ZLIB block (LE 'ZLIB', 0x3012, packed size, size) holding `blob` (our own ZlibCompress).
static std::vector<uint8_t> ZlibBlock(const std::vector<uint8_t>& blob) {
  const std::vector<uint8_t> z = importer::deflate::ZlibCompress(blob);
  std::vector<uint8_t> b(16, 0);
  std::memcpy(b.data(), "ZLIB", 4);
  Le(b, 4, assets::car::kSaveZlibWord), Le(b, 8, uint32_t(z.size())), Le(b, 12, uint32_t(blob.size()));
  b.insert(b.end(), z.begin(), z.end());
  return b;
}

// The frozen mirror's expected arena; the names of the checks that fail.
static std::set<std::string> FrozenChecks(const CreatedArenas& r) {
  std::set<std::string> bad;
  auto need = [&](bool ok, const char* n) { if (!ok) bad.insert(n); };
  need(!r.profile.empty() && r.error.empty(), "frozen.profile_read");
  need(r.arenas.size() == 1, "frozen.one_arena");
  if (r.arenas.size() != 1) return bad;
  const CreatedArena& a = r.arenas[0];
  need(a.slot == 0 && a.arena_id == 200, "frozen.slot_id");
  need(a.name == "CUSTOM ARENA", "frozen.name");
  need(a.caen == 13 && a.casd == 3 && a.carl == 0, "frozen.parts");
  need(a.presentation_arena == 75 && a.era == 0, "frozen.presentation_era");
  need(a.parts_from_work && a.parts_off == 0 && a.ring_side_pick == 0 && a.pair_bits == 0 && a.note.empty(), "frozen.switches_from_work");
  need(a.ToSel(99).Key() == "car:200:13/3/0/99", "frozen.sel_key");
  return bad;
}

// A copy of the frozen profile under `dst` whose main save's blob was changed by `edit` (re-deflated: our own ZlibCompress).
template <class F>
static void Twin(const fs::path& frozen_prof, const fs::path& dst, F edit) {
  fs::remove_all(dst);
  const fs::path prof = dst / "B13EBABEBABEBABE" / assets::car::kSaveTitle / "00000001";
  fs::create_directories(prof);
  fs::copy(frozen_prof / "00CustomArena.car", prof / "00CustomArena.car", fs::copy_options::recursive);
  const std::vector<uint8_t> raw = Bytes(frozen_prof / "SaveData.dat" / "SaveData.Dat");
  std::vector<uint8_t> blob;
  std::string why;
  if (!assets::car::created_detail::Inflate(raw, blob, why)) return;
  edit(blob);
  const size_t at = assets::car::kSaveMainPrefix;
  const uint32_t old_packed = assets::car::created_detail::Le32(&raw[at + 8]);
  const std::vector<uint8_t> z = importer::deflate::ZlibCompress(blob);
  std::vector<uint8_t> out(raw.begin(), raw.begin() + long(at + 16));
  Le(out, at + 8, uint32_t(z.size())), Le(out, at + 12, uint32_t(blob.size()));
  out.insert(out.end(), z.begin(), z.end());
  out.insert(out.end(), raw.begin() + long(at + 16 + old_packed), raw.end());   // the bytes after the block, kept
  Put(prof / "SaveData.dat" / "SaveData.Dat", out);
}

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // a crash (a throw from the reader) still shows the checks before it
  if (argc < 2) {
    std::printf("usage: created_arenas_test BENCH_ROOT (the folder that holds out\\bench) [SCRATCH (the twins' folder; default BENCH_ROOT\\out\\created_arenas_test\\twins)]\n");
    return 2;
  }
  const fs::path bench = fs::path(argv[1]) / "out" / "bench";
  const fs::path frozen = bench / "userdata_frozen";
  const fs::path frozen_prof = frozen / "B13EBABEBABEBABE" / assets::car::kSaveTitle / "00000001";
  const fs::path f_main = frozen_prof / "SaveData.dat" / "SaveData.Dat", f_car = frozen_prof / "00CustomArena.car" / "SaveData.Dat";
  if (!fs::is_regular_file(f_main) || !fs::is_regular_file(f_car)) {
    std::printf("FAIL the frozen mirror's saves are missing under %s\n", frozen.string().c_str());
    return 1;
  }

  // ---- 1. the frozen mirror, read in place (read-only: compared before and after)
  const std::vector<uint8_t> before_main = Bytes(f_main), before_car = Bytes(f_car);
  const CreatedArenas fr = assets::car::ReadCreatedArenas(frozen);
  const std::set<std::string> bad = FrozenChecks(fr);
  for (const char* n : {"frozen.profile_read", "frozen.one_arena", "frozen.slot_id", "frozen.name", "frozen.parts", "frozen.presentation_era",
                        "frozen.switches_from_work", "frozen.sel_key"})
    Check(!bad.count(n), n);
  Check(assets::car::ReadCreatedArenas(frozen_prof).arenas.size() == 1, "frozen.profile_folder_as_root");
  Check(Bytes(f_main) == before_main && Bytes(f_car) == before_car, "frozen.save_unchanged (read-only)");
  if (!fr.arenas.empty()) {
    const CreatedArena& a = fr.arenas[0];
    std::printf("     frozen: id %d slot %d '%s' CAEN %u CASD %u CARL %u presentation %d era %d parts 0x%X (%s) ring-side %d\n", a.arena_id, a.slot,
                a.name.c_str(), a.caen, a.casd, a.carl, a.presentation_arena, a.era, a.parts_off, a.parts_from_work ? "work" : "card", a.ring_side_pick);
  }

  // ---- 2. the TEST mirror with two screen groups switched off (skipped when it is not there)
  const fs::path caa = bench / "userdata_caa";
  if (fs::is_directory(caa)) {
    const CreatedArenas c = assets::car::ReadCreatedArenas(caa);
    const bool one = c.arenas.size() == 1;
    Check(one && c.arenas[0].parts_off == 0x12 && c.arenas[0].parts_from_work, "caa.parts_word_0x12");
    Check(one && !c.arenas[0].ScreenOn(806) && !c.arenas[0].ScreenOn(807) && !c.arenas[0].ScreenOn(801) && !c.arenas[0].ScreenOn(804), "caa.screens_off");
    Check(one && c.arenas[0].ScreenOn(800) && c.arenas[0].ScreenOn(808) && c.arenas[0].ScreenOn(811) && c.arenas[0].ScreenOn(805), "caa.screens_on");
  } else {
    std::printf("skip caa.* (no out\\bench\\userdata_caa)\n");
  }

  // ---- 3. the real bg id from PRTS entry 1 (our own bytes)
  const uint8_t prts[8] = {0, 0, 0, 40, 0, 0, 0, 41};
  Check(assets::car::RealBgOfCasd(prts, 8, 0) == 40 && assets::car::RealBgOfCasd(prts, 8, 1) == 41, "prts.byte3_per_casd");
  Check(assets::car::RealBgOfCasd(prts, 8, 2) == 99 && assets::car::RealBgOfCasd(nullptr, 0, 0) == 99, "prts.fallback_99");

  // ---- 4. planted twins (scratch copies under out\; the frozen mirror is only read)
  const fs::path tmp = argc > 2 ? fs::path(argv[2]) : fs::path(argv[1]) / "out" / "created_arenas_test" / "twins";
  const size_t card0 = assets::car::kSavePayloadHeader + assets::car::kCardBase;
  auto twin_prof = [&](const char* name) { return tmp / name / "B13EBABEBABEBABE" / assets::car::kSaveTitle / "00000001"; };
  {
    Twin(frozen_prof, tmp / "control", [](std::vector<uint8_t>&) {});   // the rebuild itself keeps the save whole (else every twin fails vacuously)
    Check(FrozenChecks(assets::car::ReadCreatedArenas(tmp / "control")).empty(), "twin.control_rebuilt passes every frozen check");
  }
  {
    Twin(frozen_prof, tmp / "casd", [&](std::vector<uint8_t>& b) { b[card0 + 194] = 5; });
    const std::set<std::string> t = FrozenChecks(assets::car::ReadCreatedArenas(tmp / "casd"));
    Check(t.count("frozen.parts") == 1, "twin.changed_casd fails frozen.parts");
  }
  {
    Twin(frozen_prof, tmp / "unused", [&](std::vector<uint8_t>& b) { b[card0 + 56] = b[card0 + 57] = b[card0 + 58] = b[card0 + 59] = 0; });
    const std::set<std::string> t = FrozenChecks(assets::car::ReadCreatedArenas(tmp / "unused"));
    Check(t.count("frozen.one_arena") == 1, "twin.unused_card fails frozen.one_arena");
  }
  {
    Twin(frozen_prof, tmp / "trunc", [](std::vector<uint8_t>&) {});
    const fs::path m = tmp / "trunc" / "B13EBABEBABEBABE" / assets::car::kSaveTitle / "00000001" / "SaveData.dat" / "SaveData.Dat";
    std::vector<uint8_t> b = Bytes(m);
    b.resize(assets::car::kSaveMainPrefix + 40);
    Put(m, b);
    const CreatedArenas t = assets::car::ReadCreatedArenas(tmp / "trunc");
    Check(!t.error.empty() && t.arenas.empty(), "twin.truncated_save is refused (" + t.error + ")");
  }
  {
    Twin(frozen_prof, tmp / "badzlib", [](std::vector<uint8_t>&) {});
    const fs::path m = twin_prof("badzlib") / "SaveData.dat" / "SaveData.Dat";
    std::vector<uint8_t> b = Bytes(m);
    for (size_t k = assets::car::kSaveMainPrefix + 18; k < assets::car::kSaveMainPrefix + 80 && k < b.size(); ++k) b[k] = 0xFF;   // the deflate stream after its 2-byte header
    Put(m, b);
    const CreatedArenas t = assets::car::ReadCreatedArenas(tmp / "badzlib");
    Check(!t.error.empty() && t.arenas.empty(), "twin.bad_zlib_stream is refused (" + t.error + ")");
  }
  {
    Twin(frozen_prof, tmp / "carsize", [](std::vector<uint8_t>&) {});
    Put(twin_prof("carsize") / "00CustomArena.car" / "SaveData.Dat", ZlibBlock(std::vector<uint8_t>(100, 7)));
    const CreatedArenas t = assets::car::ReadCreatedArenas(tmp / "carsize");
    const bool one = t.arenas.size() == 1;
    Check(one && !t.arenas[0].parts_from_work && t.arenas[0].ring_side_pick == -1 && t.arenas[0].car_file.empty() && t.warnings.size() == 1,
          "twin.car_wrong_size keeps the card's switches with a warning (" + (t.warnings.empty() ? std::string() : t.warnings[0]) + ")");
  }
  {
    Twin(frozen_prof, tmp / "noterm", [&](std::vector<uint8_t>& b) { for (size_t k = 0; k < 67; ++k) b[card0 + 60 + k] = 'A'; });
    const CreatedArenas t = assets::car::ReadCreatedArenas(tmp / "noterm");
    Check(t.arenas.size() == 1 && t.arenas[0].name == std::string(67, 'A') && t.arenas[0].presentation_arena == 75, "twin.name_without_terminator stops at 67 bytes");
  }
  {
    Twin(frozen_prof, tmp / "unicode", [](std::vector<uint8_t>&) {});
    const fs::path other = tmp / "unicode" / fs::path(u8"日本") / assets::car::kSaveTitle / "00000001" / "SaveData.dat";
    fs::create_directories(other);
    fs::copy_file(twin_prof("unicode") / "SaveData.dat" / "SaveData.Dat", other / "SaveData.Dat");
    const CreatedArenas t = assets::car::ReadCreatedArenas(tmp / "unicode");
    const bool named = t.warnings.size() == 1 && t.warnings[0].find("\xE6\x97\xA5\xE6\x9C\xAC") != std::string::npos;
    Check(t.arenas.size() == 1 && named && assets::car::PathU8(other).find("\xE6\x97\xA5") != std::string::npos, "twin.unicode_profile_folder is named in UTF-8 (no throw)");
  }
  std::error_code ec;
  fs::remove_all(tmp, ec);

  // 5. S115 TEVIEW: the screen keys the viewer loads (stage_media.h StageKeys). A created arena takes the game's created-table picks
  //    (entrance 808 / 804 / 806 / 812 / 814, match 800 / 801 / 807 / 811 / 813), minus the keys its part switches turn off
  //    (sub_824EA540); a shipped arena keeps its sets. The frozen mirror's arena 200 goes through ToSel (parts_off carried).
  {
    namespace sm = assets::stage_media;
    using KV = std::vector<uint32_t>;
    const sm::Settings saved = sm::Cfg();
    sm::Cfg().keys.clear(), sm::Cfg().all_keys = false;
    const assets::car::Sel s200 = fr.arenas.empty() ? assets::car::Sel() : fr.arenas[0].ToSel(3);
    sm::Cfg().wrestler = 100;
    Check(sm::StageKeys(4, 0) == KV({802, 804, 805, 807, 809}), "keys.shipped_entrance unchanged");
    Check(s200.valid && sm::StageKeys(s200.arena, s200.parts_off) == KV({804, 806, 808, 812, 814}), "keys.created_entrance = the game's pick on the created table");
    Check(sm::StageKeys(200, 0x12) == KV({808, 812, 814}), "keys.created_entrance_switched: bits 1 / 4 turn 806 and 804 off");
    sm::Cfg().wrestler = -1;
    Check(sm::StageKeys(4, 0) == KV({801, 800, 805, 806, 808}), "keys.shipped_match unchanged");
    Check(sm::StageKeys(200, 0) == KV({800, 801, 807, 811, 813}), "keys.created_match = sub_82337190's created keys");
    Check(sm::StageKeys(200, 0x1F) == KV(), "keys.created_all_off: every part switched off leaves no screen");
    Check(!fr.arenas.empty() && s200.parts_off == fr.arenas[0].parts_off && fr.arenas[0].ScreenOn(808) == assets::car::ScreenSwitchedOn(s200.parts_off, 808),
          "keys.sel_carries_parts_off (ToSel)");
    sm::Cfg() = saved;
  }

  std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
