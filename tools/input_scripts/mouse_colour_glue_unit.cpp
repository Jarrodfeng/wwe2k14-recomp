// S111 WIRE: unit for src/mouse_colour_calls.h (the colour square's Act -> call ORDER and the open step's presses).
// Pure: a fake guest (words in a map, calls recorded), no game, no SDK.
//   mouse_colour_glue_unit                 run every case (exit 0 = all pass)
//   mouse_colour_glue_unit --plant NAME    a planted twin; the checks must SEE it, so it exits 1 (prove: expect-fail):
//     skip44        the slot 44 call is skipped (the CAS circle would stay where the remapping slot 46 put it)
//     flag_first    page+1484 is written before the slot calls (the update would consume it before the axes)
//     axis_swap     axis 1 is set before axis 0
//     pad_loses     the open step presses when the player's own press is in the word
//     open_walks    the open step does not stop when the mode is already open (a second A would commit)
//     any_target    the slot calls are made whatever function the page's vtable words name (an unknown one would be called)
//     host_page     the CAS colour page is read from the host's page [H+948] (it is the item page there: no colour square on CAS)
//     strip_walks   the open step does not see an open strip / palette (it walks rows the game snaps back; S111 FIXCOLOUR2)
//     second_b      the open step presses B again when the strip still reads open (a B with nothing open leaves the page)
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/mouse_colour_calls.h"

namespace cc = wwe2k14::mouse_colour_calls;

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

static std::string g_plant;

constexpr uint32_t kThreadsPage = 0x40000000, kCasPage = 0x40010000, kVt = 0x50000000, kOddPage = 0x40020000, kOddVt = 0x50002000;
// The functions the colour vtables' words hold (q vtable 0x821BAB40 / 0x821C0E20 / 0x821C20A0 --slot 44 / 46).
constexpr uint32_t kSetThreads = 0x833B57C0, kSetBase = 0x833D3B50, kPlace = 0x833D4150;

struct Call {
  uint32_t fn, a, b, c;
};
struct Fake {
  std::map<uint32_t, uint32_t> w;
  std::vector<Call> calls;
  std::vector<uint32_t> writes;  // the addresses written, with the call count at the time
  std::vector<size_t> write_at;
  uint32_t Rd(uint32_t a) const {
    const auto it = w.find(a);
    return it == w.end() ? 0 : it->second;
  }
  void Wr(uint32_t a, uint32_t v) {
    w[a] = v;
    writes.push_back(a);
    write_at.push_back(calls.size());
  }
  void Call(uint32_t fn, uint32_t a, uint32_t b, uint32_t c) {
    if (g_plant == "skip44" && fn == kPlace) return;
    calls.push_back({fn, a, b, c});
  }
};

static void Setup(Fake& f) {
  f.w[kThreadsPage] = kVt;
  f.w[kVt + cc::kSlot46] = kSetThreads;
  f.w[kVt + cc::kSlot44] = kPlace;
  f.w[kCasPage] = cc::kCasA;
  f.w[cc::kCasA + 0] = 0;  // (not a vtable here: the CAS page's own vtable words are read through it)
}

// The production order, or the planted twin of it.
static void Set(Fake& f, uint32_t page, int32_t vx, int32_t vy, uint32_t vt) {
  if (g_plant == "flag_first" && cc::IsCas(vt)) f.Wr(page + cc::kCasPreview, 1);
  if (g_plant == "axis_swap") {
    f.Call(f.Rd(vt + cc::kSlot46), page, 1, uint32_t(vy));
    f.Call(f.Rd(vt + cc::kSlot46), page, 0, uint32_t(vx));
    f.Call(f.Rd(vt + cc::kSlot44), page, 0, 0);
    if (cc::IsCas(vt) && g_plant != "flag_first") f.Wr(page + cc::kCasPreview, 1);
    return;
  }
  if (g_plant == "any_target") {  // production body without its known-function test
    f.Call(f.Rd(vt + cc::kSlot46), page, 0, uint32_t(vx));
    f.Call(f.Rd(vt + cc::kSlot46), page, 1, uint32_t(vy));
    f.Call(f.Rd(vt + cc::kSlot44), page, 0, 0);
    if (cc::IsCas(vt)) f.Wr(page + cc::kCasPreview, 1);
    return;
  }
  if (g_plant == "flag_first") {  // production body without its own flag write
    f.Call(f.Rd(vt + cc::kSlot46), page, 0, uint32_t(vx));
    f.Call(f.Rd(vt + cc::kSlot46), page, 1, uint32_t(vy));
    f.Call(f.Rd(vt + cc::kSlot44), page, 0, 0);
    return;
  }
  cc::SetAxes(f, page, vx, vy);
}

