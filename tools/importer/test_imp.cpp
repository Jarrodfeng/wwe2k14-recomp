// S105 IMP unit (no game files, no SDK): the two pure pieces of "imports reach an old save" with planted twins.
//   * src\superstars_mask.h: the hook's whole effect on the saved DLC mask (mask in -> mask out, gate id, big-endian word).
//   * src\importer\slot_retire.h: the retired-slot rule (a new import never inherits a removed import's slot while a never-used one exists).
// Build + run: tools\importer\build_imp_test.ps1 (-> out\tools\imp_test.exe). Exit code = failures.
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <map>
#include <set>

#include "../../src/importer/asset_ids.h"
#include "../../src/importer/gap_seats.h"
#include "../../src/importer/slot_retire.h"
#include "../../src/superstars_mask.h"

namespace sm = wwe2k14::superstars_mask;
namespace sl = importer::slots;
static int g_fail = 0;
static void Say(bool ok, const std::string& m) {
  std::printf("  %s %s\n", ok ? "PASS" : "FAIL", m.c_str());
  if (!ok) ++g_fail;
}
// A twin is a deliberately wrong implementation: the checker must say FAIL for it (the unsafe direction: it must not pass).
static void Twin(const char* name, bool caught) {
  std::printf("  %s twin \"%s\"\n", caught ? "caught" : "NOT CAUGHT", name);
  if (!caught) ++g_fail;
}

using MaskFn = std::function<uint32_t(uint32_t, int)>;
// The mask rules, checked against an implementation `f`; returns true when every case holds.
static bool MaskCases(const MaskFn& f) {
  bool ok = true;
  ok = ok && f(0x7C, 6) == 0x3C;            // packs 2-6 offered, saved mask has pack 6: bit 6 cleared, packs 2-5 stay
  ok = ok && f(0x3C, 6) == 0x3C;            // already clear (a mask-0-era save): unchanged
  ok = ok && f(0, 6) == 0;                  // mask 0 (the frozen save): nothing changes
  ok = ok && f(0xFFFFFFFF, 6) == 0xFFFFFFBF;  // only bit 6
  ok = ok && f(0xFFFFFFFF, 31) == 0x7FFFFFFF;  // the top valid bit
  ok = ok && f(0x7C, 5) == 0x7C;            // a real pack's id (1..5) is never ours: unchanged
  ok = ok && f(0x7C, 0) == 0x7C && f(0x7C, 32) == 0x7C && f(0x7C, -1) == 0x7C;  // out of range: unchanged
  return ok;
}

using RetireFn = std::function<std::vector<int>(const std::vector<int>&, const std::vector<int>&, const std::vector<int>&)>;
using OrderFn = std::function<std::vector<int>(const std::vector<int>&, const std::vector<int>&)>;

