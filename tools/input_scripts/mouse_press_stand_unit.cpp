// S114 SCRIPTSTAND / ARMWORD: unit for src/mouse_press_stand.h (the input script's stand-down at the press sink, src/mouse_press.h
// OnFill; the armed mixin and its source in ONE word). Pure: no game, no window.
//   mouse_press_stand_unit                 every case on the real rule (exit 0 = all pass), then each planted twin, which must FAIL:
//                                          `no_sink` (the code before SCRIPTSTAND: the sink steps whatever is armed; the guard lived in
//                                          some steps only), `event_only` (an arm made inside a fill takes the delivering thread's
//                                          event source, which the game thread never has: a script's continued walk is dropped),
//                                          `mixin_only` (the drop compares the mixin, not the whole word: a script's arm of the same
//                                          mixin written during the drop is lost), `stamp` (the source in a stamp written before the
//                                          word, the SCRIPTSTAND landing's form: a fill that read the OS word sees a half-written
//                                          script arm's source and steps the OS leftover), `live_os` (mouse_press::Live without the
//                                          source: an OS arm the script's fill will drop still reads as pending, so a family that
//                                          lets a pending action win refuses the script's own event until that fill), `no_serial`
//                                          (S114 ARMSERIAL: the word without its serial, the ARMWORD form: an arm identical to the
//                                          word a step read, stored before the sink's done-clear, is cleared with it)
//   mouse_press_stand_unit --plant NAME    only that twin; exit 0 only when the cases SEE it (a case fails)
// check-args:
// Production order driven: Arm (UI thread, mouse_press::Arm: step, then the word last, mouse_press_stand::Publish) -> OnFill (game
// thread: one load of the word, the mixin / pad tests, then StandDown on that word before the step; a done step clears the word only
// while it is still that word, serial included).
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

#include "../../src/mouse_press_stand.h"

namespace ps = wwe2k14::mouse_press_stand;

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

// The sink's armed word (mouse_press::Pending::word); `stamp` only for the planted separate-stamp form.
struct Sink {
  std::atomic<uint64_t> word{0};
  std::atomic<bool> stamp{false};
};
static uint32_t Mixin(const Sink& k) { return ps::MixinOf(k.word.load()); }

using Mid = std::function<void()>;
// A rule = how an arm records its source (begin: before the word; end: the word), the fill's stand-down on the word it read, and
// whether a running script's fill drops what is armed (mouse_press::Live reports such an arm as not live).
struct Rule {
  std::function<bool(bool event_scripted, bool in_fill, Sink&)> source;
  std::function<void(Sink&, bool scripted)> begin;
  std::function<void(Sink&, uint32_t m, bool scripted)> end;
  std::function<bool(Sink&, uint64_t seen, bool busy, const Mid& mid)> stand;
  std::function<bool(Sink&, bool busy)> drops;
};
static Rule Real() {
  return {[](bool e, bool f, Sink& k) { return ps::SourceFor(e, f, k.word.load()); }, [](Sink&, bool) {},
          [](Sink& k, uint32_t m, bool s) { ps::Publish(k.word, m, [s](uint64_t) { return s; }); },
          [](Sink& k, uint64_t seen, bool busy, const Mid& mid) { return ps::StandDown(k.word, seen, busy, mid); },
          [](Sink& k, bool busy) { return ps::Drops(k.word.load(), busy); }};
}
static Rule NoSink() {  // before SCRIPTSTAND: the sink itself never stands down
  Rule r = Real();
  r.source = [](bool e, bool, Sink&) { return e; };
  r.stand = [](Sink&, uint64_t, bool, const Mid& mid) {
    mid();
    return false;
  };
  r.drops = [](Sink&, bool) { return false; };
  return r;
}
static Rule EventOnly() {  // an arm inside a fill takes the event source (false on the game thread)
  Rule r = Real();
  r.source = [](bool e, bool, Sink&) { return e; };
  return r;
}
static Rule MixinOnly() {  // the drop clears whatever word holds the same mixin
  Rule r = Real();
  r.stand = [](Sink& k, uint64_t seen, bool busy, const Mid& mid) {
    if (!ps::Drops(seen, busy)) return false;
    mid();
    uint64_t cur = k.word.load();
    while (ps::MixinOf(cur) == ps::MixinOf(seen) && !k.word.compare_exchange_weak(cur, ps::Cleared(cur))) {
    }
    return true;
  };
  return r;
}
static Rule Stamp() {  // the source in a stamp written before the word; the fill reads the word, then the stamp
  Rule r = Real();
  r.source = [](bool e, bool f, Sink& k) { return f ? k.stamp.load() : e; };
  r.begin = [](Sink& k, bool s) { k.stamp.store(s); };
  r.end = [](Sink& k, uint32_t m, bool) { ps::Publish(k.word, m, [](uint64_t) { return false; }); };
  r.stand = [](Sink& k, uint64_t seen, bool busy, const Mid& mid) {
    mid();
    if (!busy || k.stamp.load()) return false;
    ps::ClearIf(k.word, seen);
    return true;
  };
  r.drops = [](Sink& k, bool busy) { return busy && !k.stamp.load(); };
  return r;
}
static Rule LiveOs() {  // Live never asks the source: an OS arm a script's fill will drop reads as pending
  Rule r = Real();
  r.drops = [](Sink&, bool) { return false; };
  return r;
}
static Rule NoSerial() {  // S114 ARMSERIAL: the ARMWORD word, the mixin and the source only (two identical arms store the same word)
  Rule r = Real();
  r.end = [](Sink& k, uint32_t m, bool s) { k.word.store(ps::Pack(m, s, 0)); };
  return r;
}

