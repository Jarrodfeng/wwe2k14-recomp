// S111 BOOTPROMPT: unit for src/box_answer_core.h (the `answer_box` standing answers of the input script). Pure: a planted box, no game.
//   box_answer_unit                 run every case (exit 0 = all pass)
//   box_answer_unit --plant NAME    NAME = no_idle | any_id | no_retry_cap | no_guard: the harness is swapped for the wrong rule; exit 0
//                                   only when the checks SEE it (a case fails). no_guard hands the core every box as a plain OK box (kind 0),
//                                   as a watch that never read the kind / cursor would
// Production order driven: Add (the verb's parse) -> Tick once per frame (the script's OnFrame) -> the press / release / log it returns.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/box_answer_core.h"

using namespace wwe2k14::box_answer;

static int g_fail = 0;
#define CHECK(c, ...)                           \
  do {                                          \
    if (!(c)) {                                 \
      ++g_fail;                                 \
      std::printf("FAIL line %d: ", __LINE__);  \
      std::printf(__VA_ARGS__);                 \
      std::printf("\n");                        \
    }                                           \
  } while (0)

static std::string g_plant;

struct Run {
  Answerer a;
  int presses = 0, releases = 0;
  std::vector<std::string> logs;
  int warns = 0;
  bool pad_idle = true;
  uint64_t frame = 0;
  Choice choice{true, 0, 1};  // the box's kind and cursor as BoxWatch reads them (default: a plain OK box)
  // one frame: the box (readable, state, id)
  Act Step(bool readable, uint32_t state, uint32_t id) {
    const bool idle = g_plant == "no_idle" ? true : pad_idle;
    const Choice c = g_plant == "no_guard" ? Choice{true, 0, 1} : choice;
    Act r = a.Tick(frame++, readable, state, id, idle, c);
    if (r.kind == Act::kPress) ++presses;
    if (r.kind == Act::kRelease) ++releases;
    if (!r.log.empty()) logs.push_back(r.log);
    if (r.warn) ++warns;
    return r;
  }
};

