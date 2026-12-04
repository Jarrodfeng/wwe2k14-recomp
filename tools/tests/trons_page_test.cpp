// S114 TRONSPHONE: host unit for the phone launcher's MODS > TRONS page rules (src\launcher\trons_page_core.h), the tron replacement
// files (src\tron_files_core.h, the PC launcher's AssignTron / RevertTron / AllOverrides rule) with the custom slots (src\tron_slots_ui_core.h),
// and the wrestler -> tron table the phone reads (src\assets\id_names.h CharacterTron). Planted twins: each wrong in one way the checks
// must see. 0 game runs.
//   pwsh -NoProfile -File tools\tests\trons_page_test.ps1
//   (clang++ -std=c++20 -I src tools\tests\trons_page_test.cpp; run with a scratch folder as its argument)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "assets/id_names.h"
#include "launcher/trons_page_core.h"
#include "tron_auto_on_core.h"
#include "tron_files_core.h"
#include "tron_slots_ui_core.h"

namespace fs = std::filesystem;
namespace tp = wwe2k14::trons_page;
namespace tf = wwe2k14::tron_files;
namespace ts = wwe2k14::tron_slots_ui;
namespace tc = wwe2k14::tron_slots_core;
namespace ta = wwe2k14::tron_auto_on;

static int g_fail = 0, g_pass = 0;
#define CHECK(x)                                                     \
  do {                                                               \
    if (x) ++g_pass;                                                 \
    else ++g_fail, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

// ---- planted twins (each one wrong in one way the checks must see)
// (a) the badge keyed by the superstar's id instead of the tron he plays: Stone Cold (101) plays 658, so a replaced 658 is missed
static std::vector<tp::Row> TwinRosterById(const std::vector<tp::Wrestler>& ws, const std::map<int, std::string>& replaced) {
  std::vector<tp::Row> rows = tp::BuildRoster(ws, replaced);
  for (tp::Row& r : rows) r.custom = replaced.count(r.id) != 0;
  return rows;
}
// (b) a case-sensitive search: "STONE" does not find "Stone Cold"
static bool TwinMatchesCase(const tp::Row& r, const std::string& q) { return q.empty() || r.name.find(q) != std::string::npos; }
// (c) a purpose parser that reads "@tron:" (no number) as tron 0: a picked video would land on 0.mp4
static tp::Purpose TwinParseAtoi(const std::string& tag) {
  tp::Purpose p;
  if (tag.rfind("@tron:", 0) == 0) p.kind = tp::Purpose::kAssign, p.tron = std::atoi(tag.c_str() + 6);
  return p;
}
// (d) an assign that leaves the number's other videos: the game plays the first in kTronExts order (.bik2 before .mp4)
static std::string TwinAssignKeepsOthers(const fs::path& dir, int tron, const fs::path& src) {
  std::error_code ec;
  fs::copy_file(src, dir / (std::to_string(tron) + tf::AssignedExt(src, false)), fs::copy_options::overwrite_existing, ec);
  return ec ? ec.message() : "";
}
// (e) an overrides list that counts a custom slot's video as a replacement (a "revert all" would delete it)
static std::map<int, fs::path> TwinOverridesWithSlots(const fs::path& dir) {
  std::map<int, fs::path> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    const std::string n = tf::U8(e.path().filename());
    const std::string stem = n.substr(0, n.find('.'));
    if (!stem.empty() && stem.find_first_not_of("0123456789") == std::string::npos && tf::IsTronExt(tf::TronExt(e.path())))
      out[std::stoi(stem)] = e.path();
  }
  return out;
}

// (f) S112 TRONAUTOON: a delete that turns USE MY VIDEOS off when no custom video is left (Jarrod: a delete never turns it off)
static bool TwinOffWhenNoneLeft(ta::Change c, const std::string& err, bool& on, const fs::path& dir) {
  if (c == ta::Change::kDelete || c == ta::Change::kRevert) {
    if (!tf::AnyVideo(dir)) on = false;
    return false;
  }
  return ta::AfterChange(c, err, on);
}

// ---- the checks (each true when the thing checked is right; used on ours and on the twins)
static const std::vector<tp::Wrestler> kWs = {
    {343, "Brock Lesnar", 343}, {101, "Stone Cold Steve Austin", 658}, {367, "Seth Rollins", 403}, {368, "Roman Reigns", 403}, {999, "", 999}};