static bool RetireCases(const RetireFn& f) {
  bool ok = true;
  ok = ok && f({}, {397, 398}, {397, 398}) == std::vector<int>{};            // nothing removed
  ok = ok && f({}, {397, 398, 399}, {397, 399}) == std::vector<int>{398};    // 398 removed: retired
  ok = ok && f({398}, {397}, {397, 400}) == std::vector<int>{398};           // an old retired slot stays
  ok = ok && f({398, 398}, {}, {}) == std::vector<int>{398};                 // no duplicates
  ok = ok && f({410}, {397}, {397, 410}) == std::vector<int>{};              // a slot held NOW is not retired (re-use as a last resort)
  ok = ok && f({}, {397}, {500 - 100}) == std::vector<int>{397};            // moved to another slot: the old one is retired
  ok = ok && f({420, 398}, {}, {}) == std::vector<int>{398, 420};            // sorted
  return ok;
}
// S105 IMP review M1: what WriteManifest does: retire from the slots of the last BUILT pack (not from pack.json's own list).
// f(old_retired, pack_slots_before, built, new_slots)
using BuiltRetireFn = std::function<std::vector<int>(const std::vector<int>&, const std::vector<int>&, const std::vector<int>&, const std::vector<int>&)>;
static bool BuiltRetireCases(const BuiltRetireFn& f) {
  bool ok = true;
  ok = ok && f({}, {397, 398, 399}, {397, 399}, {397, 399}) == std::vector<int>{};                 // 398 was never built: removing it retires nothing
  ok = ok && f({}, {397, 398, 399}, {397, 398, 399}, {397, 399}) == std::vector<int>{398};         // 398 was built: retired
  ok = ok && f({}, {397}, {397, 400}, {397}) == std::vector<int>{400};                              // built but not in pack.json (an old importer's removal): seeded
  ok = ok && f({}, {397, 398}, {}, {397}) == std::vector<int>{};                                    // never built at all: nothing retired
  ok = ok && f({420}, {397}, {397}, {397}) == std::vector<int>{420};                                // the old list stays
  return ok;
}
static bool BuiltOrderCases(const std::function<std::vector<int>(const std::vector<int>&, const std::vector<int>&, const std::vector<int>&)>& f) {
  bool ok = true;
  ok = ok && f({397, 398, 399, 400}, {397, 398}, {397}) == std::vector<int>{399, 400, 398, 397};  // never-used, unbuilt-retired, built-retired
  ok = ok && f({397, 398}, {397, 398}, {}) == std::vector<int>{397, 398};                           // no built list: retired keep their order
  return ok;
}
static bool OrderCases(const OrderFn& f) {
  bool ok = true;
  ok = ok && f({397, 398, 399}, {}) == std::vector<int>{397, 398, 399};              // nothing retired: unchanged
  ok = ok && f({397, 398, 399}, {397}) == std::vector<int>{398, 399, 397};           // a retired one goes last
  ok = ok && f({397, 398, 399}, {397, 398}) == std::vector<int>{399, 397, 398};      // never-used first, retired keep their order
  ok = ok && f({397, 398}, {397, 398}) == std::vector<int>{397, 398};                // all retired: still handed out (last resort, never refused)
  ok = ok && f({397, 398, 399}, {400}).size() == 3;                                  // a retired id that is not free changes nothing
  return ok;
}

