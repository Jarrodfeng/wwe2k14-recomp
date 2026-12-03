// S112 GUESTKEEP (docs\research\s112\GUESTKEEP.md): host unit of the two rules of "a page superstar the save designated stays in his seat":
//   1. RESTORE AT LOAD   src\slot_handover_core.h MakePlan: a seat the loaded image records as a guest's (`guest`) is restored, not left (no purge);
//   2. HOLD IMPORTANT    src\guest_keep_core.h Why / Kept (the save's places that name a seat) and src\seat_bind_core.h Catalog::kept (the pager never unbinds a
//                        kept guest; the pages are cut from the rest of the library).
// No game files: every block is a made-up pattern. Writes nothing.
//   guest_keep_unit.exe        every check must PASS (exit 0). Built and run (with its planted twins) by tools\seats\guest_keep_selftest.py.
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "guest_keep_core.h"
#include "seat_bind_core.h"
#include "slot_handover_core.h"

namespace gk = wwe2k14::guest_keep;
namespace sb = wwe2k14::seat_bind;
namespace sh = wwe2k14::slot_handover;
namespace st = wwe2k14::seats;

static int g_checks = 0, g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
  ++g_checks;
  if (!ok) {
    ++g_fail;
    std::printf("FAIL  %s %s\n", what.c_str(), detail.c_str());
  }
}
static void P16(std::vector<uint8_t>& v, size_t at, uint32_t x) { v[at] = uint8_t(x >> 8), v[at + 1] = uint8_t(x); }
static void P32(std::vector<uint8_t>& v, size_t at, uint32_t x) { v[at] = uint8_t(x >> 24), v[at + 1] = uint8_t(x >> 16), v[at + 2] = uint8_t(x >> 8), v[at + 3] = uint8_t(x); }

// Blocks as a save that never booked anybody holds them: titles / teams zero, every id word 512 where the game's init writes 512.
static gk::Blocks Blank() {
  gk::Blocks b;
  b.titles.assign(gk::kTitlesBytes, 0);
  for (uint32_t t = 0; t < gk::kTitleCount; ++t)
    for (uint32_t k = 0; k < 2; ++k) P32(b.titles, gk::kTitleStride * t + 156 + 4 * k, 512), P32(b.titles, gk::kTitleStride * t + 164 + 4 * k, 512);
  b.teams.assign(gk::kTeamsBytes, 0);
  b.rivals.assign(gk::kRivalsBytes, 0);
  for (uint32_t e = 0; e < gk::kRivalCount; ++e)
    for (uint32_t j = 0; j < 4; ++j) P16(b.rivals, 12 * e + 2 * j, 512);
  b.stories.assign(gk::kStoriesBytes, 0);
  b.plans.assign(gk::kPlansBytes, 0);
  for (size_t c = 0; c < gk::kPlansBytes / 32; ++c)
    for (uint32_t j = 0; j < 4; ++j) P16(b.plans, 32 * c + 2 * j, 512);
  b.card.assign(gk::kCardBytes, 0);
  return b;
}

