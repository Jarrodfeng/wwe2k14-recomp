// S113 LOGOWRITE (docs\research\s113\LOGOWRITE.md): the logo writer both launchers use (src\launcher\logo_write.h), proved without a game.
//   1. The oracle: every Create-a-Logo save under out\bench (files the GAME wrote; each is copied to a temp folder first, never written):
//      each slot's stored sum and the trailing word recompute with LogoSlotSum / LogoTotal. Skipped (not failed) when none is there.
//   2. A written slot round-trips: the other slots byte-identical, the sums recompute, 4 blocks with the game's sizes, the header words,
//      date and time stamp, the TGA header, the ARGB picture, and palette[index] back to the fitted picture (exact at <= 256 colours).
//   3. Planted twins: one changed byte (the written logo, a free slot, the trailing word) fails the game's check.
//   4. The safety path: a damaged write is caught by the read-back check and the backup's file is put back; a save without a logo file
//      and a used slot are refused with the file unchanged.
// tools\tests\logo_write_test.ps1 builds and runs it: logo_write_test.exe REPO_ROOT [ROOT_WITH_OUT_BENCH]
// One game check (the main session, after merge): logo_write_test.exe --write-into USERDATA_ROOT PICTURE.png [128|256] runs the real
// writer (backup, write, read-back check) into a TEST copy of a save mirror (tools\tests\logo_write_test.ps1 -WriteInto ... -FromFrozen).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

#include "launcher/logo_write.h"

using namespace launcher;  // (its fs = std::filesystem)

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++g_fail;
}
static std::string ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static void WriteFile(const fs::path& p, const std::string& bytes) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary | std::ios::trunc) << bytes;
}
static uint32_t Be32(const std::vector<uint8_t>& b, size_t o) { return logo_core::Be32(b.data() + o); }
static size_t SlotAt(int i) { return kLogoHeaderBytes + size_t(i) * kLogoSlotBytes; }

// A blob as the game makes a new file (its blob init): the header words, each slot's creation header word 7 and byte +0x30 = 1, a date on
// every slot, the sums. Used when no game-made save is on this PC.
static std::vector<uint8_t> MadeUpBlob() {
  std::vector<uint8_t> b(kLogoBlobBytes, 0);
  logo_write::Put32(b.data(), kLogoMagic), logo_write::Put32(b.data() + 4, kLogoVersion);
  const uint8_t date[8] = {0x07, 0xEA, 10, 7, 9, 56, 18, 4};
  for (int i = 0; i < kLogoSlots; ++i) {
    uint8_t* s = b.data() + SlotAt(i);
    logo_write::Put32(s + 0x08, 7), s[0x30] = 1;
    std::memcpy(s + 0x5045C, date, 8);
    logo_write::Put32(s + 0x50464, LogoSlotSum(s));
  }
  LogoTrailer(b);
  return b;
}
// A user data folder holding a main save and, when `blob` is not empty, a logo file written from it.
static LogoSave MakeUser(const fs::path& user, const std::vector<uint8_t>& blob) {
  std::error_code ec;
  fs::remove_all(user, ec);
  const fs::path title = user / "B13EBABEBABEBABE" / kTitleId;
  WriteFile(title / "00000001" / "SaveData.dat" / "SaveData.Dat", "main save");
  if (!blob.empty()) {
    fs::create_directories(title / "00000001" / "00PaintTool.pt");
    WriteLogoFile(title / "00000001" / "00PaintTool.pt" / "SaveData.Dat", blob);
  }
  return ReadLogoSave(user);
}
// Pictures made here: a 300x200 with thousands of colours and soft alpha, and a 3-colour 64x64.
static std::vector<uint8_t> ManyColours() {
  std::vector<uint8_t> p(300 * 200 * 4);
  for (int y = 0; y < 200; ++y)
    for (int x = 0; x < 300; ++x) {
      uint8_t* q = &p[(size_t(y) * 300 + size_t(x)) * 4];
      q[0] = uint8_t(x * 255 / 299), q[1] = uint8_t(y * 255 / 199), q[2] = uint8_t((x + y) * 255 / 498), q[3] = uint8_t(x < 30 ? x * 8 : 255);
    }
  return p;
}
static std::vector<uint8_t> ThreeColours() {
  std::vector<uint8_t> p(64 * 64 * 4);
  for (int k = 0; k < 64 * 64; ++k) {
    const int c = (k / 64 < 20) ? 0 : (k % 64 < 32) ? 1 : 2;
    const uint8_t rgba[3][4] = {{255, 0, 0, 255}, {0, 0, 0, 0}, {20, 200, 40, 128}};
    std::memcpy(&p[size_t(k) * 4], rgba[c], 4);
  }
  return p;
}

