// S112 ATTCORE: the host unit of src\importer\attire_card.h (an imported superstar's attires: the card lines, the rows a build makes, the game's COS record).
//   attire_card_unit.exe     every check must PASS (exit 0).   Built and run (with its planted twins) by tools\importer\attire_card_selftest.py.
// No game files, no game memory: the card goes through src\seat_card.h's own writer and reader (the older reader's view of a card with attire lines),
// in a file under the system's temp folder (removed again).
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "attire_card.h"
#include "attire_save.h"
#include "seat_card.h"

namespace at = importer::attires;
namespace sc = wwe2k14::seat_card;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const std::string& what) {
  ++g_checks;
  if (!ok) ++g_fail, std::printf("FAIL %s\n", what.c_str());
}
static uint32_t Be(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
static bool SameList(const importer::AttireList& a, const importer::AttireList& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i].ring != b[i].ring || a[i].entrance != b[i].entrance || a[i].ring_has_entrance != b[i].ring_has_entrance || a[i].name != b[i].name) return false;
  return true;
}
// The card through seat_card.h's writer, back through its reader: the extra lines an older reader keeps.
static sc::Card RoundTrip(const sc::Card& c) {
  namespace fs = std::filesystem;
  sc::Card out;
  std::string err;
  const fs::path p = fs::temp_directory_path() / ("attire_card_unit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt");
  const bool wrote = sc::WriteCard(p, c, &err);
  Check(wrote, "the card is written (" + err + ")");
  const bool ok = wrote && sc::ReadCard(p, out, err);
  std::error_code ec;
  fs::remove(p, ec);
  Check(ok, "the card reads back (" + err + ")");
  return out;
}
static sc::Card Base() {
  sc::Card c;
  c.key = "0000001A", c.name = "Imported", c.short_name = "IMP", c.source = "sources\\main.pac";
  c.extra.emplace_back("file_form", "2");
  c.extra.emplace_back("built_on", "4");
  return c;
}