// ================================================================ rule 2a: the places that name a seat
static void TestWhy() {
  const gk::Blocks none;
  Check(gk::Why(none, 450).empty(), "why: no block readable: nobody is important");
  const gk::Blocks blank = Blank();
  bool any = false;
  for (int s = 100; s < 500; ++s) any = any || !gk::Why(blank, s).empty();
  Check(!any, "why: a save that names nobody: nobody is important");
  // titles: the holders (+156 + 4k) and the Universe set (+164 + 4k) of 86 records of 676 bytes
  {
    gk::Blocks b = Blank();
    P32(b.titles, 676 * 5 + 156 + 4, 450);
    Check(gk::Why(b, 450).find("title 5") != std::string::npos && gk::Why(b, 451).empty(), "why: the second holder of title 5 is seat 450", gk::Why(b, 450));
    gk::Blocks u = Blank();
    P32(u.titles, 676 * 85 + 164, 451);
    Check(gk::Why(u, 451).find("title 85") != std::string::npos, "why: the Universe holder set of the last title (85) names seat 451", gk::Why(u, 451));
    gk::Blocks f = Blank();
    P32(f.titles, 676 * 7 + 156, 453);
    Check(gk::Why(f, 453).find("title 7") != std::string::npos, "why: the first holder (+156) of title 7 is seat 453", gk::Why(f, 453));
    gk::Blocks o = Blank();
    P32(o.titles, 676 * 5 + 152, 450);  // the words just before (+152) and just after (+172) the two holder sets are no holders
    P32(o.titles, 676 * 5 + 172, 450);
    Check(gk::Why(o, 450).empty(), "why: a word beside the holder sets is not a holder", gk::Why(o, 450));
  }
  // teams: 2 sets x 70 records of 304 bytes, members u16 at +0 + 2j for j < the count byte +15
  {
    gk::Blocks b = Blank();
    const size_t rec = 304 * (70 * 1 + 3);  // set 1, team 3
    b.teams[rec + 15] = 2;
    P16(b.teams, rec + 0, 300), P16(b.teams, rec + 2, 450);
    Check(gk::Why(b, 450).find("team 3 of set 1") != std::string::npos, "why: the second member of team 3 of the second set is seat 450", gk::Why(b, 450));
    gk::Blocks c = Blank();
    c.teams[rec + 15] = 1;
    P16(c.teams, rec + 0, 300), P16(c.teams, rec + 2, 450);
    Check(gk::Why(c, 450).empty(), "why: a halfword past the team's count is no member", gk::Why(c, 450));
    gk::Blocks d = Blank();
    d.teams[304 * 69 + 15] = 7;
    P16(d.teams, 304 * 69 + 12, 452);  // set 0, team 69, member 6
    Check(gk::Why(d, 452).find("team 69 of set 0") != std::string::npos, "why: the seventh member of the last team of the first set", gk::Why(d, 452));
  }
  // rivalries: 240 x 12 bytes, in use when byte +8 != 0, ids u16 at +0..+6
  {
    gk::Blocks b = Blank();
    b.rivals[12 * 7 + 8] = 1;
    P16(b.rivals, 12 * 7 + 6, 450);
    Check(gk::Why(b, 450).find("rivalry 7") != std::string::npos, "why: the fourth id of rivalry 7 (in use) is seat 450", gk::Why(b, 450));
    gk::Blocks c = Blank();
    P16(c.rivals, 12 * 7 + 6, 450);
    Check(gk::Why(c, 450).empty(), "why: a rivalry entry not in use (+8 == 0) names nobody", gk::Why(c, 450));
  }
  // stories: 32 x 32 bytes, in use when u16 +0 != 0, participants at +8 + 4j (j < 6)
  {
    gk::Blocks b = Blank();
    P16(b.stories, 32 * 4, 12);
    P16(b.stories, 32 * 4 + 8 + 4 * 5, 450);
    Check(gk::Why(b, 450).find("story slot 4") != std::string::npos, "why: the sixth participant of story slot 4 is seat 450", gk::Why(b, 450));
    gk::Blocks c = Blank();
    P16(c.stories, 32 * 4 + 8 + 4 * 5, 450);
    Check(gk::Why(c, 450).empty(), "why: an empty story slot (index 0) names nobody", gk::Why(c, 450));
    gk::Blocks d = Blank();
    P16(d.stories, 32 * 4, 12);
    P16(d.stories, 32 * 4 + 10, 450);  // the 2 bytes after a participant are not an id
    Check(gk::Why(d, 450).empty(), "why: a story's participants are 4 bytes apart (+10 is not one)", gk::Why(d, 450));
  }
  // plans: 43 headers of 32 bytes: ids at +0 + 2j, 2 of them when byte +12 is 0, 4 when 1, none else
  {
    gk::Blocks b = Blank();
    P16(b.plans, 32 * 20 + 2, 450);
    Check(gk::Why(b, 450).find("plan 20") != std::string::npos, "why: kind 0: the second id of plan 20 is seat 450", gk::Why(b, 450));
    gk::Blocks c = Blank();
    P16(c.plans, 32 * 20 + 4, 450);
    Check(gk::Why(c, 450).empty(), "why: kind 0 holds 2 ids: a third word is no id", gk::Why(c, 450));
    c.plans[32 * 20 + 12] = 1;
    Check(gk::Why(c, 450).find("plan 20") != std::string::npos, "why: kind 1 holds 4 ids: the third names seat 450", gk::Why(c, 450));
    c.plans[32 * 20 + 12] = 2;
    Check(gk::Why(c, 450).empty(), "why: another kind holds no id", gk::Why(c, 450));
  }
  // the card: 10 matches of 252 bytes; a played match (status 2) is no booking; ordinary ids at +16 + 12k (k < 6), bare ids at +16 + 2k
  {
    gk::Blocks b = Blank();
    const size_t m = 252 * 2;
    b.card[m + 0] = 1, b.card[m + 2] = 3;
    P16(b.card, m + 16 + 12 * 2, 450);
    Check(gk::Why(b, 450).find("match 2") != std::string::npos, "why: the third participant of match 2 is seat 450", gk::Why(b, 450));
    gk::Blocks played = b;
    played.card[m + 3] = 2;
    Check(gk::Why(played, 450).empty(), "why: a played match (status 2) is a result, not a booking", gk::Why(played, 450));
    gk::Blocks fewer = b;
    fewer.card[m + 2] = 2;
    Check(gk::Why(fewer, 450).empty(), "why: a slot past the match's participant count is nobody", gk::Why(fewer, 450));
    gk::Blocks rumble = Blank();
    rumble.card[m + 0] = 21, rumble.card[m + 2] = 30;
    P16(rumble.card, m + 16 + 2 * 25, 451);
    Check(gk::Why(rumble, 451).find("match 2") != std::string::npos, "why: a Royal Rumble (type 21) holds bare ids: the 26th entrant is seat 451", gk::Why(rumble, 451));
    gk::Blocks bare = Blank();
    bare.card[m + 0] = 1, bare.card[m + 2] = 10, bare.card[m + 5] = 4;
    P16(bare.card, m + 16 + 2 * 9, 452);
    Check(gk::Why(bare, 452).find("match 2") != std::string::npos, "why: the bare-id kind (flag bits 8..10 = 4) holds bare ids: the tenth is seat 452", gk::Why(bare, 452));
    bare.card[m + 5] = 5;
    Check(gk::Why(bare, 452).empty(), "why: flag bits 8..10 = 5 is an ordinary match: no bare id there", gk::Why(bare, 452));
  }
  {
    gk::Blocks lo = Blank();
    P32(lo.titles, 156, 99);  // a Created Superstar (id 99) holds title 0
    Check(gk::Why(lo, 99).empty(), "why: an id below 100 is never a seat of ours (a created superstar is never a guest)", gk::Why(lo, 99));
  }
  // Kept: only the guests a place names, with the place
  {
    gk::Blocks b = Blank();
    P32(b.titles, 676 * 9 + 156, 450);
    std::map<int, std::string> why;
    const std::map<int, std::string> k = gk::Kept(b, {{450, "0000000A"}, {451, "0000000B"}}, &why);
    Check(k.size() == 1 && k.count(450) && k.at(450) == "0000000A" && why.count(450) && !why.at(450).empty(), "kept: the champion (450) is kept, the other guest (451) pages");
  }
  // (review) a PENDING seat (its deferred Universe purge has not run): its Universe places name the man who left it, not the guest there now; a title or a team
  // (purged at once when a man leaves) still keeps him
  {
    gk::Blocks b = Blank();
    b.rivals[12 * 3 + 8] = 1;
    P16(b.rivals, 12 * 3, 450);
    b.rivals[12 * 4 + 8] = 1;
    P16(b.rivals, 12 * 4, 451);
    P32(b.titles, 676 * 2 + 156, 451);
    const std::set<int> pending = {450, 451};
    const std::map<int, std::string> k = gk::Kept(b, {{450, "0000000A"}, {451, "0000000B"}}, nullptr, &pending);
    Check(k.size() == 1 && k.count(451), "kept: a pending seat named only by a Universe rivalry (the man who left) is not kept; a pending seat holding a title is");
    const std::map<int, std::string> k2 = gk::Kept(b, {{450, "0000000A"}});
    Check(k2.count(450) == 1, "kept: the same rivalry keeps a seat that is not pending");
  }
}