// mouse_press::Arm's order: the step, then the word (mixin + source) last.
static void Arm(const Rule& r, Sink& k, uint32_t m, bool event_scripted, bool in_fill = false) {
  const bool s = r.source(event_scripted, in_fill, k);
  r.begin(k, s);
  r.end(k, m, s);
}
// The fill of m: one load of the word, then the stand-down on it. True = the step runs this fill.
static bool Steps(const Rule& r, Sink& k, uint32_t m, bool busy, const Mid& mid = [] {}) {
  const uint64_t seen = k.word.load();
  if (ps::MixinOf(seen) != m) return false;
  return !r.stand(k, seen, busy, mid);
}

static void Cases(const Rule& r, const char* label) {
  const uint32_t M = 0x40001000u, M2 = 0x40002000u;
  {  // no script: what the OS mouse armed walks
    Sink k;
    Arm(r, k, M, false);
    CHECK(Steps(r, k, M, false) && Mixin(k) == M, "%s: no script, an OS arm steps", label);
  }
  {  // the reported case: the OS mouse armed a walk, then a script starts: the sink drops it before its step
    Sink k;
    Arm(r, k, M, false);
    CHECK(!Steps(r, k, M, true), "%s: an OS arm made before the script does not step while the script runs", label);
    CHECK(Mixin(k) == 0, "%s: ... and is dropped (it never steps on a later visit)", label);
  }
  {  // the script's own event armed it: it walks
    Sink k;
    Arm(r, k, M, true);
    CHECK(Steps(r, k, M, true) && Mixin(k) == M, "%s: a scripted arm steps while the script runs", label);
  }
  {  // a step arms the next action inside the fill (the editor's palette A): it continues the script's walk
    Sink k;
    Arm(r, k, M, true);
    Arm(r, k, M2, false, true);
    CHECK(Steps(r, k, M2, true), "%s: an arm inside a fill continues a scripted walk", label);
  }
  {  // ... and continues an OS walk as the OS's
    Sink k;
    Arm(r, k, M, false);
    Arm(r, k, M2, false, true);
    CHECK(!Steps(r, k, M2, true) && Mixin(k) == 0, "%s: an arm inside a fill continues an OS walk: dropped in a script", label);
  }
  {  // a cleared word (a done step) keeps its source: a later arm inside a fill still continues the script's
    Sink k;
    Arm(r, k, M, true);
    ps::ClearIf(k.word, k.word.load());
    CHECK(Mixin(k) == 0, "%s: the done step's clear leaves nothing armed", label);
    Arm(r, k, M2, false, true);
    CHECK(Steps(r, k, M2, true), "%s: an arm inside a fill after the clear continues the scripted source", label);
  }
  {  // the script's arm of the same mixin lands between the fill's read and its drop: it stands
    Sink k;
    Arm(r, k, M, false);
    const bool stepped = Steps(r, k, M, true, [&] { Arm(r, k, M, true); });
    CHECK(!stepped, "%s: the fill that read the OS arm does not step", label);
    CHECK(Mixin(k) == M && ps::ScriptedOf(k.word.load()), "%s: the script's arm of the same mixin written inside the drop is kept",
          label);
    CHECK(Steps(r, k, M, true), "%s: ... and steps at the next fill", label);
  }
  {  // the script's arm of another mixin lands inside the drop: it stands
    Sink k;
    Arm(r, k, M, false);
    Steps(r, k, M, true, [&] { Arm(r, k, M2, true); });
    CHECK(Mixin(k) == M2 && Steps(r, k, M2, true), "%s: a scripted arm of another mixin inside the drop stands", label);
  }
  {  // a script's arm half-written (whatever it stores before the word) while the fill holds the OS word: the OS word never steps
    Sink k;
    Arm(r, k, M, false);
    const bool stepped = Steps(r, k, M, true, [&] { r.begin(k, true); });
    CHECK(!stepped, "%s: a half-written script arm does not let the OS word it replaces step", label);
    r.end(k, M2, true);
    CHECK(Mixin(k) == M2 && Steps(r, k, M2, true), "%s: ... and the script's arm, once written, stands and steps", label);
  }
  {  // S114 SCRIPTSTAND review: an OS arm still pending when a script starts is not live for the script's events (a family that lets a
     // pending action win, e.g. frontend_sdk CtlWheel re-arming only when nothing is live, arms the script's own event at once); a
     // script's arm, and any arm with no script running, is
    Sink k;
    Arm(r, k, M, false);
    CHECK(r.drops(k, true), "%s: an OS arm reads as dropped (not live) while a script runs", label);
    CHECK(!r.drops(k, false), "%s: ... and as pending with no script", label);
    Arm(r, k, M, true);
    CHECK(!r.drops(k, true), "%s: a scripted arm reads as pending while the script runs", label);
  }
  {  // S114 ARMSERIAL: a step read the word and returned done; before the sink's done-clear the mouse arms the SAME mixin with the
     // same source (a drag's last re-aim, a picker request, a wheel notch): that arm stands and steps at the next fill
    Sink k;
    Arm(r, k, M, false);
    const uint64_t seen = k.word.load();  // OnFill's one load
    Arm(r, k, M, false);                  // the identical arm, after the step's return
    ps::ClearIf(k.word, seen);            // OnFill: `if (done) ClearIf(p.word, w)`
    CHECK(Mixin(k) == M, "%s: an identical arm stored between the step's read and the done-clear survives the clear", label);
    CHECK(Steps(r, k, M, false), "%s: ... and steps at the next fill", label);
    const uint64_t again = k.word.load();
    ps::ClearIf(k.word, again);
    CHECK(Mixin(k) == 0, "%s: ... and the done-clear of the word read still clears it", label);
  }
  {  // the expiry (OnFill's other clear of the word it read): an identical scripted arm stored since stands
    Sink k;
    Arm(r, k, M, true);
    const uint64_t seen = k.word.load();
    Arm(r, k, M, true);
    ps::ClearIf(k.word, seen);
    CHECK(Mixin(k) == M && ps::ScriptedOf(k.word.load()), "%s: an identical scripted arm survives the expiry clear of the word read",
          label);
  }
  {  // after the script: the OS mouse arms again and walks (the source is per arm, no switch left behind)
    Sink k;
    Arm(r, k, M, true);
    Arm(r, k, M, false);
    CHECK(Steps(r, k, M, false), "%s: an OS arm after the script steps", label);
    CHECK(!Steps(r, k, M, true), "%s: ... and is held by a later script", label);
  }
}

