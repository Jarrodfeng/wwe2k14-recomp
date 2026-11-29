// wwe2k14 - S111 MOUSESTATE / ARMATOMIC: what the mouse arms for a menu step (the UI thread's "go to this row and accept it",
// wheel notches, a back, a header press), each as ONE atomic word that also says WHO armed it (the OS mouse or an input script's
// mouse verb). Review MOUSEPAUSE finding 4: `target` and `select` were two atomics stored one after the other, so the game
// thread could clear the pair between the two stores and the select outlived its target. Review ARMSRC2 (R1 / R2): the source
// was another atomic stamped before the word, so a step could read the script's new source with the OS word still there and act
// on the OS leftover for a tick, and the steps that read a source then cleared several fields at once lost a script arm written
// in between. Now the value and its source are written in the same store / exchange and read in one load, and a step drops a
// word only if it is still the word it read (ClearIf, Unheld). A click commits at click time (PC convention; the main session's
// MOUSESTATE call): while one is pending a hover does not touch the word (Aim refuses), so the clicked row is the one accepted,
// until the game spends the click or its asks lapse. Pure (no SDK): used by src\mouse_pause_core.h, src\mouse_question_core.h,
// src\mouse_smart_core.h and the steps of src\mouse_menu.h; unit tools\input_scripts\mouse_script_unit.cpp (CellCases).
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace wwe2k14::mouse_ask {

// Who armed a word: the event's source (src\mouse_script_core.h ArmedBy), part of the word it armed.
enum class Src : uint8_t { kOs = 0, kScript = 1 };

// A row / item / cell to walk to and the press that follows on reaching it (AskCell).
struct Ask {
  int target = -1;    // the row / item to walk to (a grid cell: RowCol), -1 = none
  uint32_t act = 0;   // the press that follows on reaching it (a click: 1 = the accept, a question's accept or value step = its
                      // press bits, below 2^31); 0 = a hover
  Src src = Src::kOs;
  bool select() const { return act != 0; }
  bool scripted() const { return src == Src::kScript; }
  bool operator==(const Ask&) const = default;
};

// The same with the key the ask belongs to (a UI list's guest address, a header's node array; KeyedCell): target -1..32766,
// act 16 bits (a pad button).
struct Keyed {
  uint32_t key = 0;
  int target = -1;
  uint16_t act = 0;   // a click's press (pending while nonzero); 0 = a hover / a page mark
  Src src = Src::kOs;
  bool scripted() const { return src == Src::kScript; }
  bool operator==(const Keyed&) const = default;
};

// Wheel notches (+ = DOWN) or a back (1), with who armed them (CountCell).
struct Count {
  int n = 0;
  Src src = Src::kOs;
  bool scripted() const { return src == Src::kScript; }
  bool operator==(const Count&) const = default;
};

// A grid cell as one target (row, col each 0..32767).
inline int RowCol(int row, int col) { return (row << 16) | (col & 0xFFFF); }
inline int RowOf(int target) { return target >> 16; }
inline int ColOf(int target) { return target & 0xFFFF; }

struct AskCodec {
  using Value = Ask;
  static uint64_t Pack(const Ask& a) {
    return (uint64_t(uint32_t(a.target)) << 32) | (uint64_t(a.src == Src::kScript) << 31) | (a.act & 0x7FFFFFFFu);
  }
  static Ask Unpack(uint64_t w) {
    return {int32_t(uint32_t(w >> 32)), uint32_t(w) & 0x7FFFFFFFu, (w >> 31) & 1 ? Src::kScript : Src::kOs};
  }
  static bool Pending(const Ask& a) { return a.select(); }
};

struct KeyedCodec {
  using Value = Keyed;
  static uint64_t Pack(const Keyed& k) {
    return (uint64_t(k.key) << 32) | (uint64_t(k.act) << 16) | (uint64_t(uint32_t(k.target + 1) & 0x7FFFu) << 1) |
           uint64_t(k.src == Src::kScript);
  }
  static Keyed Unpack(uint64_t w) {
    return {uint32_t(w >> 32), int((uint32_t(w) >> 1) & 0x7FFFu) - 1, uint16_t(uint32_t(w) >> 16),
            w & 1 ? Src::kScript : Src::kOs};
  }
  static bool Pending(const Keyed& k) { return k.act != 0; }
};

template <class Codec>
class CellT {
 public:
  using Value = typename Codec::Value;
  Value Load() const { return Codec::Unpack(word_.load()); }
  // UI thread (or a step arming from a word it read): a hover. False (the word untouched) while a click is pending: the click
  // wins, with its own source. A failed exchange means the other thread changed the word, so the retry re-reads. The source is
  // its own argument (S111 ARMATOMIC review): an arm that names none does not compile (the value's own `src` is overwritten).
  bool Aim(Value v, Src src) {
    v.src = src;
    const uint64_t want = Codec::Pack(v);
    uint64_t w = word_.load();
    do {
      if (Codec::Pending(Codec::Unpack(w))) return false;
    } while (!word_.compare_exchange_weak(w, want));
    return true;
  }
  // UI thread: a click (replaces any ask, a pending click too), with who armed it.
  void Click(Value v, Src src) {
    v.src = src;
    word_.store(Codec::Pack(v));
  }
  // Either thread: drop the ask.
  void Clear() { word_.store(Codec::Pack(Value{})); }
  // Game thread: drop the ask only if it is still exactly `seen` (the mouse may have replaced it since the load).
  bool ClearIf(const Value& seen) {
    uint64_t expected = Codec::Pack(seen);
    return word_.compare_exchange_strong(expected, Codec::Pack(Value{}));
  }

 private:
  std::atomic<uint64_t> word_{Codec::Pack(Value{})};
};

class AskCell : public CellT<AskCodec> {
 public:
  using CellT::Aim;
  using CellT::Click;
  bool Aim(int target, Src src) { return Aim(Ask{target, 0}, src); }
  void Click(int target, Src src, uint32_t act = 1) { Click(Ask{target, act ? act : 1}, src); }
};
using KeyedCell = CellT<KeyedCodec>;

class CountCell {
 public:
  static constexpr int kNoLimit = 1 << 20;
  Count Load() const { return Unpack(word_.load()); }
  // UI thread: d notches, the total clamped to [lo, hi]. One word holds one source: notches the other source left are replaced,
  // not added to (an OS leftover is not carried into a script's notches, nor a script's into the OS mouse's).
  void Add(int d, Src src, int lo, int hi) {
    uint64_t w = word_.load();
    Count c;
    do {
      const Count old = Unpack(w);
      c = {std::clamp((old.src == src ? old.n : 0) + d, lo, hi), src};
    } while (!word_.compare_exchange_weak(w, Pack(c)));
  }
  void Set(int n, Src src) { word_.store(Pack({n, src})); }
  void Clear() { word_.store(Pack({})); }
  bool ClearIf(const Count& seen) {
    uint64_t expected = Pack(seen);
    return word_.compare_exchange_strong(expected, Pack({}));
  }
  // Game thread: the word, emptied (a back spent).
  Count Take() { return Unpack(word_.exchange(Pack({}))); }
  // Game thread: one notch spent toward 0; the sign of the notch spent (+1 / -1), 0 = none left.
  int SpendOne() {
    uint64_t w = word_.load();
    Count c;
    do {
      c = Unpack(w);
      if (c.n == 0) return 0;
    } while (!word_.compare_exchange_weak(w, Pack({c.n > 0 ? c.n - 1 : c.n + 1, c.src})));
    return c.n > 0 ? 1 : -1;
  }

 private:
  static uint64_t Pack(const Count& c) { return (uint64_t(uint32_t(c.n)) << 1) | uint64_t(c.src == Src::kScript); }
  static Count Unpack(uint64_t w) { return {int32_t(uint32_t(w >> 1)), w & 1 ? Src::kScript : Src::kOs}; }
  std::atomic<uint64_t> word_{Pack({})};
};

// The step's script check, the one form every group uses: one load gives the value and who armed it; `held(by_script)` true (a
// script runs and the OS mouse armed it) drops the word, and only if it is still the word read (a script's arm the UI thread
// wrote since is kept). `value` = what to act on (empty when dropped).
template <class V>
struct Seen {
  V value{};
  bool dropped = false;
};
template <class Cell, class Held>
inline auto Unheld(Cell& c, Held&& held) {
  Seen<decltype(c.Load())> s{c.Load()};
  if (held(s.value.scripted())) s.dropped = true, c.ClearIf(s.value), s.value = {};
  return s;
}

}  // namespace wwe2k14::mouse_ask
