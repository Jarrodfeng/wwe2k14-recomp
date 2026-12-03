// S112 STATEKEYS: host unit of src\state_keys_core.h (docs\research\s112\STATEKEYS.md). No game, no files: every byte is made up.
//   state_keys_unit.exe     every check must PASS (exit 0). Built and run (with its planted twins) by tools\seats\state_keys_selftest.py.
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "state_keys_core.h"

namespace sk = wwe2k14::state_keys;
namespace sr = wwe2k14::seat_refs;
namespace st = wwe2k14::seats;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const char* what) {
  ++g_checks;
  if (!ok) ++g_fail, std::printf("FAIL %s\n", what);
}

static const std::string kM = "AAAA0440", kX = "BBBB0450", kH = "CCCC0452", kY = "DDDD0450", kN = "EEEE0440";

static std::vector<uint8_t> Row(std::initializer_list<int> allies, std::initializer_list<int> rivals) {
  std::vector<uint8_t> r(204, 0);
  for (size_t k = 0; k < sr::kRefSlots; ++k) st::PutBe16(r.data() + sr::kAllyOff + 2 * k, sr::kNoChar), st::PutBe16(r.data() + sr::kRivalOff + 2 * k, sr::kNoChar);
  size_t k = 0;
  for (int a : allies) st::PutBe16(r.data() + sr::kAllyOff + 2 * k++, uint16_t(a));
  k = 0;
  for (int v : rivals) st::PutBe16(r.data() + sr::kRivalOff + 2 * k++, uint16_t(v));
  r[59] = 0x11, r[80] = 0x22;  // the bytes around the slots must never change
  return r;
}
static int Ally(const std::vector<uint8_t>& r, size_t k) { return st::Be16(r.data() + sr::kAllyOff + 2 * k); }
static int Rival(const std::vector<uint8_t>& r, size_t k) { return st::Be16(r.data() + sr::kRivalOff + 2 * k); }

// The frame: 440 (resident M), 441 (resident), 450 / 451 (guest seats), 452 (held). 200 is the game's own roster, 50 a created superstar.
static st::Roster MakeRoster() {
  st::Roster r;
  r.loaded = true;
  for (int s : {440, 441, 450, 451, 452}) {
    st::FrameSeat f;
    f.seat = s;
    r.frame.seats.push_back(f);
  }
  st::Resident a;
  a.seat = 440, a.key = kM;
  r.res.push_back(a);
  st::Resident b;
  b.seat = 441, b.key = "FFFF0441";
  r.res.push_back(b);
  r.held[452] = "held for the test";
  return r;
}

static void TestPack() {
  const st::Roster r = MakeRoster();
  const std::vector<uint8_t> row = Row({450, 440, 200, 451}, {452, 50});
  const std::map<int, std::string> owners = {{440, kM}, {450, kX}, {452, kH}, {451, "not-a-key"}};
  const sk::Refs p = sk::PackRefs(row.data(), r, owners);
  Check(p[0].kind == sk::RefKind::kMan && p[0].key == kX, "a guest seat's ally is exported as the man sitting there");
  Check(p[1].kind == sk::RefKind::kMan && p[1].key == kM, "a resident's seat is exported as the man sitting there");
  Check(p[2].kind == sk::RefKind::kKeep && p[6].kind == sk::RefKind::kKeep, "the game's own roster (200) and a created superstar (50) keep their id");
  Check(p[3].kind == sk::RefKind::kNobody, "a frame seat with no man known (no valid key) is exported as nobody");
  Check(p[4].kind == sk::RefKind::kKeep && p[4].key.empty(), "an empty slot stays as it is");
  Check(p[5].kind == sk::RefKind::kMan && p[5].key == kH, "a held seat whose owner is known is exported as that man");
  Check(p[7].kind == sk::RefKind::kKeep, "an empty rival slot stays as it is");
}

