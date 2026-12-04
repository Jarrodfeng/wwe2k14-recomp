// S114 MALIDIAG (docs\research\s114\MALIDIAG.md): the boot picture check, its pure half (std only: the game, the renderer, the phone launcher and the unit
// tools\scene\present_probe_unit.cpp all include it). Mali players saw a black screen from boot while the game ran at 60 fps and our boot frames were drawn;
// MALIBLACK proved our boot path draws the right picture with the Mali-G57's caps forced on the PC, so the black happens later: in the present, or after it.
// From about half a second in, and again until a reading decides (S114 MALIDIAG2: Looker below), the renderer reads three pixels back (renderer.h ArmPresentProbe): F's centre and one pixel inside the 2D box
// (the present's source picture), and the centre of the present pass's TWIN: the same draw (pipeline, descriptor sets, viewport, load op) recorded a second
// time into an image of our own with the swapchain's size and format (present_probe.inc RecordProbeTwin). The swapchain itself is never read and its usage is
// never widened (review, 2026-12-03: a usage bit on every player's swapchain can change the driver's compression choice, and on Mali hide or move the very
// black being diagnosed). One log line says which of three it is:
//   ROWS BLACK      F is black: the picture is black before the present (the rows / pictures on this driver)
//   PRESENT BLACK   F is lit THROUGH the display curve the present applies, the present pass's output is black: our present draw gives black on this driver
//                   (or the present failed: PRESENT FAILED). A dark curve expects a dark output: never PRESENT BLACK (MALIDIAG2 review).
//   AFTER OUR PASS  both lit: our present draws the picture; the black is in its write to the swapchain image, the present or after the hand-off to Android
// The band-aid (boot_probe.h) switches to the conservative present only on PRESENT BLACK / PRESENT FAILED, and never once a check in this run read a picture.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