static int WriteInto(const fs::path& root, const fs::path& pic, int size) {
  const LogoSave s = ReadLogoSave(root);
  if (!s.save_exists) return std::printf("no save under %s\n", logo_core::Str(root).c_str()), 2;
  std::string err;
  const std::vector<LogoJob> jobs = PlanLogoJobs(s, {pic}, err, size);
  if (jobs.empty()) return std::printf("no free slot: %s\n", err.c_str()), 2;
  LogoPicture p;
  p.slot = jobs[0].slot, p.size = jobs[0].size, p.from = pic;
  if (!LoadLogoPicture(pic, p.size, p.rgba, err)) return std::printf("%s\n", err.c_str()), 2;
  const fs::path backups = fs::temp_directory_path() / "wwe2k14_logo_write_cli_backups";
  const LogoWriteResult r = WriteLogosSafely(backups, s, {p}, std::time(nullptr));
  std::printf("%s%s\nslot %d (grid position %d), backup %s\n", r.ok ? "WRITTEN\n" : "NOT WRITTEN\n", r.detail.c_str(), p.slot + 1,
              p.slot + 1, logo_core::Str(r.backup).c_str());
  return r.ok ? 0 : 1;
}

int main(int argc, char** argv) {
  if (argc >= 4 && std::string(argv[1]) == "--write-into")
    return WriteInto(fs::u8path(argv[2]), fs::u8path(argv[3]), argc >= 5 && std::atoi(argv[4]) == 128 ? 128 : 256);
  const fs::path root = argc > 1 ? fs::path(argv[1]) : fs::current_path();
  const fs::path bench_root = argc > 2 ? fs::path(argv[2]) : root;  // (the ps1 names the main checkout from a worktree)
  const fs::path tmp = fs::temp_directory_path() / "wwe2k14_logo_write_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp);

  // ---- 1. the oracle: the game's own files
  std::vector<uint8_t> game_blob;
  int oracle = 0;
  for (const auto& e : fs::directory_iterator(bench_root / "out" / "bench", ec)) {
    if (!e.is_directory()) continue;
    const fs::path t = FindTitleDir(e.path());
    const fs::path f = t.empty() ? fs::path() : t / "00000001" / "00PaintTool.pt" / "SaveData.Dat";
    if (f.empty() || !fs::is_regular_file(f, ec)) continue;
    const fs::path copy = tmp / "oracle" / (logo_core::Str(e.path().filename()) + ".dat");
    fs::create_directories(copy.parent_path());
    fs::copy_file(f, copy, fs::copy_options::overwrite_existing, ec);
    std::vector<uint8_t> b;
    std::string err;
    if (!ReadLogoBlob(copy, b, err)) {
      Check(false, logo_core::Str(e.path().filename()) + ": the game's file reads (" + err + ")");
      continue;
    }
    // (S113 LOGOSLOTS: the file's own N, 20..100; a file the game grew to 100 slots is an oracle too)
    const int n = LogoSlotCount(b.size());
    int sums = 0;
    for (int i = 0; i < n; ++i) sums += Be32(b, SlotAt(i) + 0x50464) == LogoSlotSum(b.data() + SlotAt(i));
    Check(n > 0 && sums == n && Be32(b, b.size() - 4) == LogoTotal(b) && CheckLogoBlob(b, {}).empty(),
          logo_core::Str(e.path().filename()) + ": " + std::to_string(sums) + " of " + std::to_string(n) +
              " slot sums and the trailing word recompute");
    if (game_blob.empty()) game_blob = b;
    ++oracle;
  }
  if (!oracle) std::printf("SKIP the oracle: no Create-a-Logo save under out\\bench on this PC (a made-up file is used below)\n");

  // ---- 1b. each term of the slot sum as sub_833D0D10 adds it (its listing, 0x833D0D84..0x833D112C): one field set on an all-zero slot
  // moves the sum by exactly what the listing adds. The bench saves hold 0 / 1 in most of these fields, so the oracle alone cannot tell
  // a signed byte from an unsigned one, a u16 from two bytes or a field edge one word off.
  {
    struct Term {
      size_t at;
      std::vector<uint8_t> bytes;
      uint32_t delta;
      const char* what;
    };
    const Term terms[] = {
        {0x00, {0xFF, 0xFF, 0xFF, 0xFF}, 0xFFFFFFFFu, "word +0x00 (the sum wraps)"},
        {0x10, {0, 0, 0, 5}, 5, "word +0x10"},
        {0x2C, {0, 0, 1, 0}, 0x100, "word +0x2C"},
        {0x38, {0, 0, 0, 3}, 3, "word +0x38"},
        {0x44, {0, 0, 1, 0}, 0x100, "word +0x44 (h)"},
        {0x30, {0x7F}, 0x7F, "byte +0x30 (a byte, not the word +0x30)"},
        {0x33, {0xFF}, 0xFFFFFFFFu, "byte +0x33 sign-extended (extsb)"},
        {0x37, {0x80}, 0xFFFFFF80u, "byte +0x37 sign-extended (extsb)"},
        {0x48, {0, 0, 1, 0}, 0x100, "the first ARGB word +0x48"},
        {0x40044, {0, 0, 0, 9}, 9, "the last ARGB word +0x40044"},
        {0x40048, {2}, 2, "TGA byte 0"},
        {0x4004B, {1}, 0x100, "TGA u16 at 3 (its high byte)"},
        {0x4004C, {1}, 1, "TGA u16 at 3 (its low byte)"},
        {0x4004D, {1, 0}, 0x100, "TGA u16 at 5 (256 entries)"},
        {0x4004F, {0x20}, 0x20, "TGA byte 7"},
        {0x40054, {0, 0x80}, 0x80, "TGA u16 at 12 (width 128)"},
        {0x40059, {0x81}, 0x81, "TGA byte 17 (unsigned)"},
        {0x4005A, {1, 1}, 0x101, "TGA u16 at 18"},
        {0x4005C, {0, 0, 0, 4}, 4, "the first palette word +0x4005C"},
        {0x40458, {0, 0, 0, 0x11}, 0x11, "the last palette word +0x40458"},
        {0x4045C, {0x80}, 0x80, "the first index byte (unsigned)"},
        {0x5045B, {0xFE}, 0xFE, "the last index byte +0x5045B"},
        {0x5045C, {1, 0}, 0x100, "the year (u16)"},
        {0x50463, {0x90}, 0x90, "the weekday byte (unsigned)"},
        {0x50464, {0x12, 0x34, 0x56, 0x78}, 0, "the stored sum itself (not a term)"},
    };
    const std::vector<uint8_t> zero(kLogoSlotBytes, 0);
    bool all = LogoSlotSum(zero.data()) == 0;
    for (const Term& t : terms) {
      std::vector<uint8_t> s = zero;
      std::copy(t.bytes.begin(), t.bytes.end(), s.begin() + std::ptrdiff_t(t.at));
      const uint32_t got = LogoSlotSum(s.data());
      if (got != t.delta) all = false, std::printf("     %s: the sum moved by 0x%08X, the listing adds 0x%08X\n", t.what, got, t.delta);
    }
    Check(all, "each term of the slot sum as the listing adds it (signed header bytes, field edges, the u16s, the stored word left out)");
  }

  // ---- 2. a written slot round-trips
  const std::vector<uint8_t> base = game_blob.empty() ? MadeUpBlob() : game_blob;
  Check(CheckLogoBlob(base, {}).empty(), "the base save passes the game's check");
  const fs::path user = tmp / "user";
  const LogoSave before = MakeUser(user, base);
  Check(before.logos_file && before.error.empty(), "our file of the base blob reads back (" + before.error + ")");
  const std::vector<uint8_t> many = ManyColours(), three = ThreeColours();
  std::vector<int> free_slots;
  for (int i = 0; i < kLogoSlots; ++i)
    if (Be32(base, SlotAt(i)) == 0) free_slots.push_back(i);
  Check(free_slots.size() >= 3, "the base save has free slots to write into");
  const int sa = free_slots.front(), sb = free_slots.back(), so = free_slots.size() > 2 ? free_slots[1] : (sa + 1) % kLogoSlots;
  std::vector<LogoPicture> pics(2);
  pics[0].slot = sa, pics[0].size = 256, pics[0].from = "many.png", pics[0].rgba = wwe2k14::logo_fit::FitContain(many.data(), 300, 200, 256, 256);
  pics[1].slot = sb, pics[1].size = 128, pics[1].from = "three.png", pics[1].rgba = wwe2k14::logo_fit::FitContain(three.data(), 64, 64, 128, 128);
  const std::time_t now = 1795164322;  // 2026-11-20 08:45:22 UTC, a Friday
  const LogoWriteResult r = WriteLogosSafely(tmp / "backups", before, pics, now);
  Check(r.ok && r.written == 2, "WriteLogosSafely writes 2 logos: " + r.detail);
  Check(!r.backup.empty() && fs::is_regular_file(r.backup / kTitleId / "00000001" / "00PaintTool.pt" / "SaveData.Dat", ec),
        "a backup of the save was made first");
  std::vector<uint8_t> back;
  std::string err;
  Check(ReadLogoBlob(before.file, back, err) && CheckLogoBlob(back, {sa, sb}).empty(), "the written file passes the game's check, both sums too");
  bool others = back.size() == base.size();
  for (int i = 0; others && i < kLogoSlots; ++i)
    if (i != sa && i != sb) others = std::equal(base.begin() + std::ptrdiff_t(SlotAt(i)), base.begin() + std::ptrdiff_t(SlotAt(i + 1)), back.begin() + std::ptrdiff_t(SlotAt(i)));
  Check(others && std::equal(base.begin(), base.begin() + 8, back.begin()), "every other slot and the header words are byte-identical");
  {
    const std::string f = ReadFile(before.file);
    size_t off = 0;
    int blocks = 0;
    bool shape = true;
    while (off + 16 <= f.size()) {
      const uint8_t* h = reinterpret_cast<const uint8_t*>(f.data() + off);
      shape = shape && std::memcmp(h, "ZLIB\x12\x30\x00\x00", 8) == 0 && logo_core::Le32(h + 12) == kLogoBlobBytes / 4;
      off += 16 + logo_core::Le32(h + 8), ++blocks;
    }
    Check(blocks == 4 && shape && off == f.size(), "the file is 4 blocks: ZLIB, 12 30 00 00, 1,644,043 bytes each, nothing after");
  }
  for (const LogoPicture& p : pics) {
    const uint8_t* s = back.data() + SlotAt(p.slot);
    const std::string n = "logo " + std::to_string(p.slot + 1) + ": ";
    const std::tm tm = logo_write::Utc(now);
    Check(logo_core::Be32(s) == 1 && logo_core::Be32(s + 4) == 0 && logo_core::Be32(s + 8) == 7 && logo_core::Be32(s + 0x0C) == 0 &&
              logo_core::Be32(s + 0x28) == 0 && logo_core::Be32(s + 0x2C) == uint32_t(now) && s[0x30] == 1 && s[0x31] == 0 && s[0x34] == 1 &&
              logo_core::Be32(s + 0x40) == uint32_t(p.size) && logo_core::Be32(s + 0x44) == uint32_t(p.size),
          n + "used, header words 7 / 0, time stamp, bytes +0x30 / +0x34, size");
    Check(s[0x5045C] == 0x07 && s[0x5045D] == 0xEA && s[0x5045E] == 11 && s[0x5045F] == 20 && s[0x50460] == 8 && s[0x50461] == 45 &&
              s[0x50462] == 22 && s[0x50463] == tm.tm_wday + 1 && tm.tm_wday == 5,
          n + "the date 2026-11-20 08:45:22 UTC, weekday + 1 = 6 (Friday)");
    const uint8_t tga[20] = {0, 1, 1, 0, 0, 1, 0, 32, 0, 0, 0, 0, uint8_t(p.size >> 8), uint8_t(p.size), uint8_t(p.size >> 8), uint8_t(p.size), 8, 0, 0, 0};
    Check(std::memcmp(s + 0x40048, tga, 20) == 0, n + "the colour-mapped TGA header as the game writes it");
    const size_t px = size_t(p.size) * size_t(p.size);
    bool argb = true, tail = true, exact = true;
    double err_sum = 0;
    std::vector<bool> used(256, false);
    for (size_t k = 0; k < px; ++k) {
      const uint32_t want = uint32_t(p.rgba[k * 4 + 3]) << 24 | uint32_t(p.rgba[k * 4]) << 16 | uint32_t(p.rgba[k * 4 + 1]) << 8 | p.rgba[k * 4 + 2];
      argb = argb && logo_core::Be32(s + 0x48 + k * 4) == want;
      const uint8_t ix = s[0x4045C + k];
      used[ix] = true;
      const uint32_t got = logo_core::Be32(s + 0x4005C + size_t(ix) * 4);
      exact = exact && got == want;
      for (int c = 0; c < 4; ++c) err_sum += std::abs(int((got >> (8 * c)) & 255) - int((want >> (8 * c)) & 255));
    }
    for (size_t k = px; k < 65536; ++k) tail = tail && logo_core::Be32(s + 0x48 + k * 4) == 0 && s[0x4045C + k] == 0;
    Check(argb && tail, n + "the ARGB is the fitted picture, the buffer and index plane past it are 0");
    if (p.slot == sb) Check(exact, n + "3 colours: palette[index] is the picture exactly");
    else Check(err_sum / double(px * 4) < 8.0, n + "thousands of colours: palette[index] is close (mean channel error " + std::to_string(err_sum / double(px * 4)) + ")");
  }
  const LogoSave after = ReadLogoSave(user);
  Check(after.slots[size_t(sa)].used && after.slots[size_t(sa)].w == 256 && after.slots[size_t(sb)].used && after.slots[size_t(sb)].w == 128 &&
            after.slots[size_t(sb)].date == "2026-11-20 08:45",
        "ReadLogoSave sees both, at their sizes and date");
  {
    Check(after.slots[size_t(sb)].rgba == pics[1].rgba, "the 128 logo reads back as the picture fitted inside the square");
  }

  // ---- 3. planted twins: one changed byte fails the game's check
  {
    std::vector<uint8_t> t = back;
    t[SlotAt(sa) + 0x48 + 1000] ^= 1;
    Check(!CheckLogoBlob(t, {sa}).empty(), "twin: a pixel of the written logo changed -> the check fails");
    t = back, t[SlotAt(so) + 0x48] ^= 1;
    Check(!CheckLogoBlob(t, {}).empty(), "twin: a byte of a free slot changed -> the trailing word no longer matches");
    t = back, t[kLogoTrailerAt + 3] ^= 1;
    Check(!CheckLogoBlob(t, {}).empty(), "twin: the trailing word changed -> the check fails");
    t = back, t[SlotAt(sa) + 0x50464] ^= 1;
    Check(!CheckLogoBlob(t, {sa}).empty(), "twin: the written logo's stored sum changed -> the check fails");
  }

  // ---- 4. the safety path
  {
    const LogoSave s = MakeUser(tmp / "user_fault", base);
    const std::string old = ReadFile(s.file);
    const LogoWriteResult f = WriteLogosSafely(tmp / "backups_fault", s, {pics[1]}, now, 1);
    Check(!f.ok && f.detail.find("put back from the backup") != std::string::npos && ReadFile(s.file) == old,
          "a damaged write fails the read-back check and the old file is put back: " + f.detail);
    std::vector<LogoPicture> taken = {pics[0]};
    taken[0].slot = 0;
    std::vector<uint8_t> one = base;
    if (Be32(one, SlotAt(0)) == 0) WriteLogoSlot(one, 0, pics[1].rgba, 128, now), LogoTrailer(one);  // (the made-up base: slot 1 used)
    const LogoSave u2 = MakeUser(tmp / "user_used", one);
    const std::string old2 = ReadFile(u2.file);
    const LogoWriteResult g = WriteLogosSafely(tmp / "backups_used", u2, taken, now);
    Check(!g.ok && g.detail.find("not free") != std::string::npos && ReadFile(u2.file) == old2, "a used slot is refused, the file unchanged: " + g.detail);
    const LogoSave n = MakeUser(tmp / "user_none", {});
    const LogoWriteResult h = WriteLogosSafely(tmp / "backups_none", n, {pics[1]}, now);
    Check(!h.ok && h.detail == kNoLogoFileText && !fs::exists(n.file, ec), "no logo file yet: refused with the CREATIONS > LOGO text, nothing made");
    std::vector<uint8_t> bad = base;
    bad[SlotAt(5) + 0x100] ^= 1;
    const LogoSave d = MakeUser(tmp / "user_damaged", bad);
    const std::string old3 = ReadFile(d.file);
    const LogoWriteResult k = WriteLogosSafely(tmp / "backups_damaged", d, {pics[1]}, now);
    Check(!k.ok && k.detail.find("game's own check") != std::string::npos && ReadFile(d.file) == old3, "a save that already fails the game's check is not touched");
    std::string perr;
    std::vector<uint8_t> px;
    WriteFile(tmp / "not_a_png.png", "hello");
    const bool refused = !LoadLogoPicture(tmp / "not_a_png.png", 256, px, perr);  // (before the message reads perr)
    Check(refused && !perr.empty(), "LoadLogoPicture refuses a file that is not a picture: " + perr);
  }

  // ---- 5. S113 LOGODEL: a logo deleted as the game deletes one (DeleteLogosSafely). The slot is a logo the GAME saved when the bench file
  // has one (else the one written in 2); the reference is a free slot of the same file, as the game left it.
  {
    int del = -1;
    for (int i = 0; i < kLogoSlots && del < 0; ++i)
      if (Be32(base, SlotAt(i)) != 0) del = i;
    if (del < 0) del = sa;
    const std::time_t when = 1795250722;  // 2026-11-21 08:45:22 UTC, a Saturday
    const LogoSave s = MakeUser(tmp / "user_del", back);
    const LogoWriteResult d = DeleteLogosSafely(tmp / "backups_del", s, {del}, when);
    Check(d.ok && d.written == 1 && !d.backup.empty() &&
              fs::is_regular_file(d.backup / kTitleId / "00000001" / "00PaintTool.pt" / "SaveData.Dat", ec),
          "DeleteLogosSafely frees logo " + std::to_string(del + 1) + " after a backup: " + d.detail);
    std::vector<uint8_t> after;
    std::string derr;
    Check(ReadLogoBlob(s.file, after, derr) && CheckLogoBlob(after, {del}).empty(), "the file after the delete passes the game's check, the freed slot's sum too");
    // What a delete must keep (LOGODEL section 1): applied to the real result and to planted twins.
    auto rule = [&](const std::vector<uint8_t>& was, const std::vector<uint8_t>& got) -> std::string {
      if (got.size() != was.size() || !std::equal(was.begin(), was.begin() + 8, got.begin())) return "the size or the header words";
      for (int i = 0; i < kLogoSlots; ++i)
        if (i != del && !std::equal(was.begin() + std::ptrdiff_t(SlotAt(i)), was.begin() + std::ptrdiff_t(SlotAt(i + 1)), got.begin() + std::ptrdiff_t(SlotAt(i))))
          return "logo " + std::to_string(i + 1) + " changed";
      const uint8_t* f = got.data() + SlotAt(del);
      if (std::memcmp(f, got.data() + SlotAt(so), 0x5045C) != 0) return "the freed slot is not a free slot's bytes";
      const std::tm tm = logo_write::Utc(when);
      const uint8_t date[8] = {uint8_t((tm.tm_year + 1900) >> 8), uint8_t(tm.tm_year + 1900), uint8_t(tm.tm_mon + 1), uint8_t(tm.tm_mday),
                               uint8_t(tm.tm_hour), uint8_t(tm.tm_min), uint8_t(tm.tm_sec), uint8_t(tm.tm_wday + 1)};
      if (std::memcmp(f + 0x5045C, date, 8) != 0) return "the freed slot is not dated at the delete";
      if (Be32(got, SlotAt(del) + 0x50464) != LogoSlotSum(f)) return "the freed slot's stored sum is wrong";
      if (Be32(got, kLogoTrailerAt) != LogoTotal(got)) return "the trailing word does not recompute";
      return "";
    };
    const std::string real = rule(back, after);
    Check(real.empty() && Be32(after, SlotAt(del)) == 0 && Be32(after, SlotAt(del) + 8) == 7 && after[SlotAt(del) + 0x30] == 1,
          "the freed slot is the game's free slot (all but its date and sum equal a free slot it left), dated at the delete; every other "
          "slot byte-identical, nothing moved" + (real.empty() ? std::string() : ": " + real));
    const LogoSave rs = ReadLogoSave(s.user_root);
    Check(!rs.slots[size_t(del)].used && rs.Free() == ReadLogoSave(MakeUser(tmp / "user_del_was", back).user_root).Free() + 1,
          "ReadLogoSave sees the slot free, one more free than before");
    if (del + 1 < kLogoSlots) {  // twin: compaction (the later logos moved down a slot, the last slot freed): passes the game's check, moves logos
      std::vector<uint8_t> t = back;
      std::memmove(t.data() + SlotAt(del), t.data() + SlotAt(del + 1), SlotAt(kLogoSlots) - SlotAt(del + 1));
      FreeLogoSlot(t, kLogoSlots - 1, when);
      LogoTrailer(t);
      Check(CheckLogoBlob(t, {}).empty() && !rule(back, t).empty(), "twin: a compacting delete passes the game's check but is caught (" + rule(back, t) + ")");
    }
    {
      std::vector<uint8_t> t = after;  // twin: a wrong stored sum on the freed slot
      logo_write::Put32(t.data() + SlotAt(del) + 0x50464, Be32(after, SlotAt(del) + 0x50464) + 1);
      Check(!CheckLogoBlob(t, {del}).empty() && !rule(back, t).empty(), "twin: a wrong free-slot sum is caught (" + rule(back, t) + ")");
      t = after;  // twin: freed but not dated (the blob init's state, never saved)
      std::memset(t.data() + SlotAt(del) + 0x5045C, 0, 8);
      logo_write::Put32(t.data() + SlotAt(del) + 0x50464, LogoSlotSum(t.data() + SlotAt(del)));
      LogoTrailer(t);
      Check(CheckLogoBlob(t, {del}).empty() && !rule(back, t).empty(), "twin: an undated freed slot is caught (" + rule(back, t) + ")");
    }
    const LogoSave f = MakeUser(tmp / "user_del_fault", back);
    const std::string old = ReadFile(f.file);
    const LogoWriteResult x = DeleteLogosSafely(tmp / "backups_del_fault", f, {del}, when, 1);
    Check(!x.ok && x.detail.find("put back from the backup") != std::string::npos && ReadFile(f.file) == old,
          "a damaged delete write fails the read-back check and the old file is put back: " + x.detail);
    const LogoWriteResult y = DeleteLogosSafely(tmp / "backups_del_free", f, {so}, when);
    Check(!y.ok && y.detail.find("not in your save") != std::string::npos && ReadFile(f.file) == old && y.backup.empty(),
          "a free slot is refused, the file unchanged, no backup made: " + y.detail);
  }

  // ---- 6. S113 LOGOSLOTS: the slot count is the file's (20 stock, up to kLogoSlotsMax)
  {
    Check(LogoSlotCount(kLogoBlobBytes) == kLogoSlots && LogoSlotCount(LogoBlobBytesFor(57)) == 57 &&
              LogoSlotCount(LogoBlobBytesFor(kLogoSlotsMax)) == kLogoSlotsMax && LogoSlotCount(kLogoBlobBytes + 4) == 0 &&
              LogoSlotCount(LogoBlobBytesFor(kLogoSlotsMax + 1)) == 0 && LogoSlotCount(LogoBlobBytesFor(kLogoSlots - 1)) == 0,
          "LogoSlotCount: 20, 57 and 100 slots are files; a stray word, 101 and 19 slots are not");
    std::vector<uint8_t> big = back;  // (the 20-slot file section 2 wrote: logos in slots sa and sb)
    Check(UpgradeLogoBlob(big, kLogoSlotsMax, now).empty() && big.size() == LogoBlobBytesFor(kLogoSlotsMax), "a 20-slot blob grows to 100 slots");
    Check(std::equal(back.begin(), back.end() - 4, big.begin()), "the grown blob keeps the header and the 20 old slots byte for byte");
    bool fresh = true;
    for (int i = kLogoSlots; i < kLogoSlotsMax; ++i) {
      const uint8_t* s = big.data() + SlotAt(i);
      fresh = fresh && logo_core::Be32(s) == 0 && logo_core::Be32(s + 8) == 7 && s[0x30] == 1 && s[0x5045C] == 0x07 && s[0x5045D] == 0xEA &&
              logo_core::Be32(s + 0x50464) == LogoSlotSum(s);
    }
    Check(fresh, "each new slot is free: creation header word 7, byte +0x30 = 1, the date, its own sum");
    Check(CheckLogoBlob(big, {}).empty(), "the grown blob passes the game's check over 100 slots");
    std::vector<uint8_t> fewer = big;
    Check(!UpgradeLogoBlob(fewer, kLogoSlots, now).empty() && fewer == big, "growing to fewer slots is refused, the blob unchanged");
    const LogoSave b100 = MakeUser(tmp / "user_100", big);
    Check(b100.error.empty() && int(b100.slots.size()) == kLogoSlotsMax && b100.slots[size_t(sa)].used && !b100.slots[99].used,
          "ReadLogoSave reads a 100-slot file: 100 slots, the old logos where they were (" + b100.error + ")");
    LogoPicture last = pics[1];
    last.slot = kLogoSlotsMax - 1;
    const LogoWriteResult w = WriteLogosSafely(tmp / "backups_100", b100, {last}, now);
    Check(w.ok, "a logo is written into slot 100: " + w.detail);
    const LogoSave a100 = ReadLogoSave(tmp / "user_100");
    Check(int(a100.slots.size()) == kLogoSlotsMax && a100.slots[99].used && a100.slots[99].w == 128 && a100.slots[99].rgba == pics[1].rgba,
          "slot 100 reads back as the picture");
    std::string err100;
    std::vector<uint8_t> f100;
    Check(ReadLogoBlob(a100.file, f100, err100) && CheckLogoBlob(f100, {kLogoSlotsMax - 1}).empty(),
          "the 100-slot file passes the game's check, slot 100's sum too");
    std::string perr100;
    const std::vector<LogoJob> jobs100 = PlanLogoJobs(a100, {fs::path("x.png")}, perr100);
    Check(jobs100.size() == 1 && jobs100[0].slot >= 0 && jobs100[0].slot < kLogoSlotsMax && !a100.slots[size_t(jobs100[0].slot)].used,
          "PlanLogoJobs plans into a free slot of the 100");
    LogoPicture past = pics[1];
    past.slot = kLogoSlotsMax;
    const LogoWriteResult x = WriteLogosSafely(tmp / "backups_100b", a100, {past}, now);
    Check(!x.ok && x.detail.find("not free") != std::string::npos, "slot 101 of a 100-slot file is refused: " + x.detail);
    // DELETE LOGO in a 100-slot file (LOGODEL bounded by the file's N): slot 100 freed in place, the file stays 100 slots, nothing else moves
    const LogoWriteResult d100 = DeleteLogosSafely(tmp / "backups_100d", a100, {kLogoSlotsMax - 1}, now);
    std::vector<uint8_t> g100;
    std::string gerr;
    Check(d100.ok && ReadLogoBlob(a100.file, g100, gerr) && g100.size() == LogoBlobBytesFor(kLogoSlotsMax) &&
              Be32(g100, SlotAt(kLogoSlotsMax - 1)) == 0 && CheckLogoBlob(g100, {kLogoSlotsMax - 1}).empty() &&
              std::equal(f100.begin(), f100.begin() + std::ptrdiff_t(SlotAt(kLogoSlotsMax - 1)), g100.begin()),
          "DELETE LOGO frees slot 100 of a 100-slot file in place, the file stays 100 slots: " + d100.detail);
    const LogoWriteResult d101 = DeleteLogosSafely(tmp / "backups_100e", a100, {kLogoSlotsMax}, now);
    Check(!d101.ok && d101.detail.find("not in your save") != std::string::npos, "DELETE LOGO of slot 101 of a 100-slot file is refused");
  }

  // ---- 7. S113 LOGOSLOTS-F: the launchers' logo slot setting (the flag, the one-time backup, an import into a full file grows it)
  {
    Check(LogoSlotsFlag(100) == "--wwe2k14_logo_slots=100" && LogoSlotsFlag(20) == "--wwe2k14_logo_slots=20" &&
              LogoSlotsFlag(57) == "--wwe2k14_logo_slots=20" && LogoSlotsSetting(0) == kLogoSlots,
          "the flag carries the setting (100, anything else the game's 20)");
    Check(LogoSlotsInArgs("--a=1 --wwe2k14_logo_slots=100 --b") == kLogoSlotsMax && LogoSlotsInArgs("--a=1") == kLogoSlots &&
              LogoSlotsInArgs("--wwe2k14_logo_slots=100 --wwe2k14_logo_slots=20") == kLogoSlots &&
              LogoSlotsInArgs("-Extra '--x --wwe2k14_logo_slots=100'") == kLogoSlotsMax,
          "LogoSlotsInArgs: the last value, read as the game reads it; 20 when there is none");
    std::vector<uint8_t> full = back;  // (section 2's 20-slot file, every free slot then filled)
    for (int i = 0; i < kLogoSlots; ++i)
      if (Be32(full, SlotAt(i)) == 0) WriteLogoSlot(full, i, pics[1].rgba, 128, now);
    LogoTrailer(full);
    const fs::path fu = tmp / "user_full";
    const LogoSave f20 = MakeUser(fu, full);
    Check(f20.error.empty() && f20.file_slots == kLogoSlots && f20.Free() == 0 && CheckLogoBlob(full, {}).empty(),
          "a full 20-slot file (" + f20.error + ")");
    const fs::path bk = tmp / "backups_slots";
    bool made = true;
    Check(BackupBeforeLogoSlots(bk, fu, kLogoSlots, &made).empty() && !made && ListBackupsIn(bk).empty(), "a run at 20: no backup");
    Check(BackupBeforeLogoSlots(bk, fu, kLogoSlotsMax, &made).empty() && made && ListBackupsIn(bk, f20.title_dir).size() == 1 &&
              ListBackupsIn(bk, f20.title_dir)[0].label.find(kLogoSlotsBackupWhy) != std::string::npos,
          "the first run at 100 backs the save up, labelled '" + std::string(kLogoSlotsBackupWhy) + "'");
    Check(BackupBeforeLogoSlots(bk, fu, kLogoSlotsMax, &made).empty() && !made && ListBackupsIn(bk, f20.title_dir).size() == 1,
          "the next run at 100: not again while the newest backup is that one");
    std::string e20, e100;
    Check(PlanLogoJobs(f20, {fs::path("x.png")}, e20).empty() && !e20.empty(), "at 20 a full file has no room: " + e20);
    const LogoSave v100 = WithLogoSlots(f20, kLogoSlotsMax);
    const std::vector<LogoJob> j100 = PlanLogoJobs(v100, {fs::path("x.png")}, e100);
    Check(int(v100.slots.size()) == kLogoSlotsMax && v100.file_slots == kLogoSlots && v100.Free() == kLogoSlotsMax - kLogoSlots &&
              j100.size() == 1 && j100[0].slot == kLogoSlots,
          "at 100 the save shows 100 slots, 80 free, and the import plans slot 21");
    Check(int(WithLogoSlots(f20, kLogoSlots).slots.size()) == kLogoSlots, "at 20 the save shows its own 20");
    LogoPicture p21 = pics[0];
    p21.slot = kLogoSlots;
    const std::string old = ReadFile(f20.file);
    const LogoWriteResult n0 = WriteLogosSafely(tmp / "backups_full0", v100, {p21}, now);
    Check(!n0.ok && ReadFile(f20.file) == old && n0.backup.empty(), "without grow_to, slot 21 of a 20-slot file is refused, the file unchanged");
    const LogoWriteResult g = WriteLogosSafely(tmp / "backups_full", v100, {p21}, now, 0, kLogoSlotsMax);
    std::vector<uint8_t> gb, kept;
    std::string ge, ke;
    Check(g.ok && ReadLogoBlob(f20.file, gb, ge) && gb.size() == LogoBlobBytesFor(kLogoSlotsMax) && CheckLogoBlob(gb, {kLogoSlots}).empty() &&
              std::equal(full.begin(), full.end() - 4, gb.begin()),
          "an import into a full 20-slot file at 100 grows it to 100, the 20 old slots byte for byte: " + g.detail);
    Check(!g.backup.empty() && ReadLogoBlob(g.backup / kTitleId / "00000001" / "00PaintTool.pt" / "SaveData.Dat", kept, ke) && kept == full,
          "the backup made first holds the 20-slot file");
    const LogoSave a = ReadLogoSave(fu);
    Check(a.file_slots == kLogoSlotsMax && a.slots[size_t(kLogoSlots)].used && a.slots[size_t(kLogoSlots)].rgba == pics[0].rgba,
          "slot 21 reads back as the picture");
    Check(BackupBeforeLogoSlots(tmp / "backups_slots2", fu, kLogoSlotsMax, &made).empty() && !made, "a 100-slot file: no backup before a run at 100");

    // ---- 8. (LOGOSLOTS-F review, the main session's rule) the count a run takes: at least the logo file's own (a grown file at 20 is
    // read past its end at boot, LOGOSLOTS-A); the one-time backup first, and the file's own count for that run when the backup fails.
    Check(LogoSlotsHighestInArgs("--a --wwe2k14_logo_slots=100 --b --wwe2k14_logo_slots=20") == kLogoSlotsMax &&
              LogoSlotsHighestInArgs("--a --b") == 0 &&
              SetLogoSlotsInArgs("--a --wwe2k14_logo_slots=20 --b --wwe2k14_logo_slots=20", kLogoSlotsMax) ==
                  "--a --b --wwe2k14_logo_slots=100" &&
              SetLogoSlotsInArgs("--wwe2k14_logo_slots=20", kLogoSlotsMax) == "--wwe2k14_logo_slots=100",
          "a command line: the highest value read; every --wwe2k14_logo_slots replaced by the run's one, at the end");
    std::vector<std::string> va = {"--a", "--wwe2k14_logo_slots=20", "--b", "--wwe2k14_logo_slots=20"};
    SetLogoSlotsInArgs(va, kLogoSlotsMax);
    Check(va.size() == 3 && va.back() == "--wwe2k14_logo_slots=100" && LogoSlotsHighestInArgs(va) == kLogoSlotsMax,
          "the phone's argument list: the same, one element");
    const LogoSlotsRun up = PrepareLogoSlotsRun(tmp / "backups_run_a", fu, kLogoSlots);
    Check(up.slots == kLogoSlotsMax && !up.backed_up && !up.note.empty() && ListBackupsIn(tmp / "backups_run_a").empty(),
          "a 100-slot file with the setting at 20 (a reset, a fresh launcher, a typed 20): the run takes 100, no backup: " + up.note);
    const fs::path u20 = tmp / "user_run20";
    const LogoSave s20 = MakeUser(u20, back);
    const LogoSlotsRun at100 = PrepareLogoSlotsRun(tmp / "backups_run_b", u20, kLogoSlotsMax);
    Check(at100.slots == kLogoSlotsMax && at100.backed_up && at100.note.empty() && ListBackupsIn(tmp / "backups_run_b", s20.title_dir).size() == 1,
          "a 20-slot file at 100: backed up first, the run takes 100");
    const fs::path not_a_dir = tmp / "backups_run_c_is_a_file";
    WriteFile(not_a_dir, "x");
    const std::string kept20 = ReadFile(s20.file);
    const LogoSlotsRun failed = PrepareLogoSlotsRun(not_a_dir, u20, kLogoSlotsMax);
    Check(failed.slots == kLogoSlots && !failed.backed_up && failed.note.find("stay at 20") != std::string::npos && ReadFile(s20.file) == kept20,
          "a 20-slot file at 100 whose backup fails: the run stays at 20, the file unchanged: " + failed.note);
    const LogoSlotsRun plain = PrepareLogoSlotsRun(tmp / "backups_run_d", u20, kLogoSlots);
    Check(plain.slots == kLogoSlots && !plain.backed_up && plain.note.empty(), "a 20-slot file at 20: as asked, nothing done");
  }

  fs::remove_all(tmp, ec);
  std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
  return g_fail ? 1 : 0;
}