static void TestLay() {
  const st::Roster r = MakeRoster();
  const std::map<int, std::string> then = {{440, kM}, {450, kX}, {452, kH}};
  const std::vector<uint8_t> exported = Row({450, 440, 200, 451}, {452, 50});
  const sk::Refs refs = sk::PackRefs(exported.data(), r, then);
  // (REFLEAK review finding 1a) X left seat 450 and Y sits there now (kept): the slot must not pass to Y
  std::vector<uint8_t> a = exported;
  sk::Laid n = sk::LayRefs(a.data(), &refs, r, sk::SeatsOf({{440, kM}, {450, kY}, {452, kH}}));
  Check(Ally(a, 0) == 512, "1a: the ally who left 450 is not handed to the man who sits there now (512)");
  Check(Ally(a, 1) == 440 && Ally(a, 2) == 200 && Ally(a, 3) == 512 && Rival(a, 0) == 452 && Rival(a, 1) == 50, "1a: the others laid as their men / kept / nobody");
  Check(n.emptied == 2 && n.moved == 0, "1a: two slots emptied (the gone man, the nobody), none moved");
  Check(n.waiting.size() == 1 && n.waiting.count(0) && n.waiting.at(0) == kX, "1a: the slot naming the man who is not seated waits for him (the nobody slot does not)");
  // (finding 1b) resident M left 440 at a load and N arrived there: M's slot is not N's
  std::vector<uint8_t> b = exported;
  sk::LayRefs(b.data(), &refs, r, sk::SeatsOf({{440, kN}, {450, kX}, {452, kH}}));
  Check(Ally(b, 1) == 512 && Ally(b, 0) == 450, "1b: a resident seat handed over at a load: the old man's slot is emptied, the guest who stays is kept");
  // the man moved: the slot follows him
  std::vector<uint8_t> c = exported;
  n = sk::LayRefs(c.data(), &refs, r, sk::SeatsOf({{440, kM}, {451, kX}, {452, kH}}));
  Check(Ally(c, 0) == 451 && n.moved == 1, "a man who moved to another seat is named at his new seat");
  Check(c[59] == 0x11 && c[80] == 0x22, "LayRefs writes only the ten slots");
  // a version-1 state file (no REFS): every slot naming a frame seat is emptied, the rest kept
  std::vector<uint8_t> d = exported;
  n = sk::LayRefs(d.data(), nullptr, r, sk::SeatsOf({{440, kM}, {450, kX}, {452, kH}}));
  Check(Ally(d, 0) == 512 && Ally(d, 1) == 512 && Ally(d, 3) == 512 && Rival(d, 0) == 512, "v1: every slot naming a frame seat is emptied");
  Check(Ally(d, 2) == 200 && Rival(d, 1) == 50 && Rival(d, 2) == 512, "v1: the game's own roster and a created superstar are kept");
  Check(n.emptied == 4, "v1: four slots emptied");
  Check(sk::SeatsOf({{440, kM}, {441, "bad"}}).size() == 1, "SeatsOf leaves out a key that is not 8 upper-case hex digits");
}

static void TestRefsCodec() {
  const st::Roster r = MakeRoster();
  const std::vector<uint8_t> row = Row({450, 440, 200, 451}, {452, 50});
  const sk::Refs refs = sk::PackRefs(row.data(), r, {{440, kM}, {450, kX}, {452, kH}});
  const std::string b = sk::EncodeRefs(refs);
  Check(b.size() == sk::kRefsBytes && sk::kRefsBytes == 90, "REFS is 90 bytes");
  Check(uint8_t(b[0]) == 1 && b.compare(1, 8, kX) == 0 && uint8_t(b[9 * 3]) == 2 && b.compare(9 * 3 + 1, 8, std::string(8, '\0')) == 0, "REFS framing: kind, then the key or 8 zero bytes");
  sk::Refs back;
  std::string err;
  Check(sk::DecodeRefs(reinterpret_cast<const uint8_t*>(b.data()), b.size(), back, err) && back == refs, "REFS round trip");
  std::string bad = b;
  bad[9 * 2] = 3;  // slot 2 (kept: 8 zero bytes) with kind 3
  Check(!sk::DecodeRefs(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), back, err), "a REFS slot of an unknown kind is refused");
  bad = b;
  bad[1] = 'z';
  Check(!sk::DecodeRefs(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), back, err), "a REFS man without a key is refused");
  bad = b;
  bad[9 * 3 + 1] = 'A';
  Check(!sk::DecodeRefs(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), back, err), "a REFS nobody slot carrying a key is refused");
  Check(!sk::DecodeRefs(reinterpret_cast<const uint8_t*>(b.data()), b.size() - 1, back, err), "a REFS block of the wrong size is refused");
}

static std::vector<uint8_t> Caw(bool used, uint32_t attire, uint32_t based, uint32_t stamp = 0x01572061u) {
  std::vector<uint8_t> c(sr::kCawStride);
  for (size_t i = 0; i < c.size(); ++i) c[i] = uint8_t(i * 7 + 3);
  c[sk::kCawUsed] = used ? 0x54 : 0;
  st::PutBe32(c.data() + sk::kCawStamp, stamp);
  st::PutBe32(c.data() + sk::kAttireWord, attire);
  st::PutBe32(c.data() + sk::kBasedOn, based);
  return c;
}

