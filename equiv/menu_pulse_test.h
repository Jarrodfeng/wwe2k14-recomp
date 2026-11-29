// S111 MC_PULSE, Q12.4 (docs\research\s111\MENUS100_INV.md, docs\research\s111\MC_PULSE.md): the selected-row pulse colour of the in-match
// menus. The menu ctor fills a 3-entry ramp (sub_823BB5D8: R 0x8200C044..0x8200C048, G 0..0x8200C040, B 0..0x8200C03C, 60 steps, limit 0)
// and the row draw steps it once per frame (sub_823BBD10) before it paints the selected row with the three current values. Included by
// equiv_tests.cpp (menus100_tests.h) inside namespace equiv; not a header of its own.
//
// Ours = a MODEL of the note's rule (nothing of ours draws the pulse; the game's own code does): per entry 0..count-1 (count signed; none
// when <= 0), an entry with limit (+24) > 0 and cycles (+20) >= limit is left alone; else d = f32(step x dt) (fmuls) and, direction (+28) 0:
// cur += d (fadds), at cur >= end (not below it) cur = end and the direction turns to 1; direction 1: cur -= d, at cur <= start (not above
// it) cur = start, the direction turns to 0 and cycles += 1. dt = [0x8392DC74]. The entry's init (step = f32(f32(end - start) / steps):
// fsubs, fdivs) is done here for both sides alike: it is an input, not under test.
namespace pulse {

constexpr uint32_t kDt = 0x8392DC74;
constexpr int kEntries = 3;
inline float C(uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }
// The image's words (q words 0x8200C03C 4): 42/255, 234/255, 10/255, 6/255; the G / B start is [0x8218B8CC] = 0.
const float kLo[kEntries] = {C(0x3E28A8A9), 0.0f, 0.0f};
const float kHi[kEntries] = {C(0x3F6AEAEB), C(0x3D20A0A1), C(0x3CC0C0C1)};

std::string E(int k, const char* f) { return "e" + std::to_string(k) + "." + f; }

std::vector<Field> Fields() {
  std::vector<Field> f;
  f.push_back(IntField("frames", 0, 400, 60, {1, 59, 60, 61, 119, 120, 121, 240}));
  f.push_back(FloatField("[0x8392DC74]", 0, 3, 1, {1, 2, 2.4, 1.2}));
  f.push_back(IntField("[in_r3+4]", -1, 3, 3, {0, 1}));
  for (int k = 0; k < kEntries; ++k) {
    f.push_back(FloatField(E(k, "lo"), -1, 1, double(kLo[k])));   // no hint at 0: its +-1 ulp neighbours are denormals (flush rules not under test)
    f.push_back(FloatField(E(k, "hi"), -1, 1.5, double(kHi[k]), {1}));
    f.push_back(IntField(E(k, "steps"), 1, 120, 60, {1}));
    f.push_back(IntField(E(k, "lim"), -1, 3, 0, {0, 1}));
    f.push_back(IntField(E(k, "cnt"), 0, 4, 0, {0, 1}));
    f.push_back(IntField(E(k, "dir"), 0, 1, 0));
  }
  return f;
}

struct Entry {
  float lo, hi, cur, step;
  int32_t steps, cnt, lim, dir;
};
struct In {
  int frames;
  float dt;
  int32_t count;
  Entry e[kEntries];
};
In Read(const Test& t, const Case& c) {
  In p;
  p.frames = int(t.I(c, "frames")), p.dt = t.F(c, "[0x8392DC74]"), p.count = int32_t(t.I(c, "[in_r3+4]"));
  for (int k = 0; k < kEntries; ++k) {
    Entry& e = p.e[k];
    e.lo = t.F(c, E(k, "lo")), e.hi = t.F(c, E(k, "hi")), e.steps = int32_t(t.I(c, E(k, "steps")));
    const float span = e.hi - e.lo;           // fsubs
    e.step = span / float(e.steps), e.cur = e.lo;   // fdivs; the init leaves the current value at the start
    e.cnt = int32_t(t.I(c, E(k, "cnt"))), e.lim = int32_t(t.I(c, E(k, "lim"))), e.dir = int32_t(t.I(c, E(k, "dir")));
  }
  return p;
}
void Emit(const In& p, Out& out) {
  for (int k = 0; k < kEntries; ++k) {
    out[E(k, "cur")] = F32Text(p.e[k].cur), out[E(k, "cnt")] = IntText(p.e[k].cnt), out[E(k, "dir")] = IntText(p.e[k].dir);
  }
}

int Game(const Test& t, const Case& c, Out& out, std::string&) {
  In p = Read(t, c);
  const uint32_t box = H->scratch(16, 16), arr = H->scratch(32 * kEntries, 16);
  std::memset(G(box), 0, 16), std::memset(G(arr), 0, 32 * kEntries);
  W32(box, arr), W32(box + 4, uint32_t(p.count));
  for (int k = 0; k < kEntries; ++k) {
    const Entry& e = p.e[k];
    const uint32_t a = arr + 32 * uint32_t(k);
    WF(a + 0, e.lo), WF(a + 4, e.hi), WF(a + 8, e.cur), WF(a + 12, e.step);
    W32(a + 16, uint32_t(e.steps)), W32(a + 20, uint32_t(e.cnt)), W32(a + 24, uint32_t(e.lim)), W32(a + 28, uint32_t(e.dir));
  }
  WF(kDt, p.dt);
  for (int n = 0; n < p.frames; ++n) {
    H->set_gpr(3, box);
    const int rc = H->call(t.target);
    if (rc != 1) return rc;
  }
  for (int k = 0; k < kEntries; ++k) {
    const uint32_t a = arr + 32 * uint32_t(k);
    p.e[k].cur = RF(a + 8), p.e[k].cnt = int32_t(R32(a + 20)), p.e[k].dir = int32_t(R32(a + 28));
  }
  Emit(p, out);
  return 1;
}

// One frame of the rule. `clamp` false = the planted twin (turns but keeps the overshoot).
void Step(In& p, bool clamp) {
  for (int k = 0; k < p.count && k < kEntries; ++k) {
    Entry& e = p.e[k];
    if (e.lim > 0 && e.cnt >= e.lim) continue;
    const float d = e.step * p.dt;   // fmuls
    if (e.dir == 0) {
      e.cur = e.cur + d;   // fadds
      if (!(e.cur < e.hi)) {
        if (clamp) e.cur = e.hi;
        e.dir = 1;
      }
    } else {
      e.cur = e.cur - d;   // fsubs
      if (!(e.cur > e.lo)) {
        if (clamp) e.cur = e.lo;
        e.dir = 0, e.cnt += 1;
      }
    }
  }
}
void Model(const Test& t, const Case& c, Out& out, bool clamp) {
  In p = Read(t, c);
  for (int n = 0; n < p.frames; ++n) Step(p, clamp);
  Emit(p, out);
}
void Ours(const Test& t, const Case& c, Out& out) { Model(t, c, out, true); }
void OursTwinNoClamp(const Test& t, const Case& c, Out& out) { Model(t, c, out, false); }

}  // namespace pulse
