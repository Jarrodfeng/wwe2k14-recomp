// tex_dump_unit: the offline proof of S111 TEXDUMP (src\renderer_scene\tex_dump.h): the runtime dump of the image we bind and the game's guest copy, decoded by ONE path to a PNG.
//   tex_dump_unit [--plant NAME]
// Checks (each prints PASS / FAIL NAME):
//   decode.channel_order    a B8G8R8A8 texel (B 10, G 20, R 30, A 40) comes out as R 30, G 20, B 10, A 40; an R8G8B8A8 one is not swapped
//   decode.bc1 / bc3        a BC1 block of two opaque colours and a BC3 block with a gradient alpha decode to the colours the format defines (computed here by hand)
//   decode.same_for_both    the same bytes as the "ours" texture and as the "game" texture (converted the way rf_c_core.cpp does) give identical PNG files
//   png.structure           the PNG's signature / IHDR / IDAT (stored blocks, Adler32) / IEND are valid and the pixels read back equal (an independent reader in this file)
//   dump.once_per_side      a picture is written once per name and side (the same picture again writes nothing); another name is its own
//   dump.new_picture        a CHANGED picture under a dumped name (the game's later paint: the set is rebuilt) is written again, as NAME_side_2.png, once
//   dump.cap                at most 4 pictures a name and side
//   dump.ignored            the dump folder holds a .gitignore of `*` (captures\ is not gitignored: the PNGs are the game's pictures)
//   dump.frame_gate         with the frame set to N, a bind before N is not taken and does not use up the name
//   dump.names              the comma list is trimmed, lowercased and matched case-insensitively
//   dump.text_line          the text file holds format, size, mips and the mat line
//   dump.key_once           S114 CLEANUP: FirstKey takes a (holder, picture) pair once; another holder or a new picture is its own
// A plant is a FAULT in the thing under test; each must make a NAMED check fail (exit 1):
//   swap_rb           the decode swaps red and blue                                  -> "decode.channel_order"
//   content_ignored   a name is taken once per side whatever its picture (the old rule) -> "dump.new_picture"
//   no_ignore         the folder gets no .gitignore                                  -> "dump.ignored"
//   no_end            the `*` window's end frame is ignored                          -> "dump.all_window"
//   no_cap            the `*` picture and PNG-byte caps are ignored                  -> "dump.all_cap", "dump.all_bytes"
//   mat_ungated       WantedMat ignores the name's `mat` line count                  -> "dump.mat_gate"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/renderer_scene/tex_dump.h"