// (S112 STATEKEYS2 review) an attire based on his seat MOVES with him: the whole record in his file, the slot left as the game's own empty slot (Create
// a Superstar's NEW search sub_83395EC8 takes the first slot whose used byte +204 is 0, and its SAVE overwrites that slot and its package: a record only
// hidden there would be lost), written back only into its own slot, only while that slot is free
static std::vector<uint8_t> Bytes(const sk::CawMove& m) { return std::vector<uint8_t>(m.rec.begin(), m.rec.end()); }
static bool NewSearchTakes(const std::vector<uint8_t>& slot) { return slot[sk::kCawUsed] == 0; }  // sub_83395EC8 +40 .. +5C: sub_827DA860 answers 0
static void TestAttires() {
  const st::Roster r = MakeRoster();
  std::vector<uint8_t> c = Caw(true, 1, 450);
  st::PutBe16(c.data() + sr::kAllyOff, 441);      // the attire's own ally slot names a frame seat
  st::PutBe16(c.data() + sr::kAllyOff + 2, 200);  // and one the game's own roster
  Check(sk::AttireOf(c.data(), 450) && !sk::AttireOf(c.data(), 451), "a used attire based on 450 is his");
  sk::CawMove m;
  Check(sk::MoveOf(c.data(), 450, 3, m) && m.slot == 3 && Bytes(m) == c && m.Stamp() == 0x01572061u, "his file keeps the slot and the whole record");
  const std::vector<uint8_t> before = c;
  st::PutBe16(c.data() + sr::kAllyOff + 4, 512);  // another leaver's purge between his export and his own purge
  Check(sk::Vacate(c.data(), m), "his record leaves its slot");
  Check(c == std::vector<uint8_t>(sr::kCawStride, 0), "the slot is the game's own empty slot: 2924 zero bytes, nothing of his left in it");
  Check(NewSearchTakes(c) && Bytes(m) == before, "the game's NEW search may take the slot: his record is whole in his file");
  // back: a free slot takes the whole record, based on the seat he is laid at
  Check(sk::Restore(c.data(), m, 451, r) == sk::Back::kWritten, "a free slot takes his record back");
  Check(c[sk::kCawUsed] == 0x54 && st::Be32(c.data() + sk::kBasedOn) == 451 && st::Be32(c.data() + sk::kCawStamp) == m.Stamp(), "back: used, based on his new seat, its stamp");
  Check(Ally(c, 0) == 512 && Ally(c, 1) == 200, "its ally slot naming a frame seat is emptied; the game's own roster is kept");
  Check(sk::SameCaw(c.data(), before.data()), "every other byte is the record he left");
  // a slot the game took meanwhile (a new created superstar) keeps its new owner; nothing of anyone else's is ever emptied
  const std::vector<uint8_t> n0 = Caw(true, 0, 512, 0x0BADF00Du);
  std::vector<uint8_t> n = n0;
  Check(sk::Restore(n.data(), m, 451, r) == sk::Back::kTaken && n == n0, "a slot the game took meanwhile keeps its new owner (his record waits)");
  Check(!sk::Vacate(n.data(), m) && n == n0, "a slot holding another record is never emptied");
  std::vector<uint8_t> e = before;
  st::PutBe32(e.data() + sk::kCawStamp, 0x0BADF00Du);
  Check(!sk::Vacate(e.data(), m) && e[sk::kCawUsed] != 0, "the same slot with another stamp (edited, re-saved) is not his record: never emptied");
  std::vector<uint8_t> z(sr::kCawStride, 0);
  Check(!sk::Vacate(z.data(), m), "an empty slot is not emptied again");
  // a slot still holding his record (a load that kept it): based on the seat he is laid at, nothing else written
  std::vector<uint8_t> k = before;
  Check(sk::Restore(k.data(), m, 452, r) == sk::Back::kThere && st::Be32(k.data() + sk::kBasedOn) == 452 && Ally(k, 0) == 441,
        "a slot still holding his record: based on him, its other bytes left");
  sk::CawMove fm;
  std::vector<uint8_t> f = Caw(true, 0, 450);
  Check(!sk::MoveOf(f.data(), 450, 4, fm), "a created superstar that is not an attire (+2056 = 0) does not move");
  std::vector<uint8_t> g = Caw(false, 1, 450);
  Check(!sk::MoveOf(g.data(), 450, 5, fm), "an unused slot is not his");
  // the export's carry: nothing of his file is dropped but what the game's memory holds again
  sk::CawMove other = m;
  other.slot = 7;
  st::PutBe32(other.rec.data() + sk::kCawStamp, 0x22222222u);
  const std::vector<sk::CawMove> kept = sk::CarryCaws({m}, {m, other}, [](const sk::CawMove&) { return false; });
  Check(kept.size() == 2 && kept[0] == m && kept[1] == other, "his previous file's attire that is not back is carried; one listed now is not listed twice");
  const std::vector<sk::CawMove> backs = sk::CarryCaws({}, {m, other}, [](const sk::CawMove& x) { return x.slot == 7; });
  Check(backs.size() == 1 && backs[0] == m, "an attire the game's memory holds again leaves his file");
  sk::CawMove same = m;
  st::PutBe32(same.rec.data() + sk::kCawStamp, 0x33333333u);
  Check(sk::CarryCaws({same}, {m}, [](const sk::CawMove&) { return false; }).size() == 2, "one waiting for a slot that holds another attire of his now is kept beside it");
  // the CAWS block
  const std::vector<sk::CawMove> moves = {m, other};
  const std::string cb = sk::EncodeCaws(moves);
  std::vector<sk::CawMove> cback;
  std::string cerr;
  const auto P = [](const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); };
  Check(cb.size() == 2 * sk::kCawEntry && sk::kCawEntry == 2925 && uint8_t(cb[0]) == 3 && uint8_t(cb[sk::kCawEntry]) == 7 &&
            cb.compare(1, sr::kCawStride, std::string(m.rec.begin(), m.rec.end())) == 0,
        "CAWS framing: the slot, then the 2924 record bytes");
  Check(sk::DecodeCaws(P(cb), cb.size(), cback, cerr) && cback == moves, "CAWS round trip");
  Check(!sk::DecodeCaws(P(cb), cb.size() - 1, cback, cerr), "a CAWS block that is not whole entries is refused");
  std::string cbad = cb;
  cbad[sk::kCawEntry] = 100;
  Check(!sk::DecodeCaws(P(cbad), cbad.size(), cback, cerr), "a CAWS slot outside 0..99 is refused");
  cbad = cb.substr(0, sk::kCawEntry) + cb.substr(0, sk::kCawEntry);
  Check(!sk::DecodeCaws(P(cbad), cbad.size(), cback, cerr), "a CAWS slot twice with one stamp is refused");
  const std::string two = sk::EncodeCaws({m, same});
  Check(sk::DecodeCaws(P(two), two.size(), cback, cerr) && cback.size() == 2, "a CAWS slot twice with two stamps reads (his now, one waiting)");
  cbad = cb;
  cbad[1 + sk::kCawUsed] = 0;
  Check(!sk::DecodeCaws(P(cbad), cbad.size(), cback, cerr), "a CAWS record that is not used is refused");
  cbad = cb;
  for (size_t i = 0; i < 4; ++i) cbad[1 + sk::kAttireWord + i] = 0;
  Check(!sk::DecodeCaws(P(cbad), cbad.size(), cback, cerr), "a CAWS record that is not an attire is refused");
  std::vector<sk::CawMove> many(sk::kMaxCaws + 1, m);
  for (size_t i = 0; i < many.size(); ++i) many[i].slot = uint8_t(i % sr::kCawCount), st::PutBe32(many[i].rec.data() + sk::kCawStamp, uint32_t(i));
  const std::string cmany = sk::EncodeCaws(many);
  Check(!sk::DecodeCaws(P(cmany), cmany.size(), cback, cerr) && !sk::CheckCaws(many, cerr), "more than kMaxCaws CAWS entries are refused (read and write)");
  many.pop_back();
  Check(sk::CheckCaws(many, cerr), "kMaxCaws entries are written");
  Check(sk::DecodeCaws(nullptr, 0, cback, cerr) && cback.empty(), "an empty CAWS block reads as no moves");
}