static bool StoneColdCustom(const std::vector<tp::Row>& rows) {
  for (const tp::Row& r : rows)
    if (r.id == 101) return r.custom && r.ext == ".mp4";
  return false;
}
static bool FindsUpper(bool (*m)(const tp::Row&, const std::string&)) {
  tp::Row r;
  r.id = 101, r.name = "Stone Cold Steve Austin", r.tron = 658;
  return m(r, "STONE") && m(r, "stone") && m(r, "  cold ");
}
static bool NoNumberIsNone(tp::Purpose (*parse)(const std::string&)) { return parse("@tron:").kind == tp::Purpose::kNone; }
static void Touch(const fs::path& p, const std::string& body = "x") { std::ofstream(p, std::ios::binary) << body; }

int main(int argc, char** argv) {
  // ---- the roster, the badge, the search
  const std::map<int, std::string> replaced = {{658, ".mp4"}};
  const std::vector<tp::Row> rows = tp::BuildRoster(kWs, replaced);
  CHECK(rows.size() == 4);  // the nameless one is left out
  CHECK(rows[0].name == "Brock Lesnar" && rows[1].name == "Roman Reigns" && rows[2].name == "Seth Rollins" && rows[3].id == 101);
  CHECK(StoneColdCustom(rows));
  CHECK(!StoneColdCustom(TwinRosterById(kWs, replaced)));  // twin (a) caught
  CHECK(!rows[0].custom && std::string(tp::Badge(rows[0].custom)) == "DEFAULT" && std::string(tp::Badge(true)) == "CUSTOM");
  CHECK(rows[1].shared.size() == 1 && rows[1].shared[0] == 367 && rows[0].shared.empty());  // The Shield's 403
  CHECK(tp::CountCustom(rows) == 1);
  CHECK(FindsUpper(tp::Matches));
  CHECK(!FindsUpper(TwinMatchesCase));  // twin (b) caught
  CHECK(tp::Matches(rows[3], "65") && tp::Matches(rows[3], "10") && !tp::Matches(rows[3], "58") && tp::Matches(rows[3], "  "));
  CHECK(tp::Filter(rows, "", false).size() == 4 && tp::Filter(rows, "", true).size() == 1 && tp::Filter(rows, "403", false).size() == 2);
  CHECK(tp::Filter(rows, "reigns", true).empty());
  // ---- the card's labels
  CHECK(tp::FormatLabel(".mp4") == "MP4" && tp::FormatLabel(".alpha.mov") == "MOV (ALPHA)" && tp::FormatLabel(".bik2") == "BINK 2" &&
        tp::FormatLabel("") == "");
  CHECK(tp::SizeLabel(1280, 720) == "1280 x 720" && tp::SizeLabel(0, 720).empty());
  CHECK(tp::LengthLabel(10.2) == "0:10" && tp::LengthLabel(65.4) == "1:05" && tp::LengthLabel(0).empty() && tp::LengthLabel(719.6) == "12:00");
  CHECK(tp::TronLine(403, 2) == "TRON 403  (shared with 2 others)" && tp::TronLine(343, 0) == "TRON 343");
  // ---- what PLAY plays
  CHECK(tp::PickPreview(".mp4", false).source == tp::Source::kCustom && tp::PickPreview(".mp4", true).source == tp::Source::kCustom);
  CHECK(tp::PickPreview(".bik2", true).source == tp::Source::kBinkOnly && !tp::PickPreview(".bik2", true).why.empty());
  CHECK(tp::PickPreview("", true).source == tp::Source::kStock && tp::PickPreview("", false).source == tp::Source::kNone &&
        !tp::PickPreview("", false).why.empty());
  // ---- the picker's purpose
  for (const tp::Purpose& p : {tp::Purpose{tp::Purpose::kAdd, -1}, tp::Purpose{tp::Purpose::kAssign, 343}, tp::Purpose{tp::Purpose::kRefill, 845}}) {
    const tp::Purpose q = tp::ParsePurpose(tp::PurposeTag(p));
    CHECK(q.kind == p.kind && (p.kind == tp::Purpose::kAdd || q.tron == p.tron));
  }
  CHECK(NoNumberIsNone(tp::ParsePurpose) && tp::ParsePurpose("@tron:12a").kind == tp::Purpose::kNone && tp::ParsePurpose("").kind == tp::Purpose::kNone);
  CHECK(!NoNumberIsNone(TwinParseAtoi));  // twin (c) caught
  CHECK(tp::NameFromFile("My Tron.alpha.mp4") == "My Tron" && tp::NameFromFile("clip.MOV") == "clip" && tp::NameFromFile("a/b/x.y.mkv") == "x.y" &&
        tp::NameFromFile("noext") == "noext");
  // ---- the wrestler -> tron table (generated from db\ids\characters.json)
  CHECK(assets::CharacterTron(101) == 658 && assets::CharacterTron(367) == 403 && assets::CharacterTron(343) == 343);

  // ---- the files (a scratch folder)
  const fs::path root = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "trons_page_test";
  std::error_code ec;
  fs::remove_all(root, ec);
  const fs::path dir = root / "titantron", in = root / "in";
  fs::create_directories(dir), fs::create_directories(in);
  Touch(dir / "343.bik2", "old"), Touch(dir / "343.banner.txt", "video");
  Touch(in / "pick.mp4", "new");
  bool videos_on = false;  // S112 TRONAUTOON: the launcher's USE MY VIDEOS, off
  {
    const std::string err = tf::Assign(dir, 343, in / "pick.mp4");
    CHECK(err.empty());
    CHECK(ta::AfterChange(ta::Change::kAssign, err, videos_on) && videos_on);  // the assignment turned it on (the caller saves)
    CHECK(!ta::AfterChange(ta::Change::kAssign, err, videos_on) && videos_on);  // on already: no second save
  }
  CHECK(tc::FileFor(dir, 343) == dir / "343.mp4" && !fs::exists(dir / "343.bik2") && fs::exists(in / "pick.mp4"));  // copied, the old one gone
  {  // twin (d) caught: the .bik2 left behind still plays
    const fs::path d2 = root / "twin_d";
    fs::create_directories(d2);
    Touch(d2 / "343.bik2");
    TwinAssignKeepsOthers(d2, 343, in / "pick.mp4");
    CHECK(tc::FileFor(d2, 343) != d2 / "343.mp4");
  }
  CHECK(tf::Assign(dir, 343, in / "nope.mp4") .rfind("file not found", 0) == 0);
  {  // a failed assignment leaves it off; a new custom tron and a refilled one turn it on
    bool off = false;
    CHECK(!ta::AfterChange(ta::Change::kAssign, tf::Assign(dir, 343, in / "nope.mp4"), off) && !off);
    bool add = false, refill = false;
    CHECK(ta::AfterChange(ta::Change::kAdd, "", add) && add && ta::AfterChange(ta::Change::kRefill, "", refill) && refill);
  }
  Touch(in / "song.mp3");
  CHECK(tf::Assign(dir, 343, in / "song.mp3") == "use a .mp4, .mov, .mkv or .bik2 file");
  Touch(in / "Intro.alpha.mov");
  CHECK(tf::Assign(dir, 500, in / "Intro.alpha.mov", false, true).empty() && fs::exists(dir / "500.alpha.mov") && !fs::exists(in / "Intro.alpha.mov"));  // moved
  // a custom slot through the slots rule, its video moved in by Assign (the phone's ADD A VIDEO)
  Touch(in / "Mine.mp4");
  int id = -1;
  CHECK(ts::AddSlot(dir, "Mine", [&](int n) { return tf::Assign(dir, n, in / "Mine.mp4", false, true); }, &id).empty() && id == 823);
  CHECK(fs::exists(dir / "823.mp4") && !fs::exists(in / "Mine.mp4") && ts::BuildModel(dir, tc::ReadSlots(dir)).filled.size() == 1);
  Touch(dir / "343.banner.mp4");  // a banner video is no replacement
  const std::map<int, fs::path> ov = tf::Overrides(dir);
  CHECK(ov.size() == 2 && ov.count(343) && ov.count(500) && !ov.count(823));
  CHECK(TwinOverridesWithSlots(dir).count(823) == 1);  // twin (e) caught
  CHECK(tf::TronExt(ov.at(500)) == ".alpha.mov" && tf::AnyVideo(dir));
  CHECK(tf::Revert(dir, 343) == 1 && !fs::exists(dir / "343.mp4") && !fs::exists(dir / "343.banner.txt") && !fs::exists(dir / "343.banner.mp4"));
  CHECK(ts::RemoveSlot(dir, 823).empty() && !fs::exists(dir / "823.mp4") && ts::IsRetired(tc::ReadSlots(dir), 823));
  CHECK(tf::Revert(dir, 500) == 1 && !tf::AnyVideo(dir));
  {  // S112 TRONAUTOON: the deletes above left no custom video; the switch stays as the player left it
    CHECK(!ta::AfterChange(ta::Change::kDelete, "", videos_on) && !ta::AfterChange(ta::Change::kRevert, "", videos_on) && videos_on);
    bool off = false;
    CHECK(!ta::AfterChange(ta::Change::kDelete, "", off) && !off);  // nor turns it on
    bool twin = true;
    TwinOffWhenNoneLeft(ta::Change::kDelete, "", twin, dir);
    CHECK(!twin);  // twin (f) caught: it turned the switch off
  }
  fs::remove_all(root, ec);

  std::printf("trons_page_test: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