static Entry Row(uint32_t id, uint16_t b, const char* name, const char* note) {
  Entry e;
  e.id = id, e.buttons = b, e.button = name, e.note = note;
  return e;
}

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i)
    if (!std::strcmp(argv[i], "--plant")) g_plant = argv[i + 1];

  // 1. a listed box: no press on its first frame (reads are not synchronised), one press on its second, held kHoldFrames, released,
  //    one log line when it closes.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", "missing DLC"));
    r.Step(true, 5, 0);
    Act a0 = r.Step(true, 2, 50235);
    CHECK(a0.kind == Act::kNone, "first waiting frame pressed");
    Act a1 = r.Step(true, 2, 50235);
    CHECK(a1.kind == Act::kPress && a1.buttons == 0x1000, "second waiting frame: no press of A (kind %d)", int(a1.kind));
    for (uint32_t i = 1; i < kHoldFrames; ++i) CHECK(r.Step(true, 2, 50235).kind == Act::kNone, "press released early at +%u", i);
    Act rel = r.Step(true, 3, 50235);
    CHECK(rel.kind == Act::kRelease && rel.buttons == 0x1000, "no release after the hold");
    CHECK(r.logs.empty(), "logged before the box closed: %s", r.logs.empty() ? "" : r.logs[0].c_str());
    r.Step(true, 5, 50235);
    CHECK(r.logs.size() == 1 && r.logs[0].find("boot: box 50235 answered A (missing DLC) after 1 press(es)") == 0, "log: %s",
          r.logs.empty() ? "(none)" : r.logs[0].c_str());
    CHECK(r.presses == 1 && r.releases == 1, "presses %d releases %d", r.presses, r.releases);
    // the same id again later is answered again
    r.Step(true, 2, 50235);
    r.Step(true, 2, 50235);
    CHECK(r.presses == 2, "a second box of the same id was not answered (%d presses)", r.presses);
  }
  // 2. a box the table does not hold: logged once, never pressed (the storage notice's 50017 is answered by the route's own press line).
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", "missing DLC"));
    if (g_plant == "any_id") r.a.Add(Row(50017, 0x1000, "A", "planted"));
    for (int i = 0; i < 40; ++i) r.Step(true, 2, 50017);
    CHECK(r.presses == 0, "an unlisted box was pressed (%d)", r.presses);
    CHECK(r.logs.size() == 1 && r.logs[0].find("boot: box 50017 met, not in the answer table") == 0, "unlisted log: %zu lines", r.logs.size());
  }
  // 3. the script's own press (pad not idle): the answer waits until the pad has been idle kSeenFrames reads in a row, then goes.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", ""));
    r.pad_idle = false;
    for (int i = 0; i < 10; ++i) r.Step(true, 2, 50235);
    CHECK(r.presses == 0, "pressed over the script's own press");
    r.pad_idle = true;
    r.Step(true, 2, 50235);
    CHECK(r.presses == 0, "pressed on the first idle read (the script's release may not have reached the game yet)");
    r.Step(true, 2, 50235);
    CHECK(r.presses == 1, "no press once the pad was idle");
  }
  // 4. a box that does not close: pressed again after the gap, kMaxPresses in all, then one warning and no more.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", ""));
    for (int i = 0; i < 3000; ++i) r.Step(true, 2, 50235);
    const int cap = g_plant == "no_retry_cap" ? 1000000 : int(kMaxPresses);
    CHECK(r.presses == cap, "presses %d (want %d)", r.presses, cap);
    CHECK(r.warns == 1, "warnings %d", r.warns);
  }
  // 5. an unreadable box (null pointer) is never pressed.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", ""));
    for (int i = 0; i < 20; ++i) r.Step(false, 2, 50235);
    CHECK(r.presses == 0, "pressed an unreadable box");
  }
  // 6. a box that closes during the hold: the release still comes, and the log says it was answered.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", "x"));
    r.Step(true, 2, 50235);
    r.Step(true, 2, 50235);
    for (int i = 0; i < int(kHoldFrames) + 2; ++i) r.Step(true, 5, 50235);
    CHECK(r.releases == 1, "release after an early close: %d", r.releases);
    CHECK(r.logs.size() == 1, "log after an early close: %zu", r.logs.size());
  }
  // 7. a repeated id replaces its row.
  {
    Run r;
    r.a.Add(Row(50235, 0x1000, "A", "old"));
    r.a.Add(Row(50235, 0x2000, "B", "new"));
    r.Step(true, 2, 50235);
    CHECK(r.Step(true, 2, 50235).buttons == 0x2000, "the repeated row did not replace");
  }
  // 8. DATA SAFETY (S111 FOREIGNSAVE): box 50331 "The Custom Superstar save data is either damaged or missing. Do you wish to remove this
  //    unusable data by overwriting the save data?" is kind 2 (YES / NO). Its job reads the answer from the cursor (sub_8291B110 state 6:
  //    sub_82920860 = cursor ^ 1); YES goes on to the save write. A planted `answer_box 50331 A` with the cursor on YES is refused: never a
  //    press, one warning, and the box is left for the route.
  {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{true, 2, 0};  // kind 2, cursor on YES
    for (int i = 0; i < 200; ++i) r.Step(true, 2, 50331);
    CHECK(r.presses == 0, "a YES / NO box with the cursor on YES was pressed (%d)", r.presses);
    CHECK(r.warns == 1 && !r.logs.empty() && r.logs[0].find("boot: box 50331") == 0 && r.logs[0].find("not answered") != std::string::npos,
          "refusal: %d warning(s), log %s", r.warns, r.logs.empty() ? "(none)" : r.logs[0].c_str());
    Run r3;  // kind 3 (the timed YES / NO) the same
    r3.a.Add(Row(50331, 0x1000, "A", "planted"));
    r3.choice = Choice{true, 3, 0};
    for (int i = 0; i < 200; ++i) r3.Step(true, 2, 50331);
    CHECK(r3.presses == 0, "a kind-3 box with the cursor on YES was pressed (%d)", r3.presses);
  }
  // 9. the same box with the cursor on NO (its default): A answers NO (the job writes nothing); one press.
  {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{true, 2, 1};
    r.Step(true, 2, 50331);
    r.Step(true, 2, 50331);
    CHECK(r.presses == 1, "a YES / NO box with the cursor on NO was not answered with A (%d)", r.presses);
  }
  // 10. on a YES / NO box only A or B alone: a direction in the mask could move the cursor to YES in the same read; LEFT alone moves it.
  for (uint16_t b : {uint16_t(0x1004), uint16_t(0x0004), uint16_t(0x1008), uint16_t(0x3000)}) {
    Run r;
    r.a.Add(Row(50331, b, "X", "planted"));
    r.choice = Choice{true, 2, 1};
    for (int i = 0; i < 100; ++i) r.Step(true, 2, 50331);
    CHECK(r.presses == 0, "mask 0x%04X pressed on a YES / NO box (%d)", unsigned(b), r.presses);
  }
  // 11. a list box (kind 4 / 5): the answer is a row the table cannot name: refused. An unknown kind: refused.
  for (uint32_t k : {4u, 5u, 9u}) {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{true, k, 1};
    for (int i = 0; i < 100; ++i) r.Step(true, 2, 50331);
    CHECK(r.presses == 0, "kind %u pressed (%d)", k, r.presses);
  }
  // 12. the kind / cursor could not be read: refused.
  {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{false, 2, 1};
    for (int i = 0; i < 100; ++i) r.Step(true, 2, 50331);
    CHECK(r.presses == 0, "pressed with the kind / cursor unread (%d)", r.presses);
  }
  // 13. the cursor goes to YES after the first press (the route moved it): no retry press, one warning.
  {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{true, 2, 1};
    r.Step(true, 2, 50331);
    r.Step(true, 2, 50331);
    CHECK(r.presses == 1, "first press (%d)", r.presses);
    r.choice = Choice{true, 2, 0};
    for (int i = 0; i < 400; ++i) r.Step(true, 2, 50331);
    CHECK(r.presses == 1, "a retry pressed with the cursor on YES (%d)", r.presses);
    CHECK(r.warns == 1, "warnings %d", r.warns);
  }
  // 14. a cursor on YES while the route's own press is held is not judged yet (the route is driving the box); once the pad is idle the
  //     refusal comes, once; the box closing and coming back with the cursor on NO is answered (the refusal is per appearance).
  {
    Run r;
    r.a.Add(Row(50331, 0x1000, "A", "planted"));
    r.choice = Choice{true, 2, 0};
    r.pad_idle = false;
    for (int i = 0; i < 20; ++i) r.Step(true, 2, 50331);
    CHECK(r.warns == 0 && r.presses == 0, "judged while the route's press was held (%d warnings, %d presses)", r.warns, r.presses);
    r.pad_idle = true;
    for (int i = 0; i < 20; ++i) r.Step(true, 2, 50331);
    CHECK(r.warns == 1 && r.presses == 0, "refusal once the pad was idle: %d warnings, %d presses", r.warns, r.presses);
    r.Step(true, 5, 0);
    r.choice = Choice{true, 2, 1};
    r.Step(true, 2, 50331);
    r.Step(true, 2, 50331);
    CHECK(r.presses == 1, "the next appearance with the cursor on NO was not answered (%d)", r.presses);
  }
  if (!g_plant.empty()) {
    std::printf("plant %s: %d check(s) failed (%s)\n", g_plant.c_str(), g_fail, g_fail ? "SEEN" : "MISSED");
    return g_fail ? 0 : 1;
  }
  std::printf("box_answer_unit: %s\n", g_fail ? "FAIL" : "all pass");
  return g_fail ? 1 : 0;
}