// ================================================================ rule 2b: the pager with kept guests
static std::vector<sb::Entry> Lib(const std::vector<std::pair<std::string, std::string>>& v) {
  std::vector<sb::Entry> out;
  for (const auto& [k, n] : v) {
    sb::Entry e;
    e.key = k, e.name = n;
    out.push_back(e);
  }
  return out;
}
static void Apply(sb::State& s, const sb::Plan& p) {
  for (const sb::Step& x : p.steps)
    if (!x.leave.empty()) s.guests.erase(x.seat);
  for (const sb::Step& x : p.steps)
    if (!x.arrive.empty()) s.guests[x.seat] = x.arrive;
}
static std::string Steps(const sb::Plan& p) {
  std::string r;
  for (const sb::Step& s : p.steps) r += std::to_string(s.seat) + "[" + s.leave + ">" + s.arrive + "] ";
  return r;
}
static bool Touches(const sb::Plan& p, int seat, const std::string& key) {
  for (const sb::Step& s : p.steps)
    if (s.seat == seat || s.leave == key || s.arrive == key) return true;
  return false;
}

static void TestPager() {
  const std::vector<int> frame = {397, 398, 400, 401, 402};
  sb::Entry res;
  res.key = "000000R1", res.name = "Resident", res.seat = 397;
  std::vector<sb::Entry> v = {res};
  for (const auto& e : Lib({{"0000000A", "Ann"}, {"0000000B", "Bob"}, {"0000000C", "Cy"}, {"0000000D", "Di"}, {"0000000E", "Eve"}, {"0000000F", "Fay"}})) v.push_back(e);
  sb::Catalog c = sb::Catalog::Make(v, frame, {}, 0);
  Check(c.Bindable() == std::vector<int>({398, 400, 401, 402}) && c.PageCount() == 2, "pager: nobody kept: 4 seats, 6 library characters, 2 pages");
  // Bob holds a title and sits on 400: kept
  sb::State s;
  s.guests[400] = "0000000B";
  c.kept[400] = "0000000B";
  Check(c.Bindable() == std::vector<int>({398, 401, 402}), "pager: a kept guest's seat is not the pages' (Bindable without 400)");
  Check(c.Paged().size() == 5 && c.PageCount() == 2, "pager: the kept guest is on no page: 5 left over 3 seats = 2 pages");
  bool never = true;
  for (int k = 0; k < 4; ++k) {
    const sb::Plan p = c.Assign(k, s);
    never = never && !Touches(p, 400, "0000000B") && !Touches(p, 397, "000000R1");
    Apply(s, p);
  }
  Check(never, "pager: no flip unbinds, moves or re-binds the kept guest, nor touches the resident");
  Check(s.guests.count(400) && s.guests.at(400) == "0000000B", "pager: after four flips the champion still sits on 400");
  sb::State s0;
  s0.guests[400] = "0000000B";
  const sb::Plan p0 = c.Assign(0, s0);  // page 0 of the paged list {Ann, Cy, Di | Eve, Fay}
  Check(p0.steps.size() == 3 && p0.steps[0].seat == 398 && p0.steps[0].arrive == "0000000A" && p0.steps[1].seat == 401 && p0.steps[1].arrive == "0000000C" &&
            p0.steps[2].seat == 402 && p0.steps[2].arrive == "0000000D",
        "pager: page 0 binds the three paged men into the remaining seats", Steps(p0));
  const sb::PageRef bob = c.PageOf("0000000B", s0), fay = c.PageOf("0000000F", s0);
  Check(bob.seated && bob.seat == 400 && !fay.seated && fay.page == 1, "pager: the kept guest is seated (no flip for him); Fay is on page 1 of the paged list", std::to_string(fay.page));
  const std::map<int, int> rk = c.Ranks(10, 0, s0);
  Check(rk.count(400) && rk.count(397) && rk.size() == 5, "pager: the kept guest is listed and ranked with the residents and the page");
  // two kept: the pages are cut from the four left over the two seats left (2 pages; the whole library would make 3)
  {
    sb::Catalog two = c;
    two.kept = {{400, "0000000B"}, {401, "0000000C"}};
    Check(two.Bindable() == std::vector<int>({398, 402}) && two.Paged().size() == 4 && two.PageCount() == 2, "pager: two kept: 4 paged men over 2 seats = 2 pages (the pages shrink)",
          std::to_string(two.PageCount()));
  }
  // every free seat kept: no page, nobody moves, the resident stays
  {
    sb::Catalog f = c;
    sb::State full;
    full.guests = {{398, "0000000A"}, {400, "0000000B"}, {401, "0000000C"}, {402, "0000000D"}};
    f.kept = full.guests;
    const sb::Plan p = f.Assign(0, full);
    Check(f.Bindable().empty() && f.PageCount() == 0 && p.pages == 0 && p.steps.empty(), "pager: every free seat kept: the pages shrink to none, no step, no crash", Steps(p));
    Check(f.Listing(0, full).size() == 5, "pager: every free seat kept: the residents and the four kept guests are all listed");
  }
  // he stops being important: his seat is the pages' again, and the next flip that does not hold him unbinds him
  {
    sb::Catalog r = c;
    r.kept.clear();
    sb::State st2;
    st2.guests[400] = "0000000B";
    const sb::Plan p1 = r.Assign(1, st2);  // page 1 of {Ann Bob Cy Di | Eve Fay}: Bob is not on it
    bool left = false;
    for (const sb::Step& x : p1.steps) left = left || (x.seat == 400 && x.leave == "0000000B");
    Check(left, "pager: kept no more: a flip to a page without him unbinds him (he pages as any guest)", Steps(p1));
  }
}