// (S112 STATEKEYS3) the profile's package files (slot -> the stamp at package +12) and the sweep sub_8290C220 after the job sub_82903688: a USED slot is
// cleared when it has no package file (state 0) or its package carries another stamp than record +2040 (state 3); an unused slot is left
static std::vector<int> Sweep(std::vector<std::vector<uint8_t>>& slots, const std::map<int, uint32_t>& pkg) {
  std::vector<int> cleared;
  for (size_t i = 0; i < slots.size(); ++i) {
    std::vector<uint8_t>& r = slots[i];
    if (r[sk::kCawUsed] == 0) continue;
    const auto p = pkg.find(int(i));
    if (p != pkg.end() && p->second == st::Be32(r.data() + sk::kCawStamp)) continue;
    std::fill(r.begin(), r.end(), uint8_t(0));
    cleared.push_back(int(i));
  }
  return cleared;
}

// (S112 STATEKEYS3) his slot was taken (the NEW search takes the lowest free slot): his attire goes into the lowest free slot, the sweep keeps it there
static void TestRelocate() {
  const st::Roster r = MakeRoster();
  const std::vector<uint8_t> mine = Caw(true, 1, 450);
  sk::CawMove m;
  Check(sk::MoveOf(mine.data(), 450, 3, m), "his attire in slot 3");
  std::vector<std::vector<uint8_t>> slots(sr::kCawCount, std::vector<uint8_t>(sr::kCawStride, 0));
  std::map<int, uint32_t> pkg;
  for (int i = 0; i <= 3; ++i) slots[size_t(i)] = Caw(true, 0, 512, 0x1000u + uint32_t(i)), pkg[i] = 0x1000u + uint32_t(i);  // 3: the NEW search took his slot
  slots[4][100] = 1;   // 4: +204 = 0, but not the game's empty slot
  pkg[5] = 0x5555u;    // 5: empty, but a package file waits there (another emptied attire's)
  const auto rec_at = [&](int i) -> const uint8_t* { return i >= 0 && i < int(slots.size()) ? slots[size_t(i)].data() : nullptr; };
  const auto file_free = [&](int i) { return pkg.count(i) == 0; };
  const sk::Place p = sk::WhereBack(m, rec_at, file_free, {});
  Check(p.how == sk::Back::kMoved && p.slot == 6, "his slot taken: the lowest free slot that is empty and has no package file (not 4, not 5)");
  pkg[p.slot] = m.Stamp();  // the hand-over copies the package under that slot's own file name first, then writes the record
  Check(sk::Restore(slots[6].data(), m, 451, r) == sk::Back::kWritten && st::Be32(slots[6].data() + sk::kBasedOn) == 451, "the free slot takes his record, based on his new seat");
  const std::vector<std::vector<uint8_t>> before = slots;
  Check(Sweep(slots, pkg).empty() && slots == before, "the sweep keeps the moved attire (its slot's package carries its stamp) and every other superstar");
  Check(sk::SameCaw(slots[6].data(), mine.data()), "the moved record is the record he left");
  const sk::Place again = sk::WhereBack(m, rec_at, file_free, {});
  Check(again.how == sk::Back::kThere && again.slot == 6, "the next lay finds it where it went: no second copy");
  std::map<int, uint32_t> old_name = pkg;
  old_name.erase(6);
  std::vector<std::vector<uint8_t>> w = slots;
  Check(Sweep(w, old_name) == std::vector<int>{6}, "(the model) a moved record whose package is not under its slot's name is cleared by the sweep");
  // its own slot free again: it goes home
  std::vector<std::vector<uint8_t>> s2(sr::kCawCount, std::vector<uint8_t>(sr::kCawStride, 0));
  const auto rec2 = [&](int i) -> const uint8_t* { return s2[size_t(i)].data(); };
  const sk::Place home = sk::WhereBack(m, rec2, file_free, {});
  Check(home.how == sk::Back::kWritten && home.slot == 3, "its own slot free: it goes back there");
  // two attires of one lay never take one slot; none free: it waits
  std::vector<std::vector<uint8_t>> s3(sr::kCawCount, Caw(true, 0, 512, 0x0BADF00Du));
  s3[5].assign(sr::kCawStride, 0), s3[8].assign(sr::kCawStride, 0);
  const auto rec3 = [&](int i) -> const uint8_t* { return s3[size_t(i)].data(); };
  const auto none = [](int) { return true; };
  Check(sk::WhereBack(m, rec3, none, {}).slot == 5, "the lowest free slot");
  Check(sk::WhereBack(m, rec3, none, {5}).slot == 8, "a slot another attire of his took in this lay is not taken twice");
  s3[8] = Caw(true, 0, 512, 0x0BADF00Du);
  const sk::Place full = sk::WhereBack(m, rec3, none, {5});
  Check(full.how == sk::Back::kWait && full.slot == -1, "no free slot: it waits in his file");
}