namespace td = rdr_scene::texdump;
static int g_fail = 0;
static void Check(bool ok, const char* name, const char* what = "") {
  std::printf("%s %s %s\n", ok ? "PASS" : "FAIL", name, what);
  if (!ok) ++g_fail;
}
static std::string Slurp(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
// An independent PNG reader: RGBA8 only, stored deflate blocks only (what EncodePng writes). false when anything is off.
static bool ReadPng(const std::string& png, uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
  const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (png.size() < 8 || std::memcmp(png.data(), sig, 8) != 0) return false;
  size_t at = 8;
  std::string z;
  bool iend = false;
  w = h = 0;
  while (at + 12 <= png.size()) {
    const uint32_t n = uint32_t((uint8_t)png[at] << 24 | (uint8_t)png[at + 1] << 16 | (uint8_t)png[at + 2] << 8 | (uint8_t)png[at + 3]);
    const std::string tag = png.substr(at + 4, 4);
    if (at + 12 + n > png.size()) return false;
    const uint32_t crc = uint32_t((uint8_t)png[at + 8 + n] << 24 | (uint8_t)png[at + 9 + n] << 16 | (uint8_t)png[at + 10 + n] << 8 | (uint8_t)png[at + 11 + n]);
    if (crc != td::Crc32(reinterpret_cast<const uint8_t*>(png.data()) + at + 4, n + 4)) return false;
    const std::string body = png.substr(at + 8, n);
    if (tag == "IHDR") {
      w = uint32_t((uint8_t)body[0] << 24 | (uint8_t)body[1] << 16 | (uint8_t)body[2] << 8 | (uint8_t)body[3]);
      h = uint32_t((uint8_t)body[4] << 24 | (uint8_t)body[5] << 16 | (uint8_t)body[6] << 8 | (uint8_t)body[7]);
      if (body[8] != 8 || body[9] != 6) return false;
    } else if (tag == "IDAT") {
      z += body;
    } else if (tag == "IEND") {
      iend = true;
    }
    at += 12 + n;
  }
  if (!iend || z.size() < 6) return false;
  std::string raw;
  size_t p = 2;
  for (;;) {
    if (p + 5 > z.size()) return false;
    const bool last = z[p] & 1;
    const uint32_t len = (uint8_t)z[p + 1] | (uint8_t)z[p + 2] << 8;
    if ((uint8_t)z[p + 3] != (uint8_t)~len || (uint8_t)z[p + 4] != (uint8_t)(~len >> 8)) return false;
    raw += z.substr(p + 5, len);
    p += 5 + len;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (unsigned char c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
  const uint32_t want = uint32_t((uint8_t)z[p] << 24 | (uint8_t)z[p + 1] << 16 | (uint8_t)z[p + 2] << 8 | (uint8_t)z[p + 3]);
  if (want != (b << 16 | a) || raw.size() != size_t(h) * (size_t(w) * 4 + 1)) return false;
  rgba.clear();
  for (uint32_t y = 0; y < h; ++y) {
    if (raw[size_t(y) * (w * 4 + 1)] != 0) return false;
    rgba.insert(rgba.end(), raw.begin() + size_t(y) * (w * 4 + 1) + 1, raw.begin() + size_t(y + 1) * (w * 4 + 1));
  }
  return true;
}

static assets::Texture Tex(const char* name, assets::TexFormat f, uint32_t w, uint32_t h, std::vector<uint8_t> data, uint32_t mips = 1) {
  assets::Texture t;
  t.name = name, t.format = f, t.width = w, t.height = h, t.mips = mips, t.faces = 1, t.data = std::move(data);
  return t;
}

static std::atomic<uint64_t> g_clock{0};
static std::filesystem::path g_dir;
static bool Source(td::Config& c) {
  c.names = td::ParseNames("  Caa_M_ToronB , rin_pos01,, ji_top");
  c.frame = 0;
  c.dir = g_dir;
  return true;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant"))
      td::g_plant = !std::strcmp(argv[i + 1], "swap_rb") ? 1 : !std::strcmp(argv[i + 1], "content_ignored") ? 2 : !std::strcmp(argv[i + 1], "no_ignore") ? 3
                    : !std::strcmp(argv[i + 1], "no_end") ? 4 : !std::strcmp(argv[i + 1], "no_cap") ? 5 : !std::strcmp(argv[i + 1], "mat_ungated") ? 6 : 0;

  std::string why;
  std::vector<uint8_t> rgba;
  {
    const auto bgra = Tex("a", assets::TexFormat::kB8G8R8A8, 1, 1, {10, 20, 30, 40});
    const auto rgb = Tex("b", assets::TexFormat::kR8G8B8A8, 1, 1, {30, 20, 10, 40});
    std::vector<uint8_t> o1, o2;
    const bool ok = td::DecodeRgba(bgra, o1, why) && td::DecodeRgba(rgb, o2, why);
    Check(ok && o1 == std::vector<uint8_t>({30, 20, 10, 40}) && o2 == std::vector<uint8_t>({30, 20, 10, 40}), "decode.channel_order", "B8G8R8A8 and R8G8B8A8 both give R30 G20 B10 A40");
  }
  {
    // BC1: c0 = 0xF800 (red), c1 = 0x001F (blue), c0 > c1 so four colours; indices 0, 1, 2, 3 across the first row.
    std::vector<uint8_t> blk = {0x00, 0xF8, 0x1F, 0x00, 0xE4, 0, 0, 0};   // 0xE4 = 11 10 01 00: texel 0 -> index 0, 1 -> 1, 2 -> 2, 3 -> 3
    std::vector<uint8_t> o;
    const bool ok = td::DecodeRgba(Tex("c", assets::TexFormat::kBC1, 4, 4, blk), o, why);
    Check(ok && o[0] == 255 && o[1] == 0 && o[2] == 0 && o[4] == 0 && o[6] == 255 && o[8] == 170 && o[10] == 85 && o[12] == 85 && o[14] == 170 && o[3] == 255, "decode.bc1", "red, blue, 2/3 red + 1/3 blue, 1/3 red + 2/3 blue");
    std::vector<uint8_t> b3 = {255, 0, 0, 0, 0, 0, 0, 0};   // alpha 255, 0; all indices 0 -> 255
    b3.insert(b3.end(), blk.begin(), blk.end());
    b3[2] = 0x01;   // texel 0 alpha index 1 (= a1 = 0), the rest index 0 (= a0 = 255)
    o.clear();
    const bool ok3 = td::DecodeRgba(Tex("d", assets::TexFormat::kBC3, 4, 4, b3), o, why);
    Check(ok3 && o[3] == 0 && o[7] == 255 && o[0] == 255, "decode.bc3", "alpha from its own block");
  }
  {
    // the same bytes as ours and as the game's (rf_c_core.cpp builds g from the guest picture: same format, size, data) give the same PNG file
    g_dir = std::filesystem::current_path() / "tex_dump_out";
    std::error_code ec;
    std::filesystem::remove_all(g_dir, ec);
    td::g_source.store(&Source);
    td::g_frame.store(&g_clock);
    std::vector<uint8_t> px = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160};
    const auto ours = Tex("caa_m_toronB", assets::TexFormat::kB8G8R8A8, 2, 2, px);
    auto game = ours;
    Check(td::Wanted("CAA_M_TORONB") && td::Wanted("rin_pos01") && !td::Wanted("rin_pos03"), "dump.names", "trimmed, lowercased, case-insensitive; rin_pos03 not asked");
    Check(td::Dump("ours", ours, "model m") && td::Dump("game", game, "stage list"), "dump.once_per_side", "first of each side written");
    Check(!td::Dump("ours", ours, "model m2") && !td::Dump("game", game, "stage list") && td::Dump("ours", Tex("rin_pos01", assets::TexFormat::kR8G8B8A8, 1, 1, {1, 2, 3, 4}), "m"), "dump.once_per_side", "a repeat writes nothing; another name is its own");
    const std::string a = Slurp(g_dir / "caa_m_toronb_ours.png"), b = Slurp(g_dir / "caa_m_toronb_game.png");
    Check(!a.empty() && a == b, "decode.same_for_both", "ours and game files are byte-equal for equal pictures");
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> back;
    const bool rd = ReadPng(a, w, h, back);
    Check(rd && w == 2 && h == 2 && back == std::vector<uint8_t>({30, 20, 10, 40, 70, 60, 50, 80, 110, 100, 90, 120, 150, 140, 130, 160}), "png.structure", "signature, CRCs, stored blocks, Adler32, pixels read back as R,G,B,A");
    td::NoteMat("Caa_M_ToronB", "shader=yBG_UVScroll vs=a ps=b");
    td::NoteMat("caa_m_toronb", "shader=yBG_UVScroll vs=a ps=b");   // the same line: once
    td::NoteGameMissing("rin_pos03", "not in the stage texture list");
    const std::string txt = Slurp(g_dir / "texdump.txt");
    const auto count = [&](const char* s) { size_t n = 0, p = 0; while ((p = txt.find(s, p)) != std::string::npos) ++n, p += std::strlen(s); return n; };
    Check(txt.find("format B8G8R8A8 2x2 mips 1") != std::string::npos && count("mat caa_m_toronb: shader=yBG_UVScroll") == 1 && count("NO PICTURE") == 1, "dump.text_line", "format, size, mips, one mat line, the missing game name");
    // a NEW picture under a dumped name (the game's later paint reaches us through a set rebuild) is its own file; the same picture again writes nothing
    auto painted = ours;
    painted.data[0] = 11;
    const bool second = td::Dump("ours", painted, "model m3");
    const bool again = td::Dump("ours", painted, "model m4");
    Check(second && !again && std::filesystem::exists(g_dir / "caa_m_toronb_ours_2.png") && Slurp(g_dir / "texdump.txt").find("picture 2 content ") != std::string::npos, "dump.new_picture",
          "a changed picture under the same name is written again (NAME_ours_2.png), once");
    int more = 0;
    for (int k = 0; k < 4; ++k) {
      auto p = ours;
      p.data[1] = uint8_t(200 + k);
      more += td::Dump("ours", p, "model m5") ? 1 : 0;
    }
    Check(more == 2, "dump.cap", "pictures 3 and 4 written, the 5th and 6th refused");
    Check(Slurp(g_dir / ".gitignore") == "*\n", "dump.ignored", "the dump folder ignores itself");
    // S111 CLAIMCLASH: the desk's two objects of one name: the stage-list copy and the live key are two pictures, two files, and the text says which one the desk samples
    {
      const auto list = Tex("ji_top", assets::TexFormat::kB8G8R8A8, 2, 2, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
      auto key = list;
      key.data[0] = 99;   // the painted key differs from the stock list copy
      const bool a = td::Dump(td::GameListSide("ji_top"), list, td::ListNote("ji_top") + "stage list"), b = td::Dump(td::kSideGameKey, key, td::DeskKeyNote(7));
      const std::string t2 = Slurp(g_dir / "texdump.txt");
      const std::string pl = Slurp(g_dir / "ji_top_game_list.png"), pk = Slurp(g_dir / "ji_top_game_key.png");
      Check(a && b && !pl.empty() && !pk.empty() && pl != pk && !std::filesystem::exists(g_dir / "ji_top_game.png") && std::string(td::GameListSide("caa_m_toronb")) == "game",
            "dump.desk_two_objects", "ji_top_game_list.png and ji_top_game_key.png are two different files, no ji_top_game.png; another name keeps game");
      Check(t2.find("game_list ji_top") != std::string::npos && t2.find("game_key ji_top") != std::string::npos && t2.find("the picture the desk SAMPLES") != std::string::npos &&
                t2.find("NOT what the desk samples") != std::string::npos,
            "dump.desk_sampled_text", "texdump.txt names which object the desk samples");
    }
    // S114 CLEANUP: the desk key's seen-set is the dump's own state (it was a function-local static in rf_props.cpp)
    Check(td::FirstKey(7, 0xABC) && !td::FirstKey(7, 0xABC) && td::FirstKey(8, 0xABC) && td::FirstKey(7, 0xABD), "dump.key_once",
          "a (holder, picture) pair is taken once; another holder or a new picture is its own");
    // the frame gate: a bind before N is not taken and does not use the name up
    td::detail::S().done.clear();
    td::detail::S().cfg.frame = 100;
    g_clock = 99;
    const bool early = td::Wanted("rin_pos01");
    g_clock = 100;
    const bool late = td::Wanted("rin_pos01");
    Check(!early && late, "dump.frame_gate", "frame 99 refused, frame 100 taken");
    // S111 TEXFIND: `*` = every name inside [frame, frame_end), at most max_pics pictures, then one CAP line
    {
      auto& st = td::detail::S();
      st.done.clear(), st.pics.clear(), st.mats.clear(), st.total_pics = st.total_bytes = 0, st.capped.store(false);
      st.cfg.names = td::ParseNames("*"), st.cfg.all = true, st.cfg.frame = 10, st.cfg.frame_end = 20, st.cfg.max_pics = 2;
      g_clock = 9;
      const bool before = td::Wanted("anything_at_all");
      g_clock = 10;
      const bool in = td::Wanted("Anything_At_All");
      g_clock = 20;
      const bool after = td::Wanted("anything_at_all");
      Check(!before && in && !after, "dump.all_window", "`*` takes any name from frame 10 up to (not including) frame 20");
      g_clock = 15;
      for (int k = 0; k < td::kMatLinesPerName; ++k) td::NoteMat("mat_full", "line " + std::to_string(k));
      Check(!td::WantedMat("mat_full") && td::WantedMat("mat_room") && td::Wanted("mat_full"), "dump.mat_gate",
            "a name with its 12 `mat` lines is not formatted again (WantedMat false, Wanted still true); another name is");
      const bool w1 = td::Dump("ours", Tex("pic_one", assets::TexFormat::kR8G8B8A8, 1, 1, {1, 2, 3, 4}), "m");
      const bool w2 = td::Dump("ours", Tex("pic_two", assets::TexFormat::kR8G8B8A8, 1, 1, {5, 6, 7, 8}), "m");
      const bool w3 = td::Dump("ours", Tex("pic_three", assets::TexFormat::kR8G8B8A8, 1, 1, {9, 9, 9, 9}), "m");
      const std::string txt2 = Slurp(g_dir / "texdump.txt");
      Check(w1 && w2 && !w3 && !td::Wanted("pic_four") && txt2.find("CAP reached") != std::string::npos && !std::filesystem::exists(g_dir / "pic_three_ours.png"), "dump.all_cap",
            "the third picture is refused at the cap of 2, one CAP line, nothing more is wanted");
      // the byte cap (1.5 GiB of PNG): two 16384 x 16384 pictures (1 GiB each by the estimate; the decode refuses that size, so nothing is allocated or written) -> the second trips it
      st.done.clear(), st.pics.clear(), st.total_pics = st.total_bytes = 0, st.capped.store(false), st.cfg.max_pics = 1000;
      std::filesystem::remove(g_dir / "texdump.txt", ec);
      td::Dump("ours", Tex("big_one", assets::TexFormat::kR8G8B8A8, 16384, 16384, {1, 2, 3, 4}), "m");
      td::Dump("ours", Tex("big_two", assets::TexFormat::kR8G8B8A8, 16384, 16384, {5, 6, 7, 8}), "m");
      const std::string txt3 = Slurp(g_dir / "texdump.txt");
      Check(txt3.find("ours big_one: picture 1") != std::string::npos && txt3.find("big_two: picture") == std::string::npos && txt3.find("CAP reached: 1 pictures, 1024 MiB") != std::string::npos &&
                !td::Wanted("pic_five"),
            "dump.all_bytes", "the picture that would pass 1.5 GiB of PNG is refused with one CAP line, under a picture cap of 1000");
      st.cfg.all = false, st.cfg.frame_end = 0, st.cfg.names = td::ParseNames("rin_pos01");
      Check(td::Wanted("rin_pos01") && !td::Wanted("pic_four"), "dump.names_unchanged", "a name list still takes only its names, no end frame");
    }
  }
  std::printf(g_fail ? "FAILED %d\n" : "ALL PASS\n", g_fail);
  return g_fail ? 1 : 0;
}