// S110 SEAT-A: the bank numbers are assigned over ALL seats (the frame's seat list), the recorded numbers first; the seat order puts retired last.
namespace ai = importer::asset_ids;
using AssignFn = std::function<std::string(const std::vector<int>&, const std::vector<int>&, const std::map<int, int>&, std::map<int, int>&, std::map<int, int>&)>;
static std::vector<int> AllSeats() {
  std::vector<int> v;
  for (int s = 397; s <= 499; ++s)
    if (s != 399) v.push_back(s);
  return v;
}
static bool AssignCases(const AssignFn& f) {
  bool ok = true;
  const std::vector<int> seats = AllSeats();  // 102 seats
  std::vector<int> free_numbers;
  for (int n = 1; n <= 599; ++n)
    if (n != 103 && n != 410) free_numbers.push_back(n);
  auto distinct = [](const std::map<int, int>& a) {
    std::set<int> s;
    for (auto& [k, v] : a) s.insert(v);
    return s.size() == a.size();
  };
  {  // nothing recorded: every seat has a number, all different, the ordinal's: seat 397 -> free[0], 400 -> free[3] (the ordinal counts from 397, 399 included)
    std::map<int, int> as, mv;
    const std::string why = f(seats, free_numbers, {}, as, mv);
    ok = ok && why.empty() && as.size() == 102 && distinct(as) && as[397] == free_numbers[0] && as[400] == free_numbers[3] && as[499] == free_numbers[102] && mv.empty();
  }
  {  // a recorded number that is still free stays, whatever the ordinal says
    std::map<int, int> as, mv;
    const std::string why = f(seats, free_numbers, {{400, 77}, {450, 12}}, as, mv);
    ok = ok && why.empty() && as[400] == 77 && as[450] == 12 && distinct(as) && as.size() == 102;
  }
  {  // a recorded number that is no longer free (a code constant, 103) moves: the seat gets another, and `moved` remembers 103
    std::map<int, int> as, mv;
    const std::string why = f(seats, free_numbers, {{400, 103}, {401, 410}}, as, mv);
    ok = ok && why.empty() && as[400] != 103 && as[401] != 410 && mv[400] == 103 && mv[401] == 410 && distinct(as);
  }
  {  // two seats recorded on one number: the first keeps it, the other moves
    std::map<int, int> as, mv;
    const std::string why = f(seats, free_numbers, {{400, 50}, {401, 50}}, as, mv);
    ok = ok && why.empty() && as[400] == 50 && as[401] != 50 && distinct(as);
  }
  {  // a number recorded for a seat that has left the list is kept clear while there is a choice
    std::map<int, int> as, mv;
    const std::string why = f(seats, free_numbers, {{600, 5}}, as, mv);
    bool has5 = false;
    for (auto& [k, v] : as) has5 = has5 || v == 5;
    ok = ok && why.empty() && !has5 && distinct(as);
  }
  {  // exactly as many free numbers as seats: all get one; one fewer: refused with a reason
    std::vector<int> exact(free_numbers.begin(), free_numbers.begin() + 102), less(free_numbers.begin(), free_numbers.begin() + 101);
    std::map<int, int> as, mv, as2, mv2;
    ok = ok && f(seats, exact, {}, as, mv).empty() && as.size() == 102 && distinct(as);
    ok = ok && !f(seats, less, {}, as2, mv2).empty();
  }
  return ok;
}
static const AssignFn kRealAssign = [](const std::vector<int>& seats, const std::vector<int>& fr, const std::map<int, int>& rec, std::map<int, int>& as, std::map<int, int>& mv) {
  ai::SetFreeList(fr);
  const std::string why = ai::Assign(seats, rec, &mv);
  as = ai::Config().assigned;
  return why;
};
using SeatOrderFn = std::function<std::vector<int>(const std::vector<int>&, const std::vector<int>&, const std::vector<int>&)>;
static bool SeatOrderCases(const SeatOrderFn& f) {
  const std::vector<int> seats = AllSeats();
  const std::vector<int> o = f(seats, {397, 398, 450}, {397});  // 398 and 450 were never built, 397 was
  if (o.size() != seats.size()) return false;
  // never-used seats first in their own order, then the retired ones no build held (398, 450), then the built retired (397) last
  std::vector<int> want;
  for (int s : seats)
    if (s != 397 && s != 398 && s != 450) want.push_back(s);
  want.insert(want.end(), {398, 450, 397});
  return o == want;
}
// S112 SEATCAP: how many a build may seat (importer::slots::ResidentSeats). The game binds the library into the seats the residents leave free
// (src\seat_bind_core.h Catalog::Bindable); past the seats 41 stay free (Jarrod 2026-12-03: a Royal Rumble's 40 picks + 1 page), or the 103rd
// never appears and an all-library Rumble cannot fill.
using ResidentFn = std::function<int(int, int)>;
static bool ResidentCases(const ResidentFn& f) {
  bool ok = true;
  ok = ok && f(0, 102) == 102 && f(5, 102) == 102 && f(102, 102) == 102;  // they fit: everybody may be seated, nothing held back
  ok = ok && f(103, 102) == 61 && f(500, 102) == 61;                       // past the seats: 41 seats for the pages
  ok = ok && f(50, 45) == 4 && f(10, 5) == 0 && f(42, 41) == 0;           // few seats: what is left after the pages' 41, never below 0
  ok = ok && f(3, 0) == 0;                                                 // no seat at all
  for (int c = 103; c <= 600; c += 97) ok = ok && 102 - f(c, 102) >= 41;  // the game always has a Rumble's worth of page seats
  return ok;
}
// S112 SEATCAP review: what the importer screen may still seat (importer::slots::OpenSeats): never a seat the build would take back.
using OpenFn = std::function<int(int, int, int)>;
static bool OpenCases(const OpenFn& f) {
  bool ok = true;
  ok = ok && f(5, 4, 102) == 98 && f(102, 101, 102) == 1;    // they fit: every free seat
  ok = ok && f(103, 61, 102) == 0 && f(104, 61, 102) == 0;   // past the seats with 61 residents: none (the 41 are the pages')
  ok = ok && f(103, 56, 102) == 5 && f(103, 95, 102) == 0;   // past the seats: up to 61 residents, never below 0
  ok = ok && f(3, 0, 0) == 0;
  return ok;
}
// S112 GAPSEATS: the gap ids and the numbers the game side answers for them (importer::gap_seats; src\seat_gaps.h uses the same).
static bool GapListCases() {
  namespace gs = importer::gap_seats;
  bool ok = gs::All().size() == size_t(gs::kGapCount) && gs::All().front() == 108 && gs::All().back() == 376;
  ok = ok && gs::IsGap(108) && !gs::IsGap(109) && gs::IsGap(110) && gs::IsGap(300) && gs::IsGap(352) && !gs::IsGap(353) && gs::IsGap(376);
  ok = ok && !gs::IsGap(377) && !gs::IsGap(397) && !gs::IsGap(99) && !gs::IsGap(100) && !gs::IsGap(150) && !gs::IsGap(374);
  ok = ok && gs::Rank(108) == 0 && gs::Rank(376) == gs::kGapCount - 1 && gs::Rank(109) == -1 && gs::Rank(400) == -1;
  int valid = 0;
  for (const auto& r : gs::kValidRuns) valid += r[1] - r[0] + 1;
  ok = ok && valid == 112 && valid + gs::kGapCount == gs::kLastGapId - gs::kFirstRosterId + 1;  // 100..376 = 112 valid + 165 gaps
  ok = ok && gs::kCompactBase == 235 && gs::kCompactBase + gs::kGapCount - 1 < gs::kCompactCap;   // 235..399: inside the 400-byte array
  ok = ok && gs::kSharedSignBlock == gs::kSignBlocks - 1 && (gs::kCompactBase - 1) + 100 < gs::kSharedSignBlock;  // the last valid id's block is 334
  return ok;
}
// S112 GAPSEATS review: the image's valid-id list check (importer::gap_seats::ValidListDiffers; src\seat_gaps.h reads the list, src\superstars.h Load
// takes the gap seats out of the frame when it differs)
using ListFn = std::function<std::string(const std::vector<int>&)>;
static bool ValidListCases(const ListFn& f) {
  namespace gs = importer::gap_seats;
  std::vector<int> ok;
  for (const auto& r : gs::kValidRuns)
    for (int id = r[0]; id <= r[1]; ++id) ok.push_back(id);
  for (int id = 377; id <= 499; ++id) ok.push_back(id);
  bool good = ok.size() == 235 && f(ok).empty();                         // the image's list
  std::vector<int> gap = ok;
  gap.push_back(108);
  good = good && !f(gap).empty();                                         // a gap id listed
  std::vector<int> missing = ok;
  missing.erase(std::find(missing.begin(), missing.end(), 109));
  good = good && !f(missing).empty();                                     // a valid id missing
  std::vector<int> twice = ok;
  twice.erase(std::find(twice.begin(), twice.end(), 114));
  twice.push_back(109);
  good = good && !f(twice).empty();                                       // one listed twice hides one missing
  good = good && !f({}).empty();                                          // nothing read
  return good;
}
// S112 GAPSEATS review: where the seat count comes from (importer::slots::ChooseSeats: the build's own count on the game files, else the last frame,
// else 102 said as an estimate)
using SeatSrcFn = std::function<importer::slots::SeatTotal(int, int)>;
static bool SeatSourceCases(const SeatSrcFn& f) {
  auto is = [](importer::slots::SeatTotal t, int n, bool e) { return t.seats == n && t.estimate == e; };
  bool ok = is(f(267, 102), 267, false);  // the game files win over an older frame
  ok = ok && is(f(150, -1), 150, false);  // no frame yet: the build's count
  ok = ok && is(f(-1, 230), 230, false);  // no game files: the last built frame
  ok = ok && is(f(-1, -1), 102, true);    // neither: 397..499 minus 399, an estimate
  return ok && importer::slots::kSeatsNoFiles == 102 && importer::slots::kSeatsMost == 267;
}
using SortFn = std::function<void(std::vector<int>&)>;
static bool SeatSortCases(const SortFn& f) {
  std::vector<int> s = {499, 108, 397, 376, 399, 120};
  f(s);
  return s == std::vector<int>{397, 399, 499, 108, 120, 376};  // 397..499 first in their order, then the gaps ascending
}
using TrimFn = std::function<size_t(std::vector<int>&, size_t)>;
static bool TrimCases(const TrimFn& f) {
  bool ok = true;
  std::vector<int> t = {397, 398, 499, 108, 120};
  ok = ok && f(t, 4) == 1 && t == std::vector<int>{397, 398, 499, 108};  // the last gap seat goes
  std::vector<int> u = {397, 398, 108};
  ok = ok && f(u, 1) == 1 && u == std::vector<int>{397, 398};             // never a 397..499 seat (Plan then refuses, as before)
  std::vector<int> w = {397, 108};
  ok = ok && f(w, 5) == 0 && w.size() == 2;                                // enough numbers: nothing cut
  return ok;
}

