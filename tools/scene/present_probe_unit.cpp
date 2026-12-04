// S114 MALIDIAG: the boot picture check's pure rules (src\renderer\present_probe.h): the three-way classification, the switch rule, when to look (the Looker,
// MALIDIAG2), the line and the flag, each case with a planted twin (the same reading with ONE fact changed, which must flip the answer). 0 game runs, no GPU.
//   pwsh -NoProfile -File tools\scene\build_present_probe_unit.ps1 ; .\out\tools\present_probe_unit.exe
//   [--plant no_box|pass_ignored|seen_ignored|threshold_zero|lit_ignored|surface_lost_fails|rows_black_final|late_first|curve_ignored]
// A plant breaks one rule inside the header (present_probe.h g_plant); the unit must then FAIL (the proof runs each with expect-fail).
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/renderer/present_probe.h"

namespace pp = rdr::present_probe;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL  %s\n", what);
}

static pp::Pixel Px(uint8_t r, uint8_t g, uint8_t b, bool read = true) {
  pp::Pixel p;
  p.r = r, p.g = g, p.b = b, p.a = 255, p.read = read;
  return p;
}

// A healthy check: F lit at the centre and in the box, the present twin's centre lit, acquire and present fine.
static pp::Reading Healthy() {
  pp::Reading r;
  r.f_centre = Px(180, 120, 90), r.f_box = Px(12, 40, 200), r.pass = Px(178, 121, 88);
  r.acquired = r.presented = true;
  r.image_index = 2;
  return r;
}
// The Mali case the band-aid is for: F lit, the present twin's centre black.
static pp::Reading BlackTwin() {
  pp::Reading r = Healthy();
  r.pass = Px(0, 0, 0);
  return r;
}
// F black (the boot picture not lit yet, or a real ROWS BLACK).
static pp::Reading BlackF() {
  pp::Reading r = Healthy();
  r.f_centre = Px(0, 0, 0), r.f_box = Px(0, 0, 0), r.pass = Px(0, 0, 0);
  return r;
}

// Display curves (256 x RGBA8, 4 bytes a level, as SceneHost curve_): `scale` 0..255 per channel, entry = level * scale / 255 (255 = the identity).
struct Curve {
  uint8_t t[1024] = {};
  Curve(int r, int g, int b) {
    for (int i = 0; i < 256; ++i) t[i * 4] = uint8_t(i * r / 255), t[i * 4 + 1] = uint8_t(i * g / 255), t[i * 4 + 2] = uint8_t(i * b / 255), t[i * 4 + 3] = uint8_t(i);
  }
};
static const Curve kDark(20, 20, 20);       // the game's brightness ramp turned low: a level-180 F centre shows at 14 (black-ish, never "lit")
static const Curve kHalf(128, 128, 128);    // a level-64 F centre shows at 32
static const Curve kRedDark(0, 255, 255);   // the red column dark, green and blue the identity: each channel goes through its own column
// The Mali case under a dark curve: the present's output black is what the game asked for.
static pp::Reading BlackTwinDarkCurve() {
  pp::Reading r = BlackTwin();
  r.curve = kDark.t;
  return r;
}

static pp::Verdict V(const pp::Reading& r) { return pp::Classify(r).verdict; }