namespace rdr::present_probe {

// The flag the band-aid writes in the phone's files folder (the game's working folder on Android) and the next launch reads (src\present_safe.h); the phone
// launcher shows its first line on CHECK THIS PHONE and zips it with the report (src\launcher_mobile\mobile_main.cpp RunCheck / ShareZip).
constexpr const char* kFlagFile = "present_safe.txt";
// The flag's generation (its last line, "gen N"). A flag is never cleared by a picture (the safe present is the likely reason for that picture: clearing it would
// make the next launch black again); a flag of another generation is ignored and removed at start (present_safe.h). Raise this when a change that may fix the
// cause ships, so every flagged phone checks once more.
constexpr int kFlagGen = 1;
// The two checks' log tags (src\launcher\report_facts.inc prints the first line of each in findings.txt, cut at 300 characters: the device comes first).
constexpr const char* kTag[2] = {"[host][boot-diag 1]", "[host][boot-diag 2]"};

constexpr int kBlackMax = 8;   // a pixel whose R, G and B are all at or under this is black (8 levels: the BC decode's rounding, MALIBLACK's rig)
// PRESENT BLACK needs F's centre clearly lit (a channel at or over this): the present samples F bilinearly (the nearest texel weighs at least a quarter) through
// the display curve, so a dim F centre beside black can come out at or under kBlackMax on a healthy device. A dimmer F centre is UNDECIDED (no switch).
constexpr int kLitMin = 64;
inline int g_plant = 0;        // TEST ONLY (present_probe_unit --plant): 0 in the game. 1 no_box, 2 pass_ignored, 3 seen_ignored, 4 threshold_zero, 5 lit_ignored, 6 surface_lost_fails, 7 rows_black_final, 8 late_first, 9 curve_ignored

struct Pixel {
  uint8_t r = 0, g = 0, b = 0, a = 0;
  bool read = false;   // the copy was recorded (false: the image could not be read; the bytes are 0)
};
inline bool IsBlack(const Pixel& p) {
  const int max = g_plant == 4 ? 0 : kBlackMax;
  return p.r <= max && p.g <= max && p.b <= max;
}
inline bool IsLit(const Pixel& p) { return g_plant == 5 || p.r >= kLitMin || p.g >= kLitMin || p.b >= kLitMin; }
// A pixel through a display curve (256 x RGBA8, 4 bytes a level: what rdr_present*.frag applies, each channel through its own column; null = the identity).
inline Pixel Shown(const Pixel& p, const uint8_t* curve) {
  if (!curve || g_plant == 9) return p;
  Pixel s = p;
  s.r = curve[p.r * 4], s.g = curve[p.g * 4 + 1], s.b = curve[p.b * 4 + 2];
  return s;
}

// One check's reading (renderer.h TakePresentProbe fills it).
struct Reading {
  Pixel f_centre, f_box, pass;   // pass = the centre of the present pass's twin (the panel centre: the picture's centre whatever the quarter turn)
  bool acquired = false;         // an image was acquired and the present pass recorded
  bool presented = false;        // vkQueuePresentKHR accepted it (VK_SUCCESS / VK_SUBOPTIMAL_KHR)
  int acquire_result = 0;        // VkResult of the last vkAcquireNextImageKHR (1 = VK_NOT_READY: no acquire call this frame: background, a surface being made)
  int present_result = 0;        // VkResult of this frame's vkQueuePresentKHR (0 when none was made)
  uint32_t image_index = 0;      // the presented image
  const uint8_t* curve = nullptr;   // the display curve the look's present applied (BootProbe: SceneHost curve_ as it was when the look was armed); null = the identity
};

enum class Verdict : uint8_t { RowsBlack, PresentBlack, AfterOurPass, PresentFailed, NotShown, Undecided };
struct Result {
  Verdict verdict = Verdict::Undecided;
  const char* why = "";
};

// A failing acquire / present. Not failures: VK_ERROR_OUT_OF_DATE_KHR (a rebuild) and VK_ERROR_SURFACE_LOST_KHR (the window went away: the app was sent to the
// background while the check ran; a healthy phone must never be switched for that).
inline bool IsError(int vk_result) { return vk_result < 0 && vk_result != -1000001004 && (g_plant == 6 || vk_result != -1000000000); }
inline bool IsSurfaceLost(int vk_result) { return g_plant != 6 && vk_result == -1000000000; }

inline Result Classify(const Reading& r) {
  if (!r.f_centre.read) return {Verdict::Undecided, "F could not be read (not an 8-bit picture, or no buffer)"};
  const bool f_black = IsBlack(r.f_centre) && (g_plant == 1 || IsBlack(r.f_box));
  if (f_black) return {Verdict::RowsBlack, "F black: the picture is black before the present (the rows / pictures on this driver)"};
  if (!r.acquired) {
    if (IsError(r.acquire_result)) return {Verdict::PresentFailed, "F fine, vkAcquireNextImageKHR failed"};
    return {Verdict::NotShown, "no image acquired this frame (background, the surface lost or a swapchain rebuild): checked again later"};
  }
  if (IsError(r.present_result)) return {Verdict::PresentFailed, "F fine, vkQueuePresentKHR failed"};
  if (IsSurfaceLost(r.present_result)) return {Verdict::NotShown, "the surface was lost at the present (background): checked again later"};
  if (!IsLit(Shown(r.f_centre, r.curve)))
    return {Verdict::Undecided, "F's centre through the display curve is too dark to compare with the present's output (a dark curve expects a dark output)"};
  if (!r.pass.read) return {Verdict::Undecided, "F fine, the present pass's twin could not be drawn or read (its image, or a swapchain format other than 8-bit RGBA / BGRA)"};
  if (g_plant != 2 && IsBlack(r.pass)) return {Verdict::PresentBlack, "F lit through the display curve, the present pass's output black: our present draw gives black on this driver"};
  return {Verdict::AfterOurPass, "F fine, the present pass's output fine: the black is in its write to the swapchain image, the present or after the hand-off"};
}

inline const char* VerdictWord(Verdict v) {
  switch (v) {
    case Verdict::RowsBlack: return "ROWS BLACK";
    case Verdict::PresentBlack: return "PRESENT BLACK";
    case Verdict::AfterOurPass: return "AFTER OUR PASS";
    case Verdict::PresentFailed: return "PRESENT FAILED";
    case Verdict::NotShown: return "NOT SHOWN";
    case Verdict::Undecided: break;
  }
  return "UNDECIDED";
}


// The switch rule (the band-aid, boot_probe.h): switch on PRESENT BLACK or PRESENT FAILED, once, never after a check of this run read a picture
// (AFTER OUR PASS), never when the run already started with the flag.
struct SwitchRule {
  bool picture_seen = false, switched = false;
  bool Note(Verdict v, bool already_safe) {
    if (v == Verdict::AfterOurPass && g_plant != 3) picture_seen = true;
    if (switched || already_safe || picture_seen) return false;
    if (v == Verdict::PresentBlack || v == Verdict::PresentFailed) return switched = true;
    return false;
  }
};

// When to look (S114 MALIDIAG2). v0.5.0 looked at presented frame 600 and at 10 s: a Mali player who left the black screen after 297 presented frames (about
// 5 s) got neither a line nor the switch. Now the first look comes once kFirst presented frames are in, on a frame that puts a picture on F (2D rows or a 3D
// picture), and another every kGap presented frames while the reading is not decisive (ROWS BLACK, UNDECIDED, NOT SHOWN: the boot picture may still be black
// or fading in). The first decisive verdict ends the looking (PRESENT BLACK / PRESENT FAILED: the switch; AFTER OUR PASS: done); so does the first answer taken
// kWindow seconds after the first presented frame, or the kMaxTries-th, with one final line (a ROWS BLACK that lasted the whole window says so). One look
// decides: PRESENT BLACK compares the output with F's centre through the display curve that same present applied (Classify, Reading::curve), so a dark curve
// (the game's own black) reads UNDECIDED, never PRESENT BLACK. After a switch one more look reads the cleared present. One reading in flight at a time
// (BootProbe arms only when none is); a look costs the present's twin pass and a 12-byte copy on its frame only.
struct Looker {
  static constexpr uint64_t kFirst = 30;    // presented frames before the first look (about 0.5 s at 60)
  static constexpr uint64_t kGap = 30;      // presented frames from an answer to the next look
  static constexpr double kWindow = 20.0;   // seconds after the first presented frame: an answer taken later ends the looking
  static constexpr int kMaxTries = 40;      // (20 s of looks at 60 fps)
  enum class Phase : uint8_t { Looking, AfterSwitch, Done };
  struct Step {
    Result res;
    bool log = false;          // write this look's line: the run's first, a change of verdict, the decisive one, the last
    int tag = 0;               // kTag index: 0 the run's first line, 1 every later one (findings.txt prints the first of each)
    bool switch_now = false;   // the band-aid: switch now (SwitchRule)
    std::string status;        // the line's tail: where the looking stands
  };
  Phase phase = Phase::Looking;
  int looks = 0, answers = 0, rows_black = 0, lines = 0;
  bool answered_any = false;
  uint64_t last_answer = 0;
  Verdict last_logged = Verdict::Undecided;
  SwitchRule rule;