// (S112 STATEKEYS3) once back, an attire belongs to its slot: his file drops it when the slot shows the player's hand, so a delete or an edit after its
// return is final; an empty slot whose package file is still there (not the player's doing) keeps it in his file
static void TestReturned() {
  const st::Roster r = MakeRoster();
  const std::vector<uint8_t> mine = Caw(true, 1, 450);
  sk::CawMove m;
  sk::MoveOf(mine.data(), 450, 3, m);
  std::vector<std::vector<uint8_t>> slots(sr::kCawCount, std::vector<uint8_t>(sr::kCawStride, 0));
  std::map<int, uint32_t> pkg;
  sk::Restore(slots[5].data(), m, 451, r);  // it came back into slot 5 (its own was taken); his file still holds it
  pkg[5] = m.Stamp();
  const std::map<std::pair<int, uint32_t>, int> back = {{{3, m.Stamp()}, 5}};
  // what the game side asks (slot_handover.h NeedsNoKeep): a slot holds it, or it came back and its slot shows the player's hand
  const auto gone = [&](const sk::CawMove& x) {
    for (const auto& s : slots)
      if (s[sk::kCawUsed] != 0 && sk::SameCaw(s.data(), x.rec.data())) return true;
    const auto it = back.find({int(x.slot), x.Stamp()});
    return it != back.end() && sk::ReturnedGone(slots[size_t(it->second)].data(), pkg.count(it->second) != 0);
  };
  Check(sk::CarryCaws({}, {m}, gone).empty(), "back and in its slot: his file drops it (the slot is the truth)");
  // (S112 STATEKEYS3 review) a record in the landing slot with no package file is the sweep's next victim (state 0 + used), not the player's hand
  Check(sk::ReturnedGone(slots[5].data(), true) && !sk::ReturnedGone(slots[5].data(), false),
        "back in its slot: the slot is the truth only while its package file is there (without it the sweep clears the record: it keeps waiting)");
  slots[5].assign(sr::kCawStride, 0);
  pkg.erase(5);
  Check(sk::CarryCaws({}, {m}, gone).empty(), "deleted after its return (record and package file gone): not carried, so it never comes back");
  pkg[5] = m.Stamp();
  Check(sk::CarryCaws({}, {m}, gone).size() == 1, "an empty slot whose package file is still there (the sweep, not the player): it keeps waiting in his file");
  std::vector<uint8_t> edited = mine;
  edited[1000] ^= 0x5A;
  st::PutBe32(edited.data() + sk::kBasedOn, 451);
  slots[5] = edited;
  sk::CawMove now;
  Check(sk::MoveOf(edited.data(), 451, 5, now), "the edited one is his attire now");
  const std::vector<sk::CawMove> out = sk::CarryCaws({now}, {m}, gone);
  Check(out.size() == 1 && out[0] == now, "edited after its return: only the edited one, no pre-edit copy waiting beside it");
  slots[5].assign(sr::kCawStride, 0);
  sk::CawMove waiting = m;
  waiting.slot = 7;
  st::PutBe32(waiting.rec.data() + sk::kCawStamp, 0x07070707u);
  Check(sk::CarryCaws({}, {waiting}, gone).size() == 1, "an attire that never came back keeps waiting");
  Check(!sk::ReturnedGone(nullptr, false), "a landing slot that is not readable keeps it");
}

