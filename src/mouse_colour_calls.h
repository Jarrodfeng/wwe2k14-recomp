// wwe2k14 - S111 WIRE: the colour square's calls into the game, as ORDER (pure: no SDK; the host unit is
// tools\input_scripts\mouse_colour_glue_unit.cpp; the live binding is src\mouse_colour.h). docs\research\s111\COLORCURSOR.md.
//
// setting the circle = what the game's own stick step does, in the game's order: the page's slot 46 for axis 0, slot 46 for axis 1,
// THEN slot 44 (it places the circle at v * step + base with no remap, on every colour class: the COLOURSQ review), and on the CAS
// classes page+1484 = 1 (their update consumes it while the 2-D mode is open and raises the colour copy). Slots: the word [[page]+184]
// (46) and [[page]+176] (44). A slot 44 skipped leaves the CAS circle where the remapping slot 46 put it (wrong place).
// The open's step: UP / DOWN until the page's row (page+48) is a kind-2 row (the word page+1236 + 4 x row), then the game's A.
// A strip or the palette open (page+1520 / +1528 / +1544, e.g. SAMPLE COLORS after its A) is closed first by ONE game B: the colour
// page's B handler (mixin slot 23 -> sub_833D37B0) closes whichever is open and stays on the page; with none open the same B leaves
// the page, so it is pressed only while one reads open, and only once (S111 FIXCOLOUR2).
#pragma once

#include <cstdint>

namespace wwe2k14::mouse_colour_calls {

constexpr uint32_t kSlot44 = 176, kSlot46 = 184;      // the vtable offsets of slot 44 / 46
// The functions those words hold in the three colour vtables 0x821BAB40 / 0x821C0E20 / 0x821C20A0 (q vtable --slot 44 / 46):
// slot 46 = the Threads setter sub_833B57C0 or the base (CAS) setter sub_833D3B50, both (page r3, axis r4 0 / 1, value r5 as an
// integer; no float argument); slot 44 = the placer sub_833D4150 (reads r3 only). Any other word: no call is made.
constexpr uint32_t kSetAxisThreads = 0x833B57C0, kSetAxisBase = 0x833D3B50, kPlaceCursor = 0x833D4150;
inline bool KnownSlots(uint32_t slot46, uint32_t slot44) {
  return (slot46 == kSetAxisThreads || slot46 == kSetAxisBase) && slot44 == kPlaceCursor;
}
constexpr uint32_t kCasPreview = 1484;                // the CAS classes' "recompute the colour" word
constexpr uint32_t kCasA = 0x821C0E20, kCasB = 0x821C20A0;
constexpr uint32_t kPageMixin = 28, kPressWord = 56;  // the page's input mixin; the press word the game's fill just wrote
constexpr uint32_t kRow = 48, kRowCount = 52, kRowKinds = 1236, kModeField = 960;
constexpr uint32_t kModePreset = 1520, kModePalette = 1528, kModeThird = 1544;  // the strips / palette (mouse_editor OpenMode)
constexpr uint32_t kUp = 0x1, kDown = 0x2, kAccept = 0x10, kBack = 0x20;
constexpr int kKindField = 2, kMaxRows = 40;

inline bool IsCas(uint32_t vt) { return vt == kCasA || vt == kCasB; }

// Where the CAS colour page lives (S111 WIRE review): NOT the editor host's page [H+948] (the item page stays there) but the inner
// panel [C+936] of the container C = the host's overlay A [H+952] (the host's dispatcher sub_833BEBF8 +CA8 stores the 1280-byte
// container sub_833DFE98, vtable 0x821BE5C0; its slot 16 sub_833DFDC0 -> sub_833DF870 builds the panel by category through the
// factory table 0x821BE4BC, whose colour entry sub_833DEDD8 calls the ctor sub_83403D98). Overlay A also holds the slider overlay /
// BODY TEMPLATES (other vtables), and the container other panels (parts panel, LETTERING, CUSTOM LOGO): both are tested.
constexpr uint32_t kCasHostVtable = 0x821BB248, kHostPage = 948, kHostOverlayA = 952;
constexpr uint32_t kContainerVtable = 0x821BE5C0, kContainerPanel = 936;
template <class Rd>
uint32_t CasColourPage(Rd rd, uint32_t h) {
  if (!h || rd(h) != kCasHostVtable) return 0;
  const uint32_t c = rd(h + kHostOverlayA);
  if (!c || rd(c) != kContainerVtable) return 0;
  const uint32_t p = rd(c + kContainerPanel);
  return p && IsCas(rd(p)) ? p : 0;
}

// Env: uint32_t Rd(a); void Wr(a, v); void Call(uint32_t fn, uint32_t r3, uint32_t r4, uint32_t r5) (a guest call by address).
// False (and nothing called or written) when the page's slot words are not the known functions.
template <class Env>
bool SetAxes(Env& e, uint32_t page, int32_t vx, int32_t vy) {
  const uint32_t vt = e.Rd(page), set = e.Rd(vt + kSlot46), place = e.Rd(vt + kSlot44);
  if (!KnownSlots(set, place)) return false;
  e.Call(set, page, 0, uint32_t(vx));
  e.Call(set, page, 1, uint32_t(vy));
  e.Call(place, page, 0, 0);
  if (IsCas(vt)) e.Wr(page + kCasPreview, 1);
  return true;
}

// The open step's press (mouse_press::Step shape over a reader): 0 while waiting, done when the mode is open, the player pressed
// (the game's own fill wrote the press word this tick: the pad wins), a strip still reads open after the one B, or no kind-2 row
// can be reached.
template <class Rd>
uint32_t OpenBits(Rd rd, uint32_t mixin, int& moves, bool& done) {
  const uint32_t page = mixin - kPageMixin;
  if (rd(page + kModeField) || rd(mixin + kPressWord)) {
    done = true;
    return 0;
  }
  if (rd(page + kModePreset) || rd(page + kModePalette) || rd(page + kModeThird)) {
    if (moves > 0) {  // the B (or a row move) went and a strip still holds the page: no second B
      done = true;
      return 0;
    }
    ++moves;
    return kBack;
  }
  const int cur = int(rd(page + kRow)), n = int(rd(page + kRowCount));
  if (cur < 0 || n <= 0 || n > kMaxRows || cur >= n || moves > 2 * n) {
    done = true;
    return 0;
  }
  const auto kind = [&](int r) { return int(rd(page + kRowKinds + 4 * uint32_t(r))); };
  if (kind(cur) == kKindField) {
    done = true;
    return kAccept;
  }
  int best = -1;
  for (int r = 0; r < n; ++r)
    if (kind(r) == kKindField && (best < 0 || (r > cur ? r - cur : cur - r) < (best > cur ? best - cur : cur - best))) best = r;
  if (best < 0) {
    done = true;
    return 0;
  }
  ++moves;
  return best > cur ? kDown : kUp;
}

// One game press (A: commit, B: revert) unless the player pressed this tick.
template <class Rd>
uint32_t OnePress(Rd rd, uint32_t mixin, uint32_t bit, bool& done) {
  done = true;
  return rd(mixin + kPressWord) ? 0 : bit;
}

}  // namespace wwe2k14::mouse_colour_calls