  // `frames`: presented frames so far (this one counted); `picture`: this frame puts a picture on F.
  bool Due(uint64_t frames, bool picture) const {
    if (phase == Phase::Done || !picture || frames < (g_plant == 8 ? 600 : kFirst)) return false;
    return !answered_any || frames >= last_answer + kGap;
  }
  void Armed() { ++looks; }
  static bool Decisive(Verdict v) {
    return v == Verdict::PresentBlack || v == Verdict::PresentFailed || v == Verdict::AfterOurPass || (g_plant == 7 && v == Verdict::RowsBlack);
  }
  // A look's reading, taken at presented frame `frames`, `seconds` after the first presented frame.
  Step Answer(const Reading& r, uint64_t frames, double seconds, bool already_safe) {
    Step s;
    s.res = Classify(r);
    const Verdict v = s.res.verdict;
    answered_any = true, last_answer = frames, ++answers;
    if (v == Verdict::RowsBlack) ++rows_black;
    char b[240];
    if (phase == Phase::AfterSwitch) {
      phase = Phase::Done, s.log = true;
      std::snprintf(b, sizeof b, "look %d, the one after the switch: %s", answers,
                    v == Verdict::AfterOurPass ? "the cleared present's output is lit"
                    : v == Verdict::PresentBlack || v == Verdict::PresentFailed ? "the cleared present's output is black too (the verdict above)"
                                                                               : "the cleared present's output was not compared (the verdict above)");
    } else {
      s.switch_now = rule.Note(v, already_safe);
      if (Decisive(v)) {
        phase = s.switch_now ? Phase::AfterSwitch : Phase::Done, s.log = true;
        std::snprintf(b, sizeof b, "look %d, decided%s", answers, s.switch_now ? ": switched now, one more look reads the cleared present" : "");
      } else if (seconds >= kWindow || answers >= kMaxTries) {
        phase = Phase::Done, s.log = true;
        if (rows_black == answers)
          std::snprintf(b, sizeof b, "look %d, the last (%.1f s): ROWS BLACK in every look: F never lit (the picture is black before the present)", answers, seconds);
        else
          std::snprintf(b, sizeof b, "look %d, the last (%.1f s): no decisive reading (ROWS BLACK in %d of %d looks)", answers, seconds, rows_black, answers);
      } else {
        s.log = lines == 0 || v != last_logged;
        std::snprintf(b, sizeof b, "look %d, not decisive: looking again in %llu frames", answers, (unsigned long long)kGap);
      }
    }
    s.status = b;
    if (s.log) s.tag = lines++ == 0 ? 0 : 1, last_logged = v;
    return s;
  }
};

// The device facts the line carries (renderer.h ProbeFacts).
struct DeviceFacts {
  std::string name;
  uint32_t driver = 0, vendor = 0, api = 0, dyn_mask = 0;
  bool present_noclear = false;
};

inline std::string PixelText(const Pixel& p) {
  if (!p.read) return "not read";
  char b[24];
  std::snprintf(b, sizeof b, "%u,%u,%u", unsigned(p.r), unsigned(p.g), unsigned(p.b));
  return b;
}

// The one line of a look (`tag` 0 / 1: kTag; `status`: Looker::Step::status). The verdict and the device come first: findings.txt keeps the first 300
// characters after the tag.
inline std::string Line(int tag, uint64_t frame, double seconds, const Reading& r, const Result& res, const DeviceFacts& d, const std::string& status = "") {
  char b[1200];
  std::snprintf(b, sizeof b,
                "%s %s on %s (driver 0x%08X, vendor 0x%04X, Vulkan %u.%u.%u, dynamic state mask 0x%X, present noclear %d): frame %llu, %.1f s; F centre %s (through the "
                "display curve %s), box %s; present pass output %s; image %u, acquire %d, present %d (%s); %s%s%s",
                kTag[tag & 1], VerdictWord(res.verdict), d.name.c_str(), d.driver, d.vendor, (d.api >> 22) & 0x7Fu, (d.api >> 12) & 0x3FFu, d.api & 0xFFFu, d.dyn_mask,
                d.present_noclear ? 1 : 0, (unsigned long long)frame, seconds, PixelText(r.f_centre).c_str(), PixelText(Shown(r.f_centre, r.curve)).c_str(), PixelText(r.f_box).c_str(),
                PixelText(r.pass).c_str(), r.image_index,
                r.acquire_result, r.present_result, r.presented ? "accepted" : "not presented", res.why, status.empty() ? "" : "; ", status.c_str());
  return b;
}

// The flag file's text: line 1 = what happened (the launcher shows it), line 2 = the check's whole line, line 3 = "gen N" (kFlagGen).
inline std::string FlagText(const Result& res, const DeviceFacts& d, const std::string& line) {
  return std::string(VerdictWord(res.verdict)) + " at boot on " + d.name + ": the game now starts with every draw state baked and the cleared present\n" + line + "\ngen " +
         std::to_string(kFlagGen) + "\n";
}
// The generation a flag's text carries (0 = none: a flag older than kFlagGen's first value, or not ours).
inline int FlagGen(const std::string& text) {
  const size_t p = text.rfind("\ngen ");
  return p == std::string::npos ? 0 : std::atoi(text.c_str() + p + 5);
}

// The present's picture draw (RecordPresent's bind + state + draw), handed to the renderer's twin (present_probe.inc RecordProbeTwin), which records it into
// a pass of its own: the twin draws through the very code the present draws with.
using DrawPicture = std::function<void()>;

}  // namespace rdr::present_probe