static void Threads() {
  Fake f;
  Setup(f);
  Set(f, kThreadsPage, 100, 50, kVt);
  CHECK(f.calls.size() == 3, "threads: three calls (%zu)", f.calls.size());
  if (f.calls.size() == 3) {
    CHECK(f.calls[0].fn == kSetThreads && f.calls[0].b == 0 && f.calls[0].c == 100, "slot 46 axis 0 first");
    CHECK(f.calls[1].fn == kSetThreads && f.calls[1].b == 1 && f.calls[1].c == 50, "slot 46 axis 1 second");
    CHECK(f.calls[2].fn == kPlace && f.calls[2].a == kThreadsPage, "slot 44 last");
  }
  CHECK(f.writes.empty(), "threads: no page+1484 write");
}
static void Cas() {
  Fake f;
  Setup(f);
  // a CAS page: its vtable word is the CAS class id (0x821C0E20); the slots hang off that address
  f.w[cc::kCasA + cc::kSlot46] = kSetBase;
  f.w[cc::kCasA + cc::kSlot44] = kPlace;
  Set(f, kCasPage, 255, 0, cc::kCasA);
  CHECK(f.calls.size() == 3, "cas: three calls (%zu)", f.calls.size());
  if (f.calls.size() == 3) {
    CHECK(f.calls[0].b == 0 && f.calls[1].b == 1, "cas: axis 0 then axis 1");
    CHECK(f.calls[0].fn == kSetBase && f.calls[1].fn == kSetBase, "cas: the base setter");
    CHECK(f.calls[2].fn == kPlace, "cas: slot 44 after both slot 46 calls");
  }
  CHECK(f.writes.size() == 1 && f.writes[0] == kCasPage + cc::kCasPreview && f.w[kCasPage + cc::kCasPreview] == 1, "cas: page+1484 = 1");
  CHECK(f.write_at.size() == 1 && f.write_at[0] == f.calls.size(), "cas: page+1484 after every call");
}

// A page whose vtable words name no known setter / placer: no guest call is made at all (a wrong indirect call crashes the game).
static void Unknown() {
  Fake f;
  Setup(f);
  f.w[kOddPage] = kOddVt;
  f.w[kOddVt + cc::kSlot46] = 0x82001234;
  f.w[kOddVt + cc::kSlot44] = kPlace;
  Set(f, kOddPage, 1, 2, kOddVt);
  CHECK(f.calls.empty() && f.writes.empty(), "unknown slot 46 function: no call (%zu)", f.calls.size());
  Fake g;
  Setup(g);
  g.w[kVt + cc::kSlot44] = 0x82005678;  // the setter is known, the placer is not
  Set(g, kThreadsPage, 1, 2, kVt);
  CHECK(g.calls.empty(), "unknown slot 44 function: no call (%zu)", g.calls.size());
}