int main() {
  // ---- 1. an old card (no attire line) reads as ONE attire; a one-row list writes nothing, the card's other lines unchanged
  {
    sc::Card c = Base();
    const importer::AttireList l = at::GetLines(c.extra, "MAIN");
    Check(l.size() == 1 && l[0].ring == "MAIN" && l[0].entrance.empty(), "old card: one row, ring = source, no entrance");
    Check(at::GameCount(c.extra) == 1, "old card: the game offers 1 (no record)");
    sc::Card d = c;
    at::PutLines(d.extra, importer::AttireList(1));
    Check(sc::CardText(d) == sc::CardText(c), "a one-row list leaves the card text as it was");
    Check(!at::AnyRows(importer::AttireList(1)) && !at::AnyRows({}), "one row / none: nothing beyond today's attire");
  }
  // ---- 2. a list one past the cap (kMaxAttires = 10, one digit per attire): the card keeps ten rows, the game offers ten
  {
    importer::AttireList l(11);
    l[0].ring = "IGNORED (row 0 is source)";
    for (int k = 1; k < 11; ++k) l[size_t(k)].ring = "sources\\att " + std::to_string(k) + ".pac", l[size_t(k)].ring_has_entrance = (k % 2) == 1;
    sc::Card c = Base();
    at::PutLines(c.extra, l);
    int rings = 0;
    for (auto& kv : c.extra) rings += kv.first == at::kRingKey;
    Check(rings == 9, "11 rows: 9 ring lines (row 0's ring is `source`, rows past 10 are not written), got " + std::to_string(rings));
    const sc::Card r = RoundTrip(c);
    importer::AttireList want = l;
    want.resize(10);
    want[0].ring = "sources\\main.pac";
    Check(SameList(at::GetLines(r.extra, r.source), want), "10 rows: the card reads back the same rows (paths with spaces, the flags)");
    Check(at::GameCount(r.extra) == 10, "10 rows: the game offers 10 (one digit per attire), got " + std::to_string(at::GameCount(r.extra)));
    Check(at::BuiltRows(l) == 10, "11 rows: at most 10 count");
    Check(r.extra.size() >= 2 && r.extra[0].first == "file_form" && r.extra[1].first == "built_on", "the card's other extra lines are kept, in order");
    sc::Card c2 = r;
    at::PutLines(c2.extra, at::GetLines(r.extra, r.source));
    Check(at::AttireLinesOf(c2.extra) == at::AttireLinesOf(r.extra) && c2.extra.size() == r.extra.size(), "writing the same rows again changes nothing");
    at::PutLines(c2.extra, importer::AttireList(1));
    Check(at::AttireLinesOf(c2.extra).empty() && at::GameCount(c2.extra) == 1, "back to one row: the attire lines go");
  }
  // ---- 3. an entrance from a separate pac (row 0 and row 2), row 1 with none
  {
    importer::AttireList l(3);
    l[0].ring = "x", l[0].entrance = "sources\\ent zero.pac";
    l[1].ring = "sources\\r1.pac";
    l[2].ring = "sources\\r2.pac", l[2].entrance = "sources\\e2.pac";
    sc::Card c = Base();
    at::PutLines(c.extra, l);
    const sc::Card r = RoundTrip(c);
    const importer::AttireList got = at::GetLines(r.extra, "SRC");
    Check(got.size() == 3 && got[0].ring == "SRC" && got[0].entrance == "sources\\ent zero.pac" && got[1].entrance.empty() && got[2].entrance == "sources\\e2.pac",
          "entrances: row 0 and row 2 read back, row 1 has none");
    Check(at::GameCount(r.extra) == 3, "three rows: the game offers 3");
    importer::AttireList only0(1);
    only0[0].entrance = "e.pac";
    Check(at::AnyRows(only0), "one row with an entrance pac: more than today's attire");
  }
  // ---- 4. the reader's rules: a gap ends the rows; bad lines are ignored; the writer stops at a row it cannot write
  {
    sc::Card c = Base();
    c.extra.emplace_back(at::kRingKey, "1 0 a.pac");
    c.extra.emplace_back(at::kRingKey, "3 0 c.pac");     // (no row 2)
    c.extra.emplace_back(at::kRingKey, "0 0 zero.pac");  // row 0's ring is never a line
    c.extra.emplace_back(at::kRingKey, "10 0 past.pac"); // past the cap (a hand-edited card)
    c.extra.emplace_back(at::kRingKey, "2 7 bad-flag.pac");
    c.extra.emplace_back(at::kEntranceKey, "x e.pac");
    const importer::AttireList l = at::GetLines(c.extra, "S");
    Check(l.size() == 2 && l[1].ring == "a.pac", "a gap ends the rows (row 3 without row 2 is not read), got " + std::to_string(l.size()));
    Check(at::GameCount(c.extra) == 2, "the game counts the contiguous rows only");
    importer::AttireList w(3);
    w[1].ring = "a.pac";  // row 2 has no ring: rows stop there
    sc::Card d = Base();
    at::PutLines(d.extra, w);
    Check(at::GetLines(d.extra, "S").size() == 2, "a row with no ring is not written (nor any after it)");
    importer::AttireList nl(2);
    nl[1].ring = "a\nb.pac";
    sc::Card e = Base();
    at::PutLines(e.extra, nl);
    Check(at::AttireLinesOf(e.extra).empty(), "a path with a line break is not written");
  }
  // ---- 5. the game's COS record and table (big-endian, as the game's loader leaves them in memory)
  {
    const auto r = at::CosRecordBE(498, 3);
    Check(Be(&r[0]) == 498 && Be(&r[4]) == 3, "record: id 498, 3 slots");
    Check(Be(&r[8]) == at::kOriginalAttireText && Be(&r[16]) == 84981 && Be(&r[24]) == 84982 && at::SeatLabelId(498, 2) == 84982,
          "record: labels 9, 84981, 84982 (his seat's own texts)");
    Check(Be(&r[12]) == 0xFFFFFFFFu && Be(&r[20]) == 0xFFFFFFFFu && Be(&r[28]) == 0xFFFFFFFFu, "record: every slot open (unlock -1)");
    Check(Be(&r[32]) == 0 && Be(&r[36]) == 0, "record: slot 3 empty");
    Check(Be(&at::CosRecordBE(400, 12)[4]) == 10 && Be(&at::CosRecordBE(400, 0)[4]) == 1, "record: the count is clamped to 1..10");
    const auto t = at::CosTableBE(498, 3);
    Check(t.size() == 8804 && Be(&t[8800]) == 1 && std::memcmp(t.data(), r.data(), 88) == 0, "table: 8804 bytes, the record at +0, count 1 at +8800");
    bool zero = true;
    for (size_t i = 88; i < 8800; ++i) zero = zero && t[i] == 0;
    Check(zero, "table: nothing between the record and the count");
  }
  // ---- 6. the label ids the text find answers (S112 ATTIRENAME): seat S slot k = text 80000 + S x 10 + k (S 100..499, k 1..9)
  {
    int s = 0, k = 0;
    Check(at::SeatSlotOf(84981, s, k) && s == 498 && k == 1 && at::SeatSlotOf(81009, s, k) && s == 100 && k == 9, "labels: 84981 = seat 498 slot 1, 81009 = seat 100 slot 9");
    Check(!at::SeatSlotOf(84980, s, k) && !at::SeatSlotOf(80999, s, k) && !at::SeatSlotOf(85000, s, k) && !at::SeatSlotOf(9, s, k) && !at::SeatSlotOf(66001, s, k) &&
              !at::SeatSlotOf(64497, s, k),
          "labels: slot 0 and every other text id are not ours");
  }
  // ---- 8. S112 ATTIRENAME: the rows' names, with and without names; an old card reads the defaults; the cap and the characters
  {
    importer::AttireList l(4);
    l[0].ring = "x", l[0].name = "ROW ZERO";                      // (row 0's name is the game's own: never a line)
    l[1].ring = "sources\\r1.pac", l[1].name = "  Black Trunks 2  ";
    l[2].ring = "sources\\r2.pac";                                // no name: "Attire 3"
    l[3].ring = "sources\\r3.pac", l[3].name = "Attire 4";        // its default typed in: no line
    sc::Card c = Base();
    at::PutLines(c.extra, l);
    int names = 0;
    for (auto& kv : c.extra) names += kv.first == at::kNameKey;
    Check(names == 1, "names: only row 1's name is a line (row 0, a blank name and the default are not), got " + std::to_string(names));
    const sc::Card r = RoundTrip(c);
    const importer::AttireList got = at::GetLines(r.extra, "SRC");
    Check(got.size() == 4 && got[0].name.empty() && got[1].name == "Black Trunks 2" && got[2].name.empty() && got[3].name.empty(),
          "names: row 1's reads back trimmed; the others have none");
    const auto nm = at::NamesOf(r.extra);
    Check(nm[1] == "Black Trunks 2" && nm[2] == "Attire 3" && nm[3] == "Attire 4" && nm[9] == "Attire 10", "names: the game's labels (his name, else Attire k+1)");
    importer::AttireList bare = l;
    for (auto& x : bare) x.name.clear();
    sc::Card unnamed = Base();
    at::PutLines(unnamed.extra, bare);
    Check(at::AttireLinesOf(r.extra) == at::AttireLinesOf(unnamed.extra), "names: a rename is not a change of his file (AttireLinesOf leaves names out)");
    sc::Card c2 = r;
    importer::AttireList renamed = got;
    renamed[1].name = "Other";
    renamed[2].name = "New one";
    at::PutLines(c2.extra, renamed);
    int n2 = 0;
    for (auto& kv : c2.extra) n2 += kv.first == at::kNameKey;
    Check(n2 == 2 && at::GetLines(c2.extra, "S")[1].name == "Other", "names: writing again replaces the old name lines, got " + std::to_string(n2));
    sc::Card old = Base();
    old.extra.emplace_back(at::kRingKey, "1 0 a.pac");
    old.extra.emplace_back(at::kRingKey, "2 0 b.pac");
    const auto on = at::NamesOf(old.extra);
    Check(at::GetLines(old.extra, "S")[1].name.empty() && on[1] == "Attire 2" && on[2] == "Attire 3", "names: an old card (no name line) reads Attire 2, Attire 3");
    Check(at::CleanName(std::string(40, 'W')).size() == at::kMaxNameChars, "names: cut at kMaxNameChars");
    Check(at::CleanName("A\tB\xC3\xA9 C ") == "AB C", "names: printable ASCII only, trimmed");
    Check(at::CleanName("   ").empty(), "names: blank = no name (the default)");
    sc::Card bad = Base();
    bad.extra.emplace_back(at::kRingKey, "1 0 a.pac");
    bad.extra.emplace_back(at::kNameKey, "0 Zero");
    bad.extra.emplace_back(at::kNameKey, "1 " + std::string(30, 'x'));
    bad.extra.emplace_back(at::kNameKey, "x y");
    const importer::AttireList bl = at::GetLines(bad.extra, "S");
    Check(bl[0].name.empty() && bl[1].name == std::string(at::kMaxNameChars, 'x'), "names: row 0's and bad lines are not read; a long hand-edited name is cut");
  }
  // ---- 7. his file keeps what his rows replaced (attire_save.h): written as a pac, read back and undone, his EMD is his model again, so a rebuild writes
  //         exactly the card's current rows (a removed row's model leaves his file, his own entrance comes back)
  {
    namespace io = importer::io;
    auto blob = [](uint8_t v, size_t n) { return io::Bytes(n, v); };
    io::Pac p;
    io::Dir emd;
    emd.tag = "EMD ", emd.kind = 1;
    auto add = [&](const char* n, io::Bytes b, int alias) {
      io::Entry e;
      e.name = n, e.blob = std::move(b), e.alias = alias;
      emd.ents.push_back(std::move(e));
    };
    add("00049702", blob(1, 512), -1);  // his ring model
    add("00049704", blob(2, 256), -1);  // his own entrance model
    add("00049712", {}, 0);             // a base attire's alias row (of his ring model)
    add("00049700", blob(3, 256), -1);
    p.dirs.push_back(emd);
    const io::Dir model = emd;
    io::Dir save = at::NewSave();
    io::Dir& e = p.dirs[0];
    at::PutEmd(e, save, "00049704", blob(7, 768));  // row 0's separate entrance over his own
    at::PutEmd(e, save, "00049704", blob(6, 256));  // (the same name again: the first write is the one recorded)
    at::PutEmd(e, save, "00049712", blob(8, 256));  // row 1's ring over the base alias
    at::PutEmd(e, save, "00049714", blob(9, 256));  // row 1's entrance: a new name
    at::PutEmd(e, save, "00049710", blob(10, 256));
    Check(e.ents.size() == 6 && save.ents.size() == 4, "rows: two names added, two replaced in place, four saves (got " + std::to_string(e.ents.size()) + ", " +
                                                          std::to_string(save.ents.size()) + ")");
    Check(e.ents[1].blob == blob(6, 256) && e.ents[2].alias < 0 && e.ents[2].blob == blob(8, 256), "rows: the names hold the rows' bytes");
    p.dirs.push_back(save);
    io::Entry al;  // MakeFile's base aliases come after the rows
    al.name = "00049732", al.alias = 0;
    p.dirs[0].ents.push_back(al);
    io::Entry late, late_al;  // (a real row after the rows and an alias of it: its index moves when the added rows go)
    late.name = "00049762", late.blob = blob(11, 256);
    late_al.name = "00049772", late_al.alias = int(p.dirs[0].ents.size());
    p.dirs[0].ents.push_back(late), p.dirs[0].ents.push_back(late_al);
    io::Pac back;
    std::string err;
    const io::Bytes bytes = io::WritePac(p);
    Check(!bytes.empty() && io::ReadPac(bytes, back, err), "the pac with its rows is written and read back (" + err + ")");
    const bool undone = at::RestoreSaved(back, err);
    Check(undone, "the rows are undone (" + err + ")");
    Check(!back.FindDir(at::kSaveTag), "the save directory goes with them");
    const io::Dir* got = back.FindDir("EMD ");
    bool same = got && got->ents.size() == model.ents.size() + 3;
    for (size_t i = 0; same && i < model.ents.size(); ++i)
      same = got->ents[i].name == model.ents[i].name && got->ents[i].alias == model.ents[i].alias && io::Blob(*got, got->ents[i]) == io::Blob(model, model.ents[i]);
    const size_t m = model.ents.size();
    same = same && got->ents[m].name == "00049732" && got->ents[m].alias == 0 && got->ents[m + 1].name == "00049762" &&
           got->ents[m + 2].name == "00049772" && got->ents[m + 2].alias == int(m + 1) && io::Blob(*got, got->ents[m + 2]) == blob(11, 256);
    Check(same, "undone: his EMD is his model again (his entrance back, the alias row back, the added rows gone, the later alias row re-pointed)");
    io::Pac none;
    none.dirs.push_back(model);
    Check(at::RestoreSaved(none, err) && none.dirs[0].ents.size() == model.ents.size(), "a file with no saved rows is left as it is");
  }
  if (g_fail) {
    std::printf("FAIL attire_card_unit: %d of %d checks failed\n", g_fail, g_checks);
    return 1;
  }
  std::printf("PASS attire_card_unit (%d checks)\n", g_checks);
  return 0;
}
