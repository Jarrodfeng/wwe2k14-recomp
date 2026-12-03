// wwe2k14 - S114 SCRIPTSTAND: the input script's stand-down at the press sink (src\mouse_press.h), pure part (no game, no SDK).
// The armed action is ONE word: the armed mixin and who armed it (a script's event or the OS's), published in one store and read in
// one load (S114 ARMWORD, src\mouse_ask.h's rule: the source goes IN the word, never in a stamp beside it), so a reader can never pair
// one arm's mixin with another arm's source. On the UI thread the source is the event being delivered (mouse_script::Scripted: a
// script's own mouse verb inside its Scope); inside a fill (a step or a fill hook that arms the next action on the game thread: the
// Threads editor's palette A) it is the source of the word it continues; an arm that knows its click's source passes it (the colour
// square's commit A, src\mouse_colour.h Req). At each fill of the armed mixin, while a script runs, a word the OS mouse armed (a
// leftover from before the script: the OS mouse cannot arm while one runs, mouse_script::Held at the listener) is dropped before its
// step runs, and only that word (cleared only while it is still the word read: an arm that landed since stands). Per arm, never a
// process-wide switch. A cleared word keeps its source bit (mixin 0), so an arm inside a later fill still continues the last source.
// S114 ARMSERIAL: the word also carries the arm's serial (one more at every arm, kept by a clear), so a drop of the word a fill read
// never takes an IDENTICAL arm stored since (same mixin, same source: a drag's last re-aim, a picker request, a wheel notch landing
// between a step's return and the done-clear): the done-clear, the expiry and the stand-down each compare the whole word.
// What stays per path: a step that spends SEVERAL armed words (the mixin-page core's want / tabs / wheel, the SmartMenu's ask /
// wheel, the pause and question asks, the grid and arena asks, the UI list's item beside its gauge) still drops an OS word inside a
// script-armed action (mouse_script::StepHolds on that word's own source): one press arm cannot carry each word's source.
// Unit: tools\input_scripts\mouse_press_stand_unit.cpp.
#pragma once

#include <atomic>
#include <cstdint>

namespace wwe2k14::mouse_press_stand {

// The armed word: the mixin (bits 0..31, 0 = nothing armed), its source (bit 32 set = a script's arm) and the arm's serial (bits
// 33..63, S114 ARMSERIAL: one more at every arm, wrapping; a clear keeps it).
constexpr uint64_t kScriptBit = uint64_t(1) << 32;
constexpr int kSerialShift = 33;
constexpr uint64_t kMixinBits = 0xFFFFFFFFull;
inline uint64_t Pack(uint32_t mixin, bool scripted, uint64_t serial) {
  return uint64_t(mixin) | (scripted ? kScriptBit : 0) | (serial << kSerialShift);
}
inline uint32_t MixinOf(uint64_t word) { return uint32_t(word); }
inline bool ScriptedOf(uint64_t word) { return (word & kScriptBit) != 0; }
inline uint32_t SerialOf(uint64_t word) { return uint32_t(word >> kSerialShift); }
// The word with nothing armed, the source and the serial of the last arm kept.
inline uint64_t Cleared(uint64_t word) { return word & ~kMixinBits; }
// An arm: the mixin, its source (`source(old)`, given the word it replaces: an arm inside a fill continues that word's source) and
// the serial one past that word's, in ONE exchange (a failed one re-reads). Returns the word stored.
template <class Source>
inline uint64_t Publish(std::atomic<uint64_t>& word, uint32_t mixin, Source&& source) {
  uint64_t old = word.load(), want = 0;
  do {
    want = Pack(mixin, source(old), uint64_t(SerialOf(old)) + 1);
  } while (!word.compare_exchange_weak(old, want));
  return want;
}

// True on the game thread while the press sink's fill hook runs its step and the fill hooks after it (FillScope).
inline bool& InFillFlag() {
  static thread_local bool f = false;
  return f;
}
inline bool InFill() { return InFillFlag(); }
struct FillScope {
  FillScope() { InFillFlag() = true; }
  ~FillScope() { InFillFlag() = false; }
  FillScope(const FillScope&) = delete;
  FillScope& operator=(const FillScope&) = delete;
};

// The source of a new arm: inside a fill it continues the armed action (the current word's source); else the event being delivered.
inline bool SourceFor(bool event_scripted, bool in_fill, uint64_t word) { return in_fill ? ScriptedOf(word) : event_scripted; }

// A running script's fill drops this word (the OS's while a script runs). mouse_press::Live asks it of the same load, so a family
// that lets a pending action win (a hover refused under a pending click, a wheel that re-arms only when nothing is live) yields to the
// script's own event at once, not only after the fill that drops the word (S114 SCRIPTSTAND review).
inline bool Drops(uint64_t word, bool script_busy) { return script_busy && !ScriptedOf(word); }

// Clear the word only while it is still `seen` (another arm since then stands, an identical one too: its serial differs); true when
// cleared.
inline bool ClearIf(std::atomic<uint64_t>& word, uint64_t seen) {
  uint64_t expected = seen;
  return word.compare_exchange_strong(expected, Cleared(seen));
}

// Game thread, at the fill of the mixin of `seen` (the word the fill loaded): true = stand down (no step this fill), the word
// dropped while it is still `seen`. `mid` runs between the decision and the drop (the unit's planted UI-thread arm; production
// passes none).
template <class Mid>
inline bool StandDown(std::atomic<uint64_t>& word, uint64_t seen, bool script_busy, Mid&& mid) {
  if (!Drops(seen, script_busy)) return false;
  mid();
  ClearIf(word, seen);
  return true;
}
inline bool StandDown(std::atomic<uint64_t>& word, uint64_t seen, bool script_busy) {
  return StandDown(word, seen, script_busy, [] {});
}

}  // namespace wwe2k14::mouse_press_stand