static uint32_t Open(Fake& f, uint32_t mixin, int& moves, bool& done) {
  if (g_plant == "pad_loses") {
    const uint32_t keep = f.Rd(mixin + cc::kPressWord);
    f.w[mixin + cc::kPressWord] = 0;
    const uint32_t r = cc::OpenBits([&](uint32_t a) { return f.Rd(a); }, mixin, moves, done);
    f.w[mixin + cc::kPressWord] = keep;
    return r;
  }
  if (g_plant == "open_walks") {
    const uint32_t keep = f.Rd(mixin - cc::kPageMixin + cc::kModeField);
    f.w[mixin - cc::kPageMixin + cc::kModeField] = 0;
    const uint32_t r = cc::OpenBits([&](uint32_t a) { return f.Rd(a); }, mixin, moves, done);
    f.w[mixin - cc::kPageMixin + cc::kModeField] = keep;
    return r;
  }
  if (g_plant == "strip_walks") {
    const uint32_t page = mixin - cc::kPageMixin, a = f.Rd(page + cc::kModePreset), b = f.Rd(page + cc::kModePalette),
                   c = f.Rd(page + cc::kModeThird);
    f.w[page + cc::kModePreset] = 0, f.w[page + cc::kModePalette] = 0, f.w[page + cc::kModeThird] = 0;
    const uint32_t r = cc::OpenBits([&](uint32_t x) { return f.Rd(x); }, mixin, moves, done);
    f.w[page + cc::kModePreset] = a, f.w[page + cc::kModePalette] = b, f.w[page + cc::kModeThird] = c;
    return r;
  }
  if (g_plant == "second_b") {
    int none = 0;
    return cc::OpenBits([&](uint32_t a) { return f.Rd(a); }, mixin, none, done);
  }
  return cc::OpenBits([&](uint32_t a) { return f.Rd(a); }, mixin, moves, done);
}

static void OpenStep() {
  const uint32_t page = kThreadsPage, mixin = page + cc::kPageMixin;
  Fake f;
  f.w[page + cc::kRowCount] = 5;
  for (uint32_t r = 0; r < 5; ++r) f.w[page + cc::kRowKinds + 4 * r] = r == 3 ? 2 : 1;
  int moves = 0;
  bool done = false;
  f.w[page + cc::kRow] = 0;
  CHECK(Open(f, mixin, moves, done) == cc::kDown && !done, "row 0, field row 3: DOWN");
  f.w[page + cc::kRow] = 4;
  done = false;
  CHECK(Open(f, mixin, moves, done) == cc::kUp && !done, "row 4, field row 3: UP");
  f.w[page + cc::kRow] = 3;
  done = false;
  CHECK(Open(f, mixin, moves, done) == cc::kAccept && done, "on the field row: A, done");
  // the player's own press in the word: the pad wins, nothing is pressed
  f.w[page + cc::kRow] = 0;
  f.w[mixin + cc::kPressWord] = cc::kDown;
  done = false;
  CHECK(Open(f, mixin, moves, done) == 0 && done, "the player pressed this tick: no press, done");
  f.w[mixin + cc::kPressWord] = 0;
  // the mode is open already (the pad's A opened it): never another A
  f.w[page + cc::kRow] = 3;
  f.w[page + cc::kModeField] = 1;
  done = false;
  CHECK(Open(f, mixin, moves, done) == 0 && done, "mode already open: nothing pressed, done");
  // no kind-2 row: ends
  f.w[page + cc::kModeField] = 0;
  for (uint32_t r = 0; r < 5; ++r) f.w[page + cc::kRowKinds + 4 * r] = 1;
  done = false;
  CHECK(Open(f, mixin, moves, done) == 0 && done, "no field row: ends");
  // S111 FIXCOLOUR2: a strip / the palette open: ONE B first (the page's B closes it and stays), then the walk; a strip still
  // open after the B ends the step (a second B with nothing open would leave the page).
  for (uint32_t r = 0; r < 5; ++r) f.w[page + cc::kRowKinds + 4 * r] = r == 3 ? 2 : 1;
  for (uint32_t mode : {cc::kModePreset, cc::kModePalette, cc::kModeThird}) {
    int m = 0;
    f.w[page + cc::kRow] = 1;
    f.w[page + mode] = 1;
    done = false;
    CHECK(Open(f, mixin, m, done) == cc::kBack && !done, "mode +%u open: the game's B first", unsigned(mode));
    done = false;
    CHECK(Open(f, mixin, m, done) == 0 && done, "mode +%u still open after the B: ends, no second B", unsigned(mode));
    f.w[page + mode] = 0;
    int m2 = 1;  // the B went and the strip closed: the walk goes on
    done = false;
    CHECK(Open(f, mixin, m2, done) == cc::kDown && !done, "mode +%u closed after the B: DOWN to the field row", unsigned(mode));
  }
  // one A / B press, unless the player pressed
  done = false;
  CHECK(cc::OnePress([&](uint32_t a) { return f.Rd(a); }, mixin, cc::kBack, done) == cc::kBack && done, "revert = the game's B");
  f.w[mixin + cc::kPressWord] = cc::kUp;
  done = false;
  CHECK(cc::OnePress([&](uint32_t a) { return f.Rd(a); }, mixin, cc::kAccept, done) == 0 && done, "the pad wins over the commit's A");
}