int main() {
  std::printf("S105 IMP unit\n");
  // entry: wwe2k14::superstars_mask::ClearPackBit
  Say(MaskCases([](uint32_t m, int id) { return sm::ClearPackBit(m, id); }), "ClearPackBit: the mask rules");
  // entry: wwe2k14::superstars_mask::ClearInGuestWord  (the hook's body in guest memory: big-endian word, 0x839129E0)
  {
    uint8_t w[4] = {0x00, 0x00, 0x00, 0x7C};
    uint32_t o = 0, n = 0;
    const bool changed = sm::ClearInGuestWord(w, 6, &o, &n);
    Say(changed && o == 0x7C && n == 0x3C && w[0] == 0 && w[1] == 0 && w[2] == 0 && w[3] == 0x3C, "ClearInGuestWord: 00 00 00 7C -> 00 00 00 3C (big-endian)");
    uint8_t z[4] = {0, 0, 0, 0};
    Say(!sm::ClearInGuestWord(z, 6) && z[3] == 0, "ClearInGuestWord: mask 0 untouched (frozen save: replay / hash references do not move)");
    uint8_t hi[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    Say(sm::ClearInGuestWord(hi, 6) && hi[0] == 0xFF && hi[1] == 0xFF && hi[2] == 0xFF && hi[3] == 0xBF, "ClearInGuestWord: only bit 6 of a full word, other bytes untouched");
    Say(sm::kSavedMaskAddr == 0x839129E0 && sm::kSavedMaskAddr == 0x83891878u + 0x81168u, "mask address = block B 0x83891878 + 0x81168");
  }
  Twin("mask: clears bit id-1", !MaskCases([](uint32_t m, int id) { return sm::ValidGateId(id) ? (m & ~(1u << (id - 1))) : m; }));
  Twin("mask: sets the bit instead of clearing it", !MaskCases([](uint32_t m, int id) { return sm::ValidGateId(id) ? (m | (1u << id)) : m; }));
  Twin("mask: clears the whole mask", !MaskCases([](uint32_t m, int id) { return sm::ValidGateId(id) ? 0u : m; }));
  Twin("mask: accepts a real pack's id (1..5)", !MaskCases([](uint32_t m, int id) { return (id >= 1 && id < 32) ? (m & ~(1u << id)) : m; }));
  Twin("mask: a hook that treats the guest word as little-endian", [] {
    uint8_t w[4] = {0x00, 0x00, 0x00, 0x7C};  // guest memory is big-endian: this twin decodes / encodes it the host way
    uint32_t v = uint32_t(w[0]) | uint32_t(w[1]) << 8 | uint32_t(w[2]) << 16 | uint32_t(w[3]) << 24;
    v = sm::ClearPackBit(v, 6);
    w[0] = uint8_t(v), w[1] = uint8_t(v >> 8), w[2] = uint8_t(v >> 16), w[3] = uint8_t(v >> 24);
    return !(w[3] == 0x3C);  // the right result is 00 00 00 3C: the twin leaves 7C, so the check must say it is wrong
  }());

  // entry: importer::slots::MergeRetired
  Say(RetireCases([](auto& a, auto& b, auto& c) { return sl::MergeRetired(a, b, c); }), "MergeRetired: the retire rules");
  // entry: importer::slots::NeverUsedFirst
  Say(OrderCases([](auto& a, auto& b) { return sl::NeverUsedFirst(a, b); }), "NeverUsedFirst: never-used slots first, retired last, none refused");
  Say(BuiltRetireCases([](auto& r, auto&, auto& b, auto& n) { return sl::MergeRetired(r, b, n); }), "retire from the BUILT slots: an unbuilt removal retires nothing");
  Twin("retire: an unbuilt removal is retired", !BuiltRetireCases([](auto& r, auto& p, auto&, auto& n) { return sl::MergeRetired(r, p, n); }));
  Twin("retire: a built slot missing from pack.json is not seeded", !BuiltRetireCases([](auto& r, auto& p, auto& b, auto& n) {
         std::vector<int> only;
         for (int s : b)
           if (std::find(p.begin(), p.end(), s) != p.end()) only.push_back(s);
         return sl::MergeRetired(r, only, n);
       }));
  Say(BuiltOrderCases([](auto& a, auto& r, auto& b) { return sl::NeverUsedFirst(a, r, b); }), "NeverUsedFirst: never-used, unbuilt-retired, built-retired");
  Twin("order: built-retired before unbuilt-retired", !BuiltOrderCases([](auto& a, auto& r, auto&) { return sl::NeverUsedFirst(a, r); }));
  Twin("retire: a removed slot is forgotten", !RetireCases([](auto& a, auto&, auto&) { return a; }));
  Twin("retire: the slot held now stays retired", !RetireCases([](auto& a, auto& b, auto& c) {
         std::vector<int> r = sl::MergeRetired(a, b, c);
         r.insert(r.end(), c.begin(), c.end());
         std::sort(r.begin(), r.end());
         r.erase(std::unique(r.begin(), r.end()), r.end());
         return r;
       }));
  Twin("retire: the old list is dropped", !RetireCases([](auto&, auto& b, auto& c) { return sl::MergeRetired({}, b, c); }));
  Twin("order: no reordering (retired first-come)", !OrderCases([](auto& a, auto&) { return a; }));
  Twin("order: retired slots dropped (an import could not be placed)", !OrderCases([](auto& a, auto& r) {
         std::vector<int> v;
         for (int s : a)
           if (std::find(r.begin(), r.end(), s) == r.end()) v.push_back(s);
         return v;
       }));
  Twin("order: retired slots first", !OrderCases([](auto& a, auto& r) {
         std::vector<int> v = sl::NeverUsedFirst(a, r);
         std::reverse(v.begin(), v.end());
         return v;
       }));
  // S110 SEAT-A: Assign over all seats (entry: importer::asset_ids::Assign) and the retired order over all seats
  Say(AssignCases(kRealAssign), "Assign over all 102 seats: ordinal numbers, recorded first, moved remembered, duplicates and left seats avoided, exact fit / one short");
  Twin("assign: the recorded numbers ignored", !AssignCases([](auto& seats, auto& fr, auto&, auto& as, auto& mv) { return kRealAssign(seats, fr, {}, as, mv); }));
  Twin("assign: every seat takes the first free number (not distinct)", !AssignCases([](auto& seats, auto& fr, auto&, auto& as, auto&) {
         for (int s : seats) as[s] = fr[0];
         return std::string();
       }));
  Twin("assign: a recorded number kept although it is no longer free", !AssignCases([](auto& seats, auto& fr, auto& rec, auto& as, auto& mv) {
         const std::string w = kRealAssign(seats, fr, rec, as, mv);
         for (auto& [s, b] : rec) as[s] = b;
         return w;
       }));
  Twin("assign: one number short is not refused", !AssignCases([](auto& seats, auto& fr, auto& rec, auto& as, auto& mv) {
         const std::string w = kRealAssign(seats, fr, rec, as, mv);
         return as.size() == seats.size() ? w : std::string();
       }));
  Twin("assign: only the first 103 seats' worth of the old cap (a seat past it has none)", !AssignCases([](auto& seats, auto& fr, auto& rec, auto& as, auto& mv) {
         std::vector<int> few(seats.begin(), seats.begin() + 50);
         return kRealAssign(few, fr, rec, as, mv);
       }));
  Say(SeatOrderCases([](auto& a, auto& r, auto& b) { return sl::NeverUsedFirst(a, r, b); }), "seat order over all 102 seats: never-used, unbuilt-retired, built-retired (the retired rule is unchanged)");
  Twin("seat order: the seats in list order", !SeatOrderCases([](auto& a, auto&, auto&) { return a; }));
  Twin("seat order: built-retired before unbuilt-retired", !SeatOrderCases([](auto& a, auto& r, auto&) { return sl::NeverUsedFirst(a, r); }));
  Twin("seat order: retired seats dropped", !SeatOrderCases([](auto& a, auto& r, auto&) {
         std::vector<int> v;
         for (int s : a)
           if (std::find(r.begin(), r.end(), s) == r.end()) v.push_back(s);
         return v;
       }));
  // S112 SEATCAP: entry importer::slots::ResidentSeats
  Say(ResidentCases([](int c, int s) { return sl::ResidentSeats(c, s); }), "ResidentSeats: every character while they fit; past the seats, all but 41 (the library's pages)");
  Twin("residents: the first landing's 7 page seats (an all-library Rumble cannot fill)", !ResidentCases([](int c, int s) { return c <= s ? s : std::max(0, s - 7); }));
  Twin("residents: every seat taken past the seats (no page: the 103rd never appears)", !ResidentCases([](int c, int s) { return std::min(c, s); }));
  Twin("residents: one seat for the pages (a full select screen cannot flip)", !ResidentCases([](int c, int s) { return c <= s ? s : s - 1; }));
  Twin("residents: seats held back while every character fits", !ResidentCases([](int, int s) { return std::max(0, s - 41); }));
  // S112 SEATCAP review: entry importer::slots::OpenSeats (the importer screen's SlotsFor / AssignBulkSlots)
  Say(OpenCases([](int c, int n, int s) { return sl::OpenSeats(c, n, s); }), "OpenSeats: the screen offers a seat only while the build would keep it");
  Twin("open seats: every free seat (the screen gives a page seat the build takes back)", !OpenCases([](int, int n, int s) { return std::max(0, s - n); }));
  // S112 GAPSEATS: entry importer::gap_seats (All / IsGap / Rank / constants, SortSeats, TrimToBanks)
  Say(GapListCases(), "gap ids: 165 in 100..376 (108 first, 376 last), compact 235..399 inside 400, crowd-sign block 335 held by no valid id");
  Say(SeatSortCases([](std::vector<int>& v) { importer::gap_seats::SortSeats(v); }), "seat order: 397..499 first, then the gap ids");
  Twin("seat order: plain ascending (gaps first: every existing seat's rank moves)", !SeatSortCases([](std::vector<int>& v) { std::sort(v.begin(), v.end()); }));
  Say(TrimCases([](std::vector<int>& v, size_t n) { return importer::gap_seats::TrimToBanks(v, n); }), "bank trim: only gap seats, from the end");
  Twin("bank trim: any seat from the end (a 397..499 seat lost)", !TrimCases([](std::vector<int>& v, size_t n) {
         size_t c = 0;
         while (v.size() > n) v.pop_back(), ++c;
         return c;
       }));
  // S112 GAPSEATS review: entry importer::gap_seats::ValidListDiffers, importer::slots::ChooseSeats
  Say(ValidListCases([](const std::vector<int>& v) { return importer::gap_seats::ValidListDiffers(v); }),
      "valid-id list: the image's 235 agree; a gap id listed, a valid id missing, one twice for one missing, nothing read: each differs");
  Twin("valid-id list: counted with repeats (one id twice hides a missing one)", !ValidListCases([](const std::vector<int>& v) {
         int below = 0, gaps = 0;
         for (int id : v) below += id >= 100 && id <= 376, gaps += importer::gap_seats::IsGap(id);
         return gaps == 0 && below == 112 ? std::string() : std::string("differs");
       }));
  Twin("valid-id list: gap ids not looked for", !ValidListCases([](const std::vector<int>& v) {
         std::set<int> s;
         for (int id : v)
           if (id >= 100 && id <= 376) s.insert(id);
         return s.size() >= 112 ? std::string() : std::string("differs");
       }));
  Say(SeatSourceCases([](int o, int fr) { return importer::slots::ChooseSeats(o, fr); }), "seat count: the build's count on the game files, else the last frame, else 102 (an estimate)");
  Twin("seat count: the frame before the game files", !SeatSourceCases([](int o, int fr) {
         return fr >= 0 ? importer::slots::SeatTotal{fr, false} : o >= 0 ? importer::slots::SeatTotal{o, false} : importer::slots::SeatTotal{};
       }));
  Twin("seat count: 102 said as exact", !SeatSourceCases([](int o, int fr) {
         return o >= 0 ? importer::slots::SeatTotal{o, false} : fr >= 0 ? importer::slots::SeatTotal{fr, false} : importer::slots::SeatTotal{102, false};
       }));
  std::printf("imp_test: %s (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