// MALIDIAG2: drives a Looker the way BootProbe does (Before then After on every presented frame): `fps` presented frames a second, a look's reading answered 2
// presented frames after it was armed (frames_in_flight 2), `at(frame)` the reading of a look armed at that frame, `picture_from` the first presented frame that
// puts a picture on F.
struct Run {
  int looks = 0, lines = 0;
  long long first_line = -1, switched = -1, ended = -1;   // presented frames (-1 never)
  pp::Verdict first = pp::Verdict::Undecided, last = pp::Verdict::Undecided;
  std::string last_status;
};
template <class At>
static Run Sim(At at, uint64_t frames, double fps = 60.0, bool already_safe = false, uint64_t picture_from = 1) {
  pp::Looker L;
  Run out;
  bool armed = false;
  uint64_t armed_at = 0;
  for (uint64_t n = 1; n <= frames; ++n) {
    if (!armed && L.Due(n, n >= picture_from)) armed = true, armed_at = n, L.Armed();
    if (armed && n >= armed_at + 2) {
      armed = false;
      const pp::Looker::Step s = L.Answer(at(armed_at), n, double(n - 1) / fps, already_safe);
      if (s.log) {
        if (out.lines++ == 0) out.first = s.res.verdict, out.first_line = (long long)n;
        out.last = s.res.verdict, out.last_status = s.status;
      }
      if (s.switch_now && out.switched < 0) out.switched = (long long)n;
      if (L.phase == pp::Looker::Phase::Done && out.ended < 0) out.ended = (long long)n;
    }
  }
  out.looks = L.looks;
  return out;
}

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--plant") == 0 && i + 1 < argc) {
      const std::string p = argv[++i];
      pp::g_plant = p == "no_box" ? 1 : p == "pass_ignored" ? 2 : p == "seen_ignored" ? 3 : p == "threshold_zero" ? 4 : p == "lit_ignored" ? 5 : p == "surface_lost_fails" ? 6
                  : p == "rows_black_final" ? 7 : p == "late_first" ? 8 : p == "curve_ignored" ? 9 : -1;
      if (pp::g_plant < 0) { std::printf("unknown plant %s\n", p.c_str()); return 2; }
      std::printf("PLANT %s: the unit must FAIL\n", p.c_str());
    }
  }

  // ---- the three-way classification, each with its twin ----
  {
    pp::Reading a = Healthy();
    Check(V(a) == pp::Verdict::AfterOurPass, "both lit = AFTER OUR PASS");
    pp::Reading b = a;
    b.pass = Px(0, 0, 0);
    Check(V(b) == pp::Verdict::PresentBlack, "twin: the present twin's centre black = PRESENT BLACK");
    pp::Reading c = a;
    c.f_centre = Px(0, 0, 0), c.f_box = Px(2, 1, 0), c.pass = Px(0, 0, 0);
    Check(V(c) == pp::Verdict::RowsBlack, "twin: F black at the centre and in the box = ROWS BLACK");
    pp::Reading d = c;
    d.f_box = Px(12, 40, 200);
    Check(V(d) == pp::Verdict::Undecided, "twin: F's centre dark but its box lit = not rows black; the present's output cannot be compared (UNDECIDED, no switch)");
    pp::Reading e = a;
    e.f_centre = Px(5, 8, 3), e.f_box = Px(7, 7, 7);
    Check(V(e) == pp::Verdict::RowsBlack, "near-black (<= 8 levels) at both F pixels = ROWS BLACK");
    pp::Reading f = e;
    f.f_centre = Px(9, 0, 0);
    Check(V(f) != pp::Verdict::RowsBlack, "twin: one channel at 9 levels is a picture");
    pp::Reading g = b;
    g.pass.read = false;
    Check(V(g) == pp::Verdict::Undecided, "twin: the present twin not drawn / read = UNDECIDED, never PRESENT BLACK");
    pp::Reading h = a;
    h.f_centre.read = h.f_box.read = false;
    Check(V(h) == pp::Verdict::Undecided, "F unread = UNDECIDED");
    // review (lit): a dim F centre beside black can sample to <= 8 through the present on a healthy device: never PRESENT BLACK
    pp::Reading l = b;
    l.f_centre = Px(40, 30, 20);
    Check(V(l) == pp::Verdict::Undecided, "F's centre dim (all channels under 64) and the output black = UNDECIDED, never PRESENT BLACK");
    pp::Reading m = l;
    m.f_centre = Px(64, 0, 0);
    Check(V(m) == pp::Verdict::PresentBlack, "twin: one channel at 64 is lit enough: PRESENT BLACK");
    // MALIDIAG2 review: the present applies the display curve, so F's centre is compared THROUGH the curve the present applied (SceneHost curve_)
    pp::Reading n = m;
    n.curve = kHalf.t;
    Check(V(n) == pp::Verdict::Undecided, "twin: the same F centre through a curve that halves it (64 -> 32) is too dark to compare: UNDECIDED");
    Check(V(BlackTwinDarkCurve()) == pp::Verdict::Undecided, "a lit F centre through a dark curve, the output black: UNDECIDED (a dark curve expects dark), never PRESENT BLACK");
    pp::Reading o = BlackTwin();
    o.curve = kHalf.t;
    Check(V(o) == pp::Verdict::PresentBlack, "twin: a lit F centre through a curve that keeps it lit (180 -> 90), the output black: PRESENT BLACK");
    pp::Reading q = b;
    q.f_centre = Px(200, 0, 0), q.curve = kRedDark.t;
    Check(V(q) == pp::Verdict::Undecided, "a red F centre through a curve whose red column is dark: UNDECIDED");
    q.f_centre = Px(0, 200, 0);
    Check(V(q) == pp::Verdict::PresentBlack, "twin: the same curve, a green F centre (its column the identity): PRESENT BLACK");
  }
  // ---- acquire / present results ----
  {
    pp::Reading a = Healthy();
    a.present_result = -4;   // VK_ERROR_DEVICE_LOST
    Check(V(a) == pp::Verdict::PresentFailed, "F lit, vkQueuePresentKHR failed = PRESENT FAILED");
    pp::Reading b = a;
    b.present_result = -1000001004;   // VK_ERROR_OUT_OF_DATE_KHR
    Check(V(b) == pp::Verdict::AfterOurPass, "twin: out of date (a rebuild) is not a failing present");
    pp::Reading s = a;
    s.present_result = -1000000000;   // VK_ERROR_SURFACE_LOST_KHR
    Check(V(s) == pp::Verdict::NotShown, "twin: the surface lost at the present (sent to the background) = NOT SHOWN, never PRESENT FAILED");
    pp::Reading c = Healthy();
    c.acquired = c.presented = false, c.pass.read = false, c.acquire_result = 1;   // VK_NOT_READY: no acquire this frame
    Check(V(c) == pp::Verdict::NotShown, "no acquire this frame = NOT SHOWN (asked again)");
    pp::Reading d = c;
    d.acquire_result = -3;   // VK_ERROR_INITIALIZATION_FAILED
    Check(V(d) == pp::Verdict::PresentFailed, "twin: the acquire failed with an error = PRESENT FAILED");
    pp::Reading d2 = c;
    d2.acquire_result = -1000000000;   // VK_ERROR_SURFACE_LOST_KHR
    Check(V(d2) == pp::Verdict::NotShown, "twin: the surface lost at the acquire = NOT SHOWN, never PRESENT FAILED");
    pp::Reading e = d;
    e.f_centre = Px(0, 0, 0), e.f_box = Px(0, 0, 0);
    Check(V(e) == pp::Verdict::RowsBlack, "twin: F black outranks the failing acquire (the fault is before the present)");
  }
  // ---- the switch rule ----
  {
    pp::SwitchRule r;
    Check(r.Note(pp::Verdict::PresentBlack, false), "PRESENT BLACK switches");
    Check(!r.Note(pp::Verdict::PresentBlack, false), "once only");
    pp::SwitchRule s;
    Check(!s.Note(pp::Verdict::AfterOurPass, false) && !s.Note(pp::Verdict::PresentBlack, false), "twin: a picture read earlier in the run: never switches");
    pp::SwitchRule t;
    Check(!t.Note(pp::Verdict::PresentBlack, true), "twin: a run that started with the flag never switches again");
    pp::SwitchRule u;
    Check(u.Note(pp::Verdict::PresentFailed, false), "PRESENT FAILED switches");
    for (pp::Verdict v : {pp::Verdict::RowsBlack, pp::Verdict::AfterOurPass, pp::Verdict::NotShown, pp::Verdict::Undecided}) {
      pp::SwitchRule w;
      Check(!w.Note(v, false), "rows black / after our pass / not shown / undecided never switch");
    }
  }
  // ---- when to look (MALIDIAG2: v0.5.0's frame-600 / 10 s checks never ran for a player who left the black screen after 297 presented frames) ----
  {
    // the Mali player's run: 297 presented frames at 59 a second, F lit, the present's twin black
    const Run mali = Sim([](uint64_t) { return BlackTwin(); }, 297, 59.0);
    Check(mali.switched > 0 && mali.switched <= 40, "a lit picture (through a lit curve) with a black twin switches at the first look (presented frame 32), inside the player's 297 frames");
    Check(mali.first == pp::Verdict::PresentBlack && mali.lines == 2 && mali.last_status.find("after the switch") != std::string::npos,
          "the switch's line, then one look at the cleared present, then no more");
    const Run slow = Sim([](uint64_t) { return BlackTwin(); }, 297, 30.0);
    Check(slow.switched > 0 && slow.switched <= 40, "a 30 fps device switches at the first look too (the first look is counted in presented frames)");
    const Run lit_curve = Sim([](uint64_t) { pp::Reading r = BlackTwin(); r.curve = kHalf.t; return r; }, 297, 59.0);
    Check(lit_curve.switched > 0 && lit_curve.switched <= 40, "twin: the game's curve set and lit (180 -> 90), the twin black: the switch at the first look");
    // a dark display curve: the black output is what the game asked for; a healthy phone is never switched for it
    const Run dark_curve = Sim([](uint64_t) { return BlackTwinDarkCurve(); }, 60 * 40);
    Check(dark_curve.switched < 0 && dark_curve.ended > 0 && dark_curve.last_status.find("no decisive reading") != std::string::npos,
          "a dark curve with a black twin all along: never switches, the looking ends (UNDECIDED)");
    const Run dark_then_lit = Sim([](uint64_t f) { return f < 150 ? BlackTwinDarkCurve() : BlackTwin(); }, 600);
    Check(dark_then_lit.switched > 150 && dark_then_lit.switched <= 150 + 60, "twin: the curve lights at presented frame 150 and the twin stays black: the switch within ~1 s of it");
    // a look before the boot picture is lit: F black until presented frame 150 (2.5 s), then lit with a black twin
    const Run fade = Sim([](uint64_t f) { return f < 150 ? BlackF() : BlackTwin(); }, 600);
    Check(fade.first == pp::Verdict::RowsBlack && fade.first_line <= 40, "the first look's line comes by ~0.5 s, ROWS BLACK while the picture is not lit");
    Check(fade.switched > 150 && fade.switched <= 150 + 60, "twin: that look re-arms, and the switch comes within ~1 s of the picture lighting");
    // nothing switches on a device whose picture is seen
    const Run healthy = Sim([](uint64_t) { return Healthy(); }, 3000);
    Check(healthy.switched < 0 && healthy.looks == 1 && healthy.lines == 1 && healthy.first == pp::Verdict::AfterOurPass, "a device whose picture is seen: no switch, one look, one line");
    const Run healthy_late = Sim([](uint64_t f) { return f < 150 ? BlackF() : Healthy(); }, 3000);
    Check(healthy_late.switched < 0 && healthy_late.last == pp::Verdict::AfterOurPass && healthy_late.ended > 0 && healthy_late.ended <= 150 + 60,
          "twin: a dark boot, then the picture seen: no switch, the looking ends at the first lit look");
    // a real ROWS BLACK (F never lit): said at once, said again at the end, bounded
    const Run rows = Sim([](uint64_t) { return BlackF(); }, 60 * 40);
    Check(rows.switched < 0 && rows.first == pp::Verdict::RowsBlack && rows.lines == 2 && rows.last_status.find("F never lit") != std::string::npos,
          "a real ROWS BLACK: the first look's line, one final line saying F never lit, no switch, no line between");
    Check(rows.looks <= pp::Looker::kMaxTries && rows.ended > 0 && rows.ended <= (long long)(60 * (pp::Looker::kWindow + 1)), "the looking is bounded (about kWindow s)");
    // a dark centre all along (UNDECIDED): no switch, bounded, the last line says so
    const Run dim = Sim([](uint64_t) { pp::Reading r = BlackTwin(); r.f_centre = Px(40, 30, 20); return r; }, 60 * 40);
    Check(dim.switched < 0 && dim.ended > 0 && dim.last_status.find("no decisive reading") != std::string::npos, "an UNDECIDED reading all along: no switch, the looking ends");
    // a run that started with the flag
    const Run safe = Sim([](uint64_t) { return BlackTwin(); }, 600, 60.0, true);
    Check(safe.switched < 0 && safe.looks == 1, "a run that started with the flag: decided, never switched again");
    // the picture gate: no look before a frame puts a picture on F
    const Run gate = Sim([](uint64_t) { return Healthy(); }, 600, 60.0, false, 200);
    Check(gate.first_line >= 200 && gate.first_line <= 203, "twin: no look before a frame puts a picture on F; the first one right after");
    // one reading in flight: the Looker never asks while one is out (BootProbe's armed_); after an answer, the next look waits kGap frames
    pp::Looker L;
    Check(!L.Due(29, true) && L.Due(30, true) && !L.Due(30, false), "the first look at presented frame 30, on a picture frame only");
    L.Armed();
    (void)L.Answer(BlackF(), 32, 0.5, false);
    Check(!L.Due(61, true) && L.Due(62, true), "the next look kGap frames after the answer");
  }
  // ---- the line and the flag ----
  {
    pp::Reading a = Healthy();
    a.pass = Px(0, 0, 0);
    pp::DeviceFacts d;
    d.name = "Mali-G57 MC2", d.driver = 0x09801000u, d.vendor = 0x13B5, d.api = (1u << 22) | (3u << 12) | 219u, d.dyn_mask = 1, d.present_noclear = true;
    const std::string line = pp::Line(0, 600, 10.2, a, pp::Classify(a), d);
    Check(line.rfind("[host][boot-diag 1] PRESENT BLACK on Mali-G57 MC2", 0) == 0, "the line starts with its tag, the verdict and the device (report_facts.inc reads it)");
    Check(line.find("0x09801000") != std::string::npos && line.find("Vulkan 1.3.219") != std::string::npos && line.find("frame 600") != std::string::npos,
          "the line names the driver, the Vulkan version and the frame");
    // findings.txt keeps 300 characters after the tag (report_facts.h Facts::Feed Clean(..., 300), tools\report\report_facts.py the same): the device facts fit
    const size_t kept = std::strlen(pp::kTag[0]) + 300;
    Check(line.find("present noclear 1") != std::string::npos && line.find("present noclear 1") + std::strlen("present noclear 1") <= kept, "the device facts fall inside findings.txt's 300 characters");
    Check(line.find("present pass output 0,0,0") != std::string::npos, "the line carries the present twin's pixel");
    Check(line.find("F centre 180,120,90 (through the display curve 180,120,90)") != std::string::npos, "the line carries F's centre through the curve (the identity here)");
    const std::string tail = pp::Line(1, 30, 0.5, a, pp::Classify(a), d, "look 1, decided");
    Check(tail.rfind("[host][boot-diag 2]", 0) == 0 && tail.size() > 17 && tail.compare(tail.size() - 17, 17, "; look 1, decided") == 0, "a later line takes tag 2 and ends with the look's status");
    const std::string flag = pp::FlagText(pp::Classify(a), d, line);
    Check(flag.rfind("PRESENT BLACK at boot on Mali-G57 MC2", 0) == 0 && flag.find('\n') < flag.find("[host][boot-diag 1]"), "the flag's first line says what happened, the second is the check's line");
    Check(pp::FlagGen(flag) == pp::kFlagGen, "the flag carries this build's generation (present_safe.h applies only that)");
    Check(pp::FlagGen("PRESENT BLACK at boot on X\n[host][boot-diag 1] ...\n") == 0, "twin: a flag with no gen line reads generation 0 (removed at start, never applied)");
  }

  std::printf("%s: %d checks passed, %d failed\n", g_fail ? "FAIL" : "PASS", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