// (S112 STATEKEYS3) the slot the hand-over empties: its two matches / wins words 0, as the game's delete sub_827DA978 leaves them
static void TestStats() {
  Check(sk::StatsAddr(0) == 0x839236D4u + 620u && sk::StatsAddr(3) == 0x83923940u + 24u, "id i's two words: 0x839236D4 + 4 (2 i + k + 155) = 0x83923940 + 8 i");
  uint8_t w[8] = {};
  st::PutBe32(w, 12), st::PutBe32(w + 4, 7);
  Check(sk::ZeroStats(w) == 2 && st::Be32(w) == 0 && st::Be32(w + 4) == 0, "both counts 0");
  st::PutBe32(w, 0xFFFFFFFFu), st::PutBe32(w + 4, 9);
  Check(sk::ZeroStats(w) == 1 && st::Be32(w) == 0xFFFFFFFFu && st::Be32(w + 4) == 0, "a word holding -1 is left (sub_827D7FF8 +6C)");
}

// a version-2 file: STATEKEYS parked the attire at 512 and remembered it by a print of its record; it is still laid back
static void TestParkedV2() {
  std::vector<uint8_t> c = Caw(true, 1, 512);
  const uint64_t print = sk::CawPrint(c.data());
  std::vector<uint8_t> p = c;
  st::PutBe32(p.data() + sk::kBasedOn, 450);
  Check(sk::CawPrint(p.data()) == print, "the parked word is not in the print");
  st::PutBe16(c.data() + sr::kAllyOff, 512);
  Check(sk::CawPrint(c.data()) == print, "another seat's purge of its ally slots does not change the print");
  Check(sk::Relink(c.data(), sk::BaseLink{3, print}, 451) && st::Be32(c.data() + sk::kBasedOn) == 451, "relinked to his new seat");
  Check(!sk::Relink(c.data(), sk::BaseLink{3, print}, 452), "an attire not parked (based on someone) is left as it is");
  std::vector<uint8_t> k = Caw(true, 1, 451);
  Check(sk::Relink(k.data(), sk::BaseLink{4, sk::CawPrint(k.data())}, 451) && st::Be32(k.data() + sk::kBasedOn) == 451,
        "an attire still based on the seat he is laid at counts as his (not 'left parked')");
  std::vector<uint8_t> e = Caw(true, 1, 512);
  e[1000] ^= 0xFF;
  Check(!sk::Relink(e.data(), sk::BaseLink{3, print}, 451) && st::Be32(e.data() + sk::kBasedOn) == 512, "an attire changed since he left stays parked");
  std::vector<uint8_t> h = Caw(false, 1, 512);
  Check(!sk::Relink(h.data(), sk::BaseLink{3, sk::CawPrint(h.data())}, 451), "an unused slot is not relinked");
  // the BASE block
  const std::vector<sk::BaseLink> links = {{3, 0x0102030405060708ull}, {99, print}};
  const std::string b = sk::EncodeBase(links);
  std::vector<sk::BaseLink> back;
  std::string err;
  Check(b.size() == 18 && uint8_t(b[0]) == 3 && uint8_t(b[1]) == 1 && uint8_t(b[8]) == 8, "BASE framing: slot, then the print big-endian");
  Check(sk::DecodeBase(reinterpret_cast<const uint8_t*>(b.data()), b.size(), back, err) && back == links, "BASE round trip");
  Check(!sk::DecodeBase(reinterpret_cast<const uint8_t*>(b.data()), b.size() - 1, back, err), "a BASE block that is not whole entries is refused");
  std::string bad = b;
  bad[9] = 100;
  Check(!sk::DecodeBase(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), back, err), "a BASE slot outside 0..99 is refused");
  bad = b;
  bad[9] = 3;
  Check(!sk::DecodeBase(reinterpret_cast<const uint8_t*>(bad.data()), bad.size(), back, err), "a BASE slot twice is refused");
  const std::string many(9 * 101, '\0');
  Check(!sk::DecodeBase(reinterpret_cast<const uint8_t*>(many.data()), many.size(), back, err), "more than 100 BASE entries are refused");
  Check(sk::DecodeBase(nullptr, 0, back, err) && back.empty(), "an empty BASE block reads as no links");
}

