// S114 MS_MATCHSETUP: unit for src/mouse_slot_graph.h (the player slots' moves from the game's seat table) over planted
// layouts of our own making (not the game's rows) at the table's address. Pure: no game, no SDK.
//   mouse_slot_graph_unit           run every case (exit 0 = all pass)
#include <cstdint>
#include <cstdio>
#include <map>

#include "../../src/mouse_slot_graph.h"

namespace sg = wwe2k14::mouse_slot_graph;

static int g_fail = 0;
#define CHECK(c, ...)                          \
  do {                                         \
    if (!(c)) {                                \
      ++g_fail;                                \
      std::printf("FAIL line %d: ", __LINE__); \
      std::printf(__VA_ARGS__);                \
      std::printf("\n");                       \
    }                                          \
  } while (0)

// Guest memory: big-endian bytes; unset bytes read 0xFF (every list ends at once).
struct Env {
  std::map<uint32_t, uint8_t> mem;
  uint8_t Byte(uint32_t a) const {
    auto it = mem.find(a);
    return it == mem.end() ? 0xFF : it->second;
  }
  uint32_t Word(uint32_t a) const {
    return uint32_t(Byte(a)) << 24 | uint32_t(Byte(a + 1)) << 16 | uint32_t(Byte(a + 2)) << 8 | Byte(a + 3);
  }
  void PutWord(uint32_t a, uint32_t v) {
    for (int i = 0; i < 4; ++i) mem[a + uint32_t(i)] = uint8_t(v >> (24 - 8 * i));
  }
  // One candidate list (up to 6 positions; 15 pads the rest) of position `pos`, direction `dir`, for pads 0 / 1 or 2 / 3.
  void PutList(uint32_t entry, bool high_pads, int pos, int dir, std::initializer_list<int> cands) {
    int n[6] = {15, 15, 15, 15, 15, 15};
    int i = 0;
    for (int c : cands) n[i++] = c;
    const uint32_t a = entry + (high_pads ? sg::kHalfPads23 : sg::kHalfPads01) + sg::kRowBytes * uint32_t(pos) +
                       sg::kDirBytes * uint32_t(dir);
    for (int b = 0; b < 3; ++b) mem[a + uint32_t(b)] = uint8_t(n[2 * b] << 4 | n[2 * b + 1]);
  }
};

constexpr uint32_t kKeyPair = 7, kKeyThree = 9;
constexpr int U = sg::kDirUp, D = sg::kDirDown, L = sg::kDirLeft, R = sg::kDirRight;

// Layout "pair": seats 0 and 1 side by side; up / down from a seat leaves it; from the middle, up / down seat pads 0 / 1
// on seat 0 first, pads 2 / 3 on seat 1 first; left / right from the middle do nothing.
static void PlantPair(Env& e, uint32_t entry) {
  e.PutWord(entry, kKeyPair);
  for (bool hi : {false, true}) {
    for (int s = 0; s < 2; ++s) {
      e.PutList(entry, hi, s, U, {6});
      e.PutList(entry, hi, s, D, {6});
      e.PutList(entry, hi, s, L, {1 - s, s});
      e.PutList(entry, hi, s, R, {1 - s, s});
    }
    e.PutList(entry, hi, 6, U, {hi ? 1 : 0, hi ? 0 : 1});
    e.PutList(entry, hi, 6, D, {hi ? 1 : 0, hi ? 0 : 1});
  }
}
// Layout "three": seat 0 alone on the left; seats 1 (top) and 2 (below it) on the right.
static void PlantThree(Env& e, uint32_t entry) {
  e.PutWord(entry, kKeyThree);
  for (bool hi : {false, true}) {
    e.PutList(entry, hi, 0, U, {6});
    e.PutList(entry, hi, 0, D, {6});
    e.PutList(entry, hi, 0, L, {1, 2});
    e.PutList(entry, hi, 0, R, {1, 2});
    e.PutList(entry, hi, 1, U, {6});
    e.PutList(entry, hi, 1, D, {2, 6});
    e.PutList(entry, hi, 1, L, {0});
    e.PutList(entry, hi, 1, R, {0});
    e.PutList(entry, hi, 2, U, {1, 6});
    e.PutList(entry, hi, 2, D, {6});
    e.PutList(entry, hi, 2, L, {0});
    e.PutList(entry, hi, 2, R, {0});
    e.PutList(entry, hi, 6, L, {0});
    e.PutList(entry, hi, 6, R, {1, 2});
  }
}

// Presses FirstDir's direction and applies the game's move until the player is on the target; the presses, or -1.
static int Walk(Env& e, uint32_t entry, int pad, int& cur, int target, uint32_t taken) {
  for (int n = 0; n < 8; ++n) {
    if (cur == target) return n;
    const int d = sg::FirstDir(e, entry, pad, cur, target, taken);
    if (d < 0) return -1;
    const int to = sg::Move(e, entry, pad, cur, d, taken);
    if (to == cur) return -1;  // a press that does not move: the walk would spin
    cur = to;
  }
  return -1;
}