static int Run(const Rule& r, const char* label) {
  g_fail = 0;
  Cases(r, label);
  return g_fail;
}

int main(int argc, char** argv) {
  struct Plant {
    const char* name;
    Rule (*make)();
  };
  const Plant plants[] = {
      {"no_sink", &NoSink},  {"event_only", &EventOnly}, {"mixin_only", &MixinOnly},
      {"stamp", &Stamp},      {"live_os", &LiveOs},       {"no_serial", &NoSerial}};
  if (argc == 3 && std::string(argv[1]) == "--plant") {
    for (const Plant& p : plants) {
      if (p.name != std::string(argv[2])) continue;
      const int f = Run(p.make(), p.name);
      std::printf("mouse_press_stand_unit --plant %s: %s (%d case(s) failed)\n", p.name, f ? "SEEN" : "NOT SEEN", f);
      return f ? 0 : 1;
    }
    std::printf("unknown plant %s\n", argv[2]);
    return 2;
  }
  const int real = Run(Real(), "real");
  int unseen = 0;
  for (const Plant& p : plants) {
    std::printf("-- planted %s (its failures are expected):\n", p.name);
    const int f = Run(p.make(), p.name);
    std::printf("planted %s: %s (%d case(s) failed)\n", p.name, f ? "SEEN" : "NOT SEEN", f);
    unseen += f ? 0 : 1;
  }
  std::printf("mouse_press_stand_unit: %s\n", real || unseen ? "FAIL" : "all pass");
  return real || unseen ? 1 : 0;
}