// ================================================================ rule 1: the save's guest is restored at the load
static st::Roster RosterWith(const std::vector<std::pair<int, const char*>>& res, const std::vector<const char*>& lib, const std::vector<int>& frame,
                             const std::map<int, std::string>& held = {}) {
  st::Roster r;
  r.loaded = true;
  for (const auto& x : res) {
    st::Resident s;
    s.seat = x.first, s.key = x.second;
    r.res.push_back(s);
  }
  for (const char* k : lib) {
    st::Resident s;
    s.key = k;
    r.lib.push_back(s);
  }
  for (int f : frame) {
    st::FrameSeat fs;
    fs.seat = f;
    r.frame.seats.push_back(fs);
  }
  r.held = held;
  return r;
}
static std::string Keys(const std::vector<sh::SeatKey>& v) {
  std::string s;
  for (const auto& x : v) s += std::to_string(x.seat) + ":" + x.key + " ";
  return s;
}

static void TestRestore() {
  const char *A = "AAAA0001", *G = "GGGG0007", *H = "HHHH0008", *Z = "ZZZZ0026", *K = "KKKK0011";
  const std::vector<int> frame = {397, 398, 400, 401, 402, 403};
  sh::Entry e;
  e.stamp = 7, e.frame = "1A2B3C4D";
  e.owners = {{397, A}, {398, G}, {401, H}, {402, Z}};
  e.owner_words = {{398, "guest"}, {402, "guest"}};
  const st::Roster r = RosterWith({{397, A}}, {G, H}, frame);
  const sh::Plan p = sh::MakePlan(&e, r);
  Check(p.restores == std::vector<sh::SeatKey>{{398, G}}, "restore: the save's guest G (398, a library character on a free frame seat) is restored", Keys(p.restores));
  bool g_left = false;
  for (const auto& x : p.leaves) g_left = g_left || x.seat == 398;
  Check(!g_left && p.arrivals.empty(), "restore: G is neither left (no purge) nor an arrival", Keys(p.leaves));
  Check(p.leaves == std::vector<sh::SeatKey>{{401, H}, {402, Z}}, "restore: an owner with no `guest` word (H) and a guest whose card is gone (Z) still leave", Keys(p.leaves));
  const sh::Outcome o = sh::Settle(p, {});
  const auto next = sh::NextOwners(&e, r, p, o);
  Check(next && next->count(398) && next->at(398) == G && !next->count(401), "restore: the next save write still names G at 398; H's seat has no owner", "");
  const std::vector<int> pend = sh::NextPending(&e, o);
  Check(pend == std::vector<int>({401, 402}), "restore: the restored seat is not pending a Universe purge; the left seats are");
  // a seat a resident took: the table's LEAVE + ARRIVE, not a restore
  {
    sh::Entry e2 = e;
    e2.owners = {{397, K}};
    e2.owner_words = {{397, "guest"}};
    const sh::Plan q = sh::MakePlan(&e2, RosterWith({{397, A}}, {K}, frame));
    Check(q.restores.empty() && q.leaves == std::vector<sh::SeatKey>{{397, K}} && q.arrivals == std::vector<sh::SeatKey>{{397, A}}, "restore: a guest line on a seat a resident took now: leave K, arrive A",
          Keys(q.restores) + "/" + Keys(q.leaves));
  }
  // a seat the frame no longer lists: leave
  {
    sh::Entry e3 = e;
    e3.owners = {{450, G}};
    e3.owner_words = {{450, "guest"}};
    const sh::Plan q = sh::MakePlan(&e3, RosterWith({}, {G}, frame));
    Check(q.restores.empty() && q.leaves == std::vector<sh::SeatKey>{{450, G}}, "restore: a guest line on a seat outside the frame: leave", Keys(q.restores));
  }
  // a held seat: nothing, as before
  {
    sh::Entry e4 = e;
    e4.owners = {{400, G}};
    e4.owner_words = {{400, "guest"}};
    const sh::Plan q = sh::MakePlan(&e4, RosterWith({}, {G}, frame, {{400, std::string(G) + ": stale inst"}}));
    Check(q.restores.empty() && q.leaves.empty() && q.arrivals.empty(), "restore: a held seat is never handed over nor restored", Keys(q.restores));
  }
  // the same key on two guest lines: the first (lowest seat) is restored, the other leaves
  {
    sh::Entry e5 = e;
    e5.owners = {{398, G}, {400, G}};
    e5.owner_words = {{398, "guest"}, {400, "guest"}};
    const sh::Plan q = sh::MakePlan(&e5, RosterWith({}, {G}, frame));
    Check(q.restores == std::vector<sh::SeatKey>{{398, G}} && q.leaves == std::vector<sh::SeatKey>{{400, G}}, "restore: a key is restored once (lowest seat), the other line leaves",
          Keys(q.restores) + "/" + Keys(q.leaves));
  }
  // the word: `guest` among other words counts; another word does not
  {
    sh::Entry e6 = e;
    e6.owners = {{398, G}, {400, H}};
    e6.owner_words = {{398, "later guest"}, {400, "guests"}};
    const sh::Plan q = sh::MakePlan(&e6, RosterWith({}, {G, H}, frame));
    Check(q.restores == std::vector<sh::SeatKey>{{398, G}} && q.leaves == std::vector<sh::SeatKey>{{400, H}}, "restore: the word `guest` among others counts, `guests` does not",
          Keys(q.restores) + "/" + Keys(q.leaves));
  }
  // no entry / imports off: no restore
  {
    const sh::Plan a = sh::MakePlan(nullptr, r);
    st::Roster off = r;
    off.loaded = false;
    const sh::Plan b = sh::MakePlan(&e, off);
    Check(a.adopt && a.restores.empty() && b.carry && b.restores.empty(), "restore: adopt and carry restore nobody");
  }
  // the restore window: inside the Universe roster check a restored seat whose guest is not seated yet answers valid; a bind of it closes it; a load replaces it
  {
    sh::RestoreWindow w;
    w.Open({{398, G}, {400, H}});
    Check(w.AnswersValid(398, 1, 1) && w.AnswersValid(400, 1, 1), "window: inside the roster check a restored seat not seated yet answers valid");
    Check(!w.AnswersValid(398, 0, 1), "window: outside the roster check the game answers");
    Check(!w.AnswersValid(398, 1, 0), "window: another kind of ask (r4 != 1) the game answers");
    Check(!w.AnswersValid(401, 1, 1), "window: a seat the load did not restore the game answers");
    w.Close(398);
    Check(!w.AnswersValid(398, 1, 1) && w.AnswersValid(400, 1, 1), "window: a bind of the seat closes it, and only it");
    w.Open({{402, Z}});
    Check(!w.AnswersValid(400, 1, 1) && w.AnswersValid(402, 1, 1), "window: the next load replaces the window");
  }
}

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  TestWhy();
  TestPager();
  TestRestore();
  std::printf("guest_keep_unit: %d checks, %d failed\n", g_checks, g_fail);
  std::printf(g_fail ? "FAIL guest_keep_unit\n" : "PASS guest_keep_unit\n");
  return g_fail ? 1 : 0;
}