// The CAS colour page: the inner panel [C+936] of the container C = overlay A [H+952] (vtable 0x821BE5C0, sub_833DFE98; the panel
// built by slot 16 sub_833DFDC0 -> sub_833DF870 -> factory 0x821BE4BC -> ctor sub_83403D98); [H+948] stays the item page.
static void CasLookup() {
  constexpr uint32_t kH = 0x41000000, kItem = 0x41001000, kContainer = 0x41002000, kPanel = 0x41003000;
  constexpr uint32_t kItemVt = 0x821BBBA0, kSliderVt = 0x821BEE28, kPartsVt = 0x821C08D8;
  Fake f;
  f.w[kH] = cc::kCasHostVtable, f.w[kH + cc::kHostPage] = kItem, f.w[kItem] = kItemVt;
  f.w[kH + cc::kHostOverlayA] = kContainer, f.w[kContainer] = cc::kContainerVtable;
  f.w[kContainer + cc::kContainerPanel] = kPanel, f.w[kPanel] = cc::kCasA;
  const auto rd = [&](uint32_t a) { return f.Rd(a); };
  const auto lookup = [&](uint32_t h) -> uint32_t {
    if (g_plant == "host_page") {  // the twin: the host's own page
      const uint32_t p = h ? f.Rd(h + cc::kHostPage) : 0;
      return p && cc::IsCas(f.Rd(p)) ? p : 0;
    }
    return cc::CasColourPage(rd, h);
  };
  CHECK(lookup(kH) == kPanel, "cas lookup: the container's colour panel (got %08X)", unsigned(lookup(kH)));
  f.w[kPanel] = cc::kCasB;
  CHECK(lookup(kH) == kPanel, "cas lookup: the second CAS colour class too");
  f.w[kPanel] = kPartsVt;
  CHECK(lookup(kH) == 0, "cas lookup: a parts panel in the container is no colour page");
  f.w[kPanel] = cc::kCasA, f.w[kContainer] = kSliderVt;
  CHECK(lookup(kH) == 0, "cas lookup: overlay A is the slider overlay, not the container: none");
  f.w[kContainer] = cc::kContainerVtable, f.w[kH] = 0x82001111;
  CHECK(lookup(kH) == 0, "cas lookup: not the editor host: none");
  f.w[kH] = cc::kCasHostVtable, f.w[kH + cc::kHostOverlayA] = 0;
  CHECK(lookup(kH) == 0 && lookup(0) == 0, "cas lookup: no overlay / no host: none");
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (!std::strcmp(argv[i], "--plant") && i + 1 < argc) g_plant = argv[++i];
  Threads();
  Cas();
  Unknown();
  OpenStep();
  CasLookup();
  std::printf("mouse_colour_glue_unit: %d failed%s%s\n", g_fail, g_plant.empty() ? "" : " (plant ", g_plant.empty() ? "" : (g_plant + ")").c_str());
  return g_fail ? 1 : 0;
}