static std::vector<std::string> Words(const char* s) {
  std::vector<std::string> w;
  std::string cur;
  for (const char* p = s; *p; ++p) {
    if (*p != ' ') {
      cur += *p;
    } else if (!cur.empty()) {
      w.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) w.push_back(cur);
  return w;
}

// (S112 STATEKEYS2) the away table: a slot naming a man who is not seated keeps his key, and names him again when he is seated
static void TestAway() {
  const st::Roster r = MakeRoster();
  const std::map<int, std::string> stay = {{440, kM}, {441, "FFFF0441"}};
  Check(sk::HolderOf(440, r, stay) == kM && sk::HolderOf(200, r, stay) == "#200" && sk::HolderOf(50, r, stay) == "#50" && sk::HolderOf(450, r, stay).empty(),
        "the holder: the staying man's key, #id off the frame (the game's own roster, a created superstar), nobody for a frame seat no one stays in");
  // resident M (440) names guest X (450) as an ally and a rival; X leaves: M's slots are emptied and wait for X
  std::vector<uint8_t> m = Row({450, 200}, {450});
  sk::Away away;
  Check(sk::ForgetSeat(m.data(), 450, kM, kX, away) == 2 && Ally(m, 0) == 512 && Rival(m, 0) == 512 && Ally(m, 1) == 200, "the slots naming the left seat are emptied, the rest kept");
  Check(away.size() == 1 && away[kM].size() == 2 && away[kM][0] == kX && away[kM][5] == kX, "each emptied slot waits for the man who left, under its holder");
  std::vector<uint8_t> z = Row({450}, {});
  Check(sk::ForgetSeat(z.data(), 450, "", kX, away) == 1 && Ally(z, 0) == 512 && away.size() == 1, "a record nobody holds: its slot is only emptied");
  // X is not seated: the slots wait; X seated again at 451 (another flip): M's slots name him there
  std::vector<uint8_t> live = m;
  auto rec_of = [&](int id) -> uint8_t* { return id == 440 ? live.data() : nullptr; };
  sk::AwayLaid n = sk::LayAway(away, sk::SeatsOf({{440, kM}}), rec_of);
  Check(n.laid == 0 && away.size() == 1 && Ally(live, 0) == 512, "while X is not seated the slots wait");
  n = sk::LayAway(away, sk::SeatsOf({{440, kM}, {451, kX}}), rec_of);
  Check(n.laid == 2 && Ally(live, 0) == 451 && Rival(live, 0) == 451 && away.empty(), "X seated at 451: both slots name him there, the entries are gone");
  Check(live[59] == 0x11 && live[80] == 0x22, "LayAway writes only the slots");
  // the player filled the slot while X was away: his choice stands
  sk::Away a2 = {{kM, {{0, kX}}}};
  std::vector<uint8_t> f = Row({441}, {});
  n = sk::LayAway(a2, sk::SeatsOf({{440, kM}, {451, kX}}), [&](int id) -> uint8_t* { return id == 440 ? f.data() : nullptr; });
  Check(n.laid == 0 && n.dropped == 1 && Ally(f, 0) == 441 && a2.empty(), "a slot filled since is left as the player set it; the entry is dropped");
  // a holder who is not seated keeps his entries; an #id holder is laid by its id
  sk::Away a3 = {{kH, {{1, kX}}}, {"#200", {{2, kX}}}};
  std::vector<uint8_t> g = Row({}, {});
  n = sk::LayAway(a3, sk::SeatsOf({{451, kX}}), [&](int id) -> uint8_t* { return id == 200 ? g.data() : nullptr; });
  Check(n.laid == 1 && Ally(g, 2) == 451 && a3.size() == 1 && a3.count(kH), "an id holder is laid by its id; a holder who is not seated keeps his entries");
  // two guests who leave in different flips keep each other: H's export takes his waiting slot into his file as the man
  std::vector<uint8_t> hrow = Row({200}, {});
  sk::Refs refs = sk::PackRefs(hrow.data(), r, {{451, kH}});
  Check(sk::MergeAway(refs, hrow.data(), {{1, kX}, {0, kN}, {3, "bad"}}) == 1, "one slot merged");
  Check(refs[1].kind == sk::RefKind::kMan && refs[1].key == kX && refs[0].kind == sk::RefKind::kKeep && refs[3].kind == sk::RefKind::kKeep,
        "an empty slot that waits names its man in his file; a filled slot and a bad key are left");
  // ... and his lay while X is still away keeps it waiting (not lost as a plain 512)
  std::vector<uint8_t> laid = hrow;
  const sk::Laid l = sk::LayRefs(laid.data(), &refs, r, sk::SeatsOf({{452, kH}}));
  Check(Ally(laid, 1) == 512 && l.waiting.size() == 1 && l.waiting.count(1) && l.waiting.at(1) == kX, "laid while X is away: the slot waits for X again");
  // the side record's lines
  const sk::Away t = {{kM, {{0, kX}, {5, kX}}}, {"#50", {{9, kH}}}};
  Check(sk::AwayLines(t) == "away #50 9 " + kH + "\naway " + kM + " 0 " + kX + "\naway " + kM + " 5 " + kX + "\n", "away lines: holder, slot, key, in order");
  sk::Away back;
  std::string err;
  bool ok = true;
  for (const char* w : {"#50 9 CCCC0452", "AAAA0440 0 BBBB0450", "AAAA0440 5 BBBB0450"}) ok = sk::ParseAwayLine(Words(w), back, err) && ok;
  Check(ok && back == t && sk::CheckAway(back), "away lines read back");
  for (const char* bad : {"#500 0 BBBB0450", "#050 0 BBBB0450", "#-1 0 BBBB0450", "AAAA0440 10 BBBB0450", "AAAA0440 0 bbbb0450", "AAAA0440 0", "nokey 0 BBBB0450",
                          "# 0 BBBB0450"}) {
    sk::Away x;
    Check(!sk::ParseAwayLine(Words(bad), x, err), (std::string("a bad away line is refused: ") + bad).c_str());
  }
  sk::Away dup;
  sk::ParseAwayLine(Words("AAAA0440 0 BBBB0450"), dup, err);
  Check(!sk::ParseAwayLine(Words("AAAA0440 0 DDDD0450"), dup, err) && dup[kM][0] == kX, "a holder's slot twice is refused (the first stands)");
  Check(!sk::CheckAway({{kM, {}}}) && !sk::CheckAway({{kM, {{10, kX}}}}) && !sk::CheckAway({{"#0500", {{0, kX}}}}), "the write side refuses what the reader would");
  Check(sk::HolderId("#200", {}) == 200 && sk::HolderId(kM, sk::SeatsOf({{440, kM}})) == 440 && sk::HolderId(kH, {}) == -1,
        "HolderId: an id holder's id, a man's seat, -1 when he is not seated");
}

int main() {
  TestPack();
  TestLay();
  TestRefsCodec();
  TestAttires();
  TestRelocate();
  TestReturned();
  TestStats();
  TestParkedV2();
  TestAway();
  std::printf("state_keys_unit: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
