// S114 MALIDIAG: the boot picture check's pure rules (src\renderer\present_probe.h): the three-way classification, the switch rule, the schedule, the line
// and the flag, each case with a planted twin (the same reading with ONE fact changed, which must flip the answer). 0 game runs, no GPU.
//   pwsh -NoProfile -File tools\scene\build_present_probe_unit.ps1 ; .\out\tools\present_probe_unit.exe
//   [--plant no_box|pass_ignored|seen_ignored|threshold_zero|lit_ignored|surface_lost_fails]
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

static pp::Verdict V(const pp::Reading& r) { return pp::Classify(r).verdict; }

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--plant") == 0 && i + 1 < argc) {
      const std::string p = argv[++i];
      pp::g_plant = p == "no_box" ? 1 : p == "pass_ignored" ? 2 : p == "seen_ignored" ? 3 : p == "threshold_zero" ? 4 : p == "lit_ignored" ? 5 : p == "surface_lost_fails" ? 6 : -1;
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
  // ---- the schedule ----
  {
    pp::Schedule s;
    Check(s.Due(599, 9.0) == -1, "nothing before frame 600 and 10 s");
    Check(s.Due(600, 9.0) == 0, "check 1 at frame 600");
    s.Answered(0, 600, true);
    Check(s.Due(610, 10.5) == -1, "twin: check 2 waits the gap after check 1");
    Check(s.Due(660, 10.5) == 1, "check 2 at 10 s, a gap after check 1");
    s.Answered(1, 661, true);
    Check(s.Due(100000, 1000.0) == -1, "two checks a run, no more");
    pp::Schedule slow;   // 30 fps: 10 s comes before frame 600
    Check(slow.Due(300, 10.0) == 1, "slow device: the 10 s check comes first");
    slow.Answered(1, 300, true);
    Check(slow.Due(600, 20.0) == 0, "then frame 600");
    pp::Schedule retry;
    retry.Answered(0, 600, false);
    Check(retry.Due(660, 11.0) == 0, "a NOT SHOWN check is asked again");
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
    const std::string flag = pp::FlagText(pp::Classify(a), d, line);
    Check(flag.rfind("PRESENT BLACK at boot on Mali-G57 MC2", 0) == 0 && flag.find('\n') < flag.find("[host][boot-diag 1]"), "the flag's first line says what happened, the second is the check's line");
    Check(pp::FlagGen(flag) == pp::kFlagGen, "the flag carries this build's generation (present_safe.h applies only that)");
    Check(pp::FlagGen("PRESENT BLACK at boot on X\n[host][boot-diag 1] ...\n") == 0, "twin: a flag with no gen line reads generation 0 (removed at start, never applied)");
  }

  std::printf("%s: %d checks passed, %d failed\n", g_fail ? "FAIL" : "PASS", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