int main() {
  Env e;
  const uint32_t pair = sg::kTable + 2 * sg::kEntryBytes, three = sg::kTable + 5 * sg::kEntryBytes;
  e.PutWord(sg::kTable, 1);  // another layout ahead of them
  PlantPair(e, pair);
  PlantThree(e, three);

  // 1. The entry by its key; an unknown key has none, and then nothing moves.
  CHECK(sg::EntryOf(e, kKeyPair) == pair && sg::EntryOf(e, kKeyThree) == three, "entries found by key");
  CHECK(sg::EntryOf(e, 12345) == 0 && sg::FirstDir(e, 0, 0, 0, 1, 0) == -1, "unknown key: no entry, no walk");
  // 2. Seat to seat beside it: one press, and it lands.
  {
    int cur = 0;
    CHECK(Walk(e, pair, 0, cur, 1, 0) == 1 && cur == 1, "pair 0 -> 1 in one press (at %d)", cur);
  }
  // 3. Not seated (the middle, position 6: no box on screen): the walk seats the player, then moves on.
  {
    int cur = sg::kUnseated;
    CHECK(sg::FirstDir(e, pair, 0, cur, 1, 0) == U, "unseated pad 0 -> seat 1 starts with UP (seat 0 first)");
    CHECK(Walk(e, pair, 0, cur, 1, 0) == 2 && cur == 1, "unseated pad 0 -> seat 1 in two presses (at %d)", cur);
  }
  // 4. Pads 2 / 3 read their own half: the middle's UP seats them on seat 1 at once.
  {
    int cur = sg::kUnseated;
    CHECK(Walk(e, pair, 2, cur, 1, 0) == 1 && cur == 1, "pad 2 -> seat 1 in one press (at %d)", cur);
  }
  // 5. Another controller on the target, or its lock word: no way there, nothing pressed.
  CHECK(sg::FirstDir(e, pair, 0, 0, 1, 1u << 1) == -1, "seat 1 taken: no walk");
  // 6. The handicap-like layout: seat 0 to the lower right seat goes over the top right seat, never through the middle.
  {
    int cur = 0;
    CHECK(Walk(e, three, 0, cur, 2, 0) == 2 && cur == 2, "three 0 -> 2 in two presses (at %d)", cur);
  }
  // 7. The top right seat taken: the left / right list skips it (the game's next candidate), one press.
  {
    int cur = 0;
    CHECK(Walk(e, three, 0, cur, 2, 1u << 1) == 1 && cur == 2, "three 0 -> 2 past a taken seat 1 (at %d)", cur);
  }
  // 8. From the lower right seat to the top: UP (the box-centre rule's choice too); from the top, UP would leave the seat
  //    and the walk never takes it toward a seat it can reach without.
  {
    CHECK(sg::FirstDir(e, three, 0, 2, 1, 0) == U, "three 2 -> 1: UP");
    CHECK(sg::FirstDir(e, three, 0, 1, 0, 0) == L, "three 1 -> 0: LEFT, not UP into the middle");
  }
  // 9. A move list that ends at once (15) keeps the seat.
  CHECK(sg::Move(e, three, 0, 6, U, 0) == 6, "middle UP in the three layout: no move");
  // 10. The table's addresses written out from the listing, not from the header's constants (S114 MS_MATCHSETUP review):
  //     the lists of pads 0 / 1 start at 0x820362AC, of pads 2 / 3 at 0x820362B8 (sub_8282ABF0 +88 / +90), 24 bytes a
  //     position, 3 a direction; 11 entries of 172 bytes (the scan ends at 0x82036A0C, +64). Entry 0, position 6, RIGHT:
  //     0x820362AC + 144 + 9 = 0x82036345 and 0x820362B8 + 144 + 9 = 0x82036351.
  {
    Env t;
    t.PutWord(0x820362A8, 1);
    t.mem[0x82036345] = 0x3F;  // pads 0 / 1: seat 3, then the end mark
    t.mem[0x82036351] = 0x4F;  // pads 2 / 3: seat 4, then the end mark
    t.PutWord(0x82036960, 12);  // the 11th entry (0x820362A8 + 10 x 172)
    t.PutWord(0x82036A0C, 13);  // past the table
    CHECK(sg::Move(t, 0x820362A8, 0, 6, R, 0) == 3 && sg::Move(t, 0x820362A8, 3, 6, R, 0) == 4, "the lists at the listing's addresses");
    CHECK(sg::EntryOf(t, 12) == 0x82036960 && sg::EntryOf(t, 13) == 0, "11 entries: the 11th found, the word past them not");
  }
  // 11. S114 SELECT2 (Jarrod's grace): a click on a slot asks that slot; a click on no slot asks the slot the mouse's controller
  //     sits in (its A) when that slot's handler ran last frame, else nothing.
  CHECK(sg::SlotClickTarget(1, 0, 0x3) == 1, "a click on slot 1 asks slot 1");
  CHECK(sg::SlotClickTarget(-1, 0, 0x3) == 0, "a click off the slots, controller on live slot 0: slot 0's A");
  CHECK(sg::SlotClickTarget(-1, 0, 0x2) == -1, "a click off the slots, controller on a slot past the slot step (done): nothing");
  CHECK(sg::SlotClickTarget(-1, -1, 0x3) == -1, "a click off the slots, controller not seated: nothing");
  CHECK(sg::SlotClickTarget(-1, 6, 0x3F) == -1, "position 6 (the middle) is no seat: nothing");
  // 12. Player 1 done and his controller released (not seated), the COM's panel still in the slot step: a click on the COM's
  //     slot asks it; the walk seats the pad there from the middle (case 3) and then presses A.
  {
    CHECK(sg::SlotClickTarget(1, -1, 0x2) == 1, "P1 done: a click on the COM's slot 1 asks slot 1");
    int cur = sg::kUnseated;
    CHECK(Walk(e, pair, 0, cur, 1, 0) == 2 && cur == 1, "P1 done: the pad walks from the middle onto the COM's seat (at %d)", cur);
  }
  std::printf("mouse_slot_graph_unit: %d failed\n", g_fail);
  return g_fail ? 1 : 0;
}
