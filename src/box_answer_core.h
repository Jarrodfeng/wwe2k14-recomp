// S111 BOOTPROMPT: the standing answers of the input script's `answer_box ID BUTTON [NOTE]` verb. Pure (no SDK, no guest memory): the
// script hands it one reading of the game's message box per guest frame and does what it returns (press / release / log). Unit:
// tools\input_scripts\box_answer_unit.cpp.
//
// The box (docs/research/s110/MSGBOX.md): state [0x839294BC]+16 is 2 while the box waits for an answer; its text id is +1792 (the
// states.toml words `msgbox` and `msgbox_text`). A box whose id the table holds is answered with the table's button once it has
// waited kSeenFrames frames (the reads are not synchronised with the guest) and the pad is idle. The press is held kHoldFrames and
// released; when the box still waits kRetryGap frames after the release the press is made again (kMaxPresses in all), then the box
// is left alone (one warning). A box the table does not hold is logged once per appearance and never touched.
//
// DATA SAFETY (S111 BOOTPROMPT review; docs/research/s111/FOREIGNSAVE.md): a press is made only when the box's kind and cursor (states
// msgbox_kind +1800 and msgbox_button +64) were read and RefuseWhy passes them. A YES / NO box (kind 2 / 3) is answered only by A or B
// alone and only while its cursor is on NO: the boot's box 50331 ("... remove this unusable data by overwriting the save data?") is
// such a box, and its job (sub_8291B110 state 6) reads the answer from the cursor (sub_82920860: cursor ^ 1), not from the button, so YES
// goes on to the save write whichever button closes the box. A list box (kind 4 / 5) is never answered (its answer is a row the table
// cannot name). A refused box gets one warning and is left for the route until it goes away. The press also waits until the pad has
// been idle kSeenFrames reads in a row with the box answerable (a release of the route's own press may not have reached the game yet).
//
// Why a standing answer and not a press line: the box comes at a frame the route cannot name (a save that needs DLC packs the run
// does not offer opens box 50235 during boot; a good save never opens it), and the script's `wait_file` open count must not be
// disturbed to wait for it (src/input_script.h: the answer moves no sync mark).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wwe2k14::box_answer {

constexpr uint32_t kBoxWaiting = 2;   // [0x839294BC]+16: waiting for an answer
constexpr uint32_t kSeenFrames = 2;   // frames the box waits before the first press
constexpr uint32_t kHoldFrames = 6;   // frames the button is held
constexpr uint32_t kRetryGap = 30;    // frames after the release before the next press
constexpr uint32_t kMaxPresses = 10;  // presses per box
constexpr uint32_t kMaxUnlistedLogs = 8;
constexpr uint16_t kButtonA = 0x1000;  // XINPUT masks (the script's ParseButtons names A / B)
constexpr uint16_t kButtonB = 0x2000;
constexpr uint32_t kCursorNo = 1;      // [0x839294BC]+64 on a YES / NO box: 0 YES, 1 NO (the box opens on NO; MSGBOX claims 6 / 7)

// The box's kind and cursor as read this frame (BoxWatch reads them only while a listed box waits).
struct Choice {
  bool readable = false;  // both words were read
  uint32_t kind = 0;      // [0x839294BC]+1800: 0 / 1 text + OK, 2 / 3 YES / NO, 4 / 5 list, 6 / 7 no input
  uint32_t cursor = 0;    // [0x839294BC]+64 (kinds 2 / 3)
};

// Why a press of `buttons` may not answer this box (nullptr = it may).
inline const char* RefuseWhy(uint16_t buttons, const Choice& c) {
  if (!c.readable) return "its kind / cursor could not be read";
  if (c.kind == 2 || c.kind == 3) {
    if (buttons != kButtonA && buttons != kButtonB) return "a YES / NO box is answered only by A or B alone (a direction could move the cursor to YES)";
    if (c.cursor != kCursorNo) return "a YES / NO box whose cursor is not on NO (its job reads YES from the cursor whichever button closes it)";
    return nullptr;
  }
  if (c.kind == 4 || c.kind == 5) return "a list box (its answer is a row the table cannot name)";
  if (c.kind > 7) return "an unknown box kind";
  return nullptr;
}

struct Entry {
  uint32_t id = 0;
  uint16_t buttons = 0;  // the XINPUT mask the script's ParseButtons made of `button`
  std::string button;    // as written in the table (A, B, START ...), for the log
  std::string note;      // what the box is (for the log)
};

struct Act {
  enum Kind { kNone, kPress, kRelease } kind = kNone;
  uint16_t buttons = 0;  // kPress / kRelease: the mask
  std::string log;       // a line for the log ("" = none)
  bool warn = false;     // log as a warning
};

class Answerer {
 public:
  // The table's one place is tools\input_scripts\nav\boot_boxes.txt; a repeated id replaces the earlier row.
  void Add(const Entry& e) {
    for (Entry& x : table_)
      if (x.id == e.id) {
        x = e;
        return;
      }
    table_.push_back(e);
  }
  bool Empty() const { return table_.empty(); }
  bool Listed(uint32_t id) const { return Find(id) != nullptr; }
  void Reset() { *this = Answerer(); }

  // One call per guest frame. `readable`: the box words could be read (a null box pointer = not readable = no box).
  // `pad_idle`: the script holds no button (a press of its own is never overlapped). `choice`: the box's kind and cursor (read while a
  // listed box waits; RefuseWhy judges them).
  Act Tick(uint64_t frame, bool readable, uint32_t box_state, uint32_t box_id, bool pad_idle, const Choice& choice) {
    Act a;
    const bool waiting = readable && box_state == kBoxWaiting;
    if (phase_ == kHeld) {
      if (frame - t_ < kHoldFrames) return a;
      phase_ = kSettle;
      t_ = frame;
      a.kind = Act::kRelease;
      a.buttons = cur_.buttons;
      return a;
    }
    if (phase_ == kSettle || phase_ == kGaveUp) {
      if (!waiting || box_id != cur_.id) {  // the box went away (answered), or another box took its place between two reads
        if (phase_ == kSettle)
          a.log = "boot: box " + std::to_string(cur_.id) + " answered " + cur_.button + (cur_.note.empty() ? "" : " (" + cur_.note + ")") +
                  " after " + std::to_string(presses_) + " press(es) (frame " + std::to_string(frame) + ")";
        ResetBox();
        return a;
      }
      if (phase_ == kGaveUp) return a;
      if (frame - t_ < kRetryGap) return a;
      if (presses_ >= kMaxPresses) {
        phase_ = kGaveUp;
        a.warn = true;
        a.log = "boot: box " + std::to_string(cur_.id) + " still waits after " + std::to_string(presses_) + " presses of " + cur_.button +
                ": left alone (frame " + std::to_string(frame) + ")";
        return a;
      }
      phase_ = kIdle;  // press again below
    }
    // kIdle
    if (!waiting) {
      ResetBox();
      return a;
    }
    if (seen_ == 0 || box_id != last_id_) {
      seen_ = 0;
      ok_ = 0;
      last_id_ = box_id;
    }
    ++seen_;
    const Entry* e = Find(box_id);
    if (!e) {
      if (seen_ == kSeenFrames && unlisted_logged_ < kMaxUnlistedLogs) {
        ++unlisted_logged_;
        a.log = "boot: box " + std::to_string(box_id) + " met, not in the answer table: left for the route (frame " + std::to_string(frame) + ")";
      }
      return a;
    }
    if (!pad_idle) {  // the route's own press: never overlapped, and a box the route is driving is not judged
      ok_ = 0;
      return a;
    }
    if (const char* why = RefuseWhy(e->buttons, choice)) {
      cur_ = *e;
      phase_ = kGaveUp;
      a.warn = true;
      a.log = "boot: box " + std::to_string(box_id) + " (kind " + (choice.readable ? std::to_string(choice.kind) : std::string("?")) + ", cursor " +
              (choice.readable ? std::to_string(choice.cursor) : std::string("?")) + ") not answered " + e->button +
              (e->note.empty() ? "" : " (" + e->note + ")") + ": " + why + "; left for the route (frame " + std::to_string(frame) + ")";
      return a;
    }
    if (++ok_ < kSeenFrames) return a;
    ok_ = 0;
    cur_ = *e;
    ++presses_;
    t_ = frame;
    phase_ = kHeld;
    a.kind = Act::kPress;
    a.buttons = e->buttons;
    return a;
  }

 private:
  enum Phase { kIdle, kHeld, kSettle, kGaveUp };
  const Entry* Find(uint32_t id) const {
    for (const Entry& x : table_)
      if (x.id == id) return &x;
    return nullptr;
  }
  void ResetBox() {
    phase_ = kIdle;
    seen_ = 0;
    ok_ = 0;
    presses_ = 0;
    last_id_ = 0;
  }
  std::vector<Entry> table_;
  Phase phase_ = kIdle;
  Entry cur_;
  uint64_t t_ = 0;
  uint32_t seen_ = 0, presses_ = 0, last_id_ = 0, unlisted_logged_ = 0;
  uint32_t ok_ = 0;  // reads in a row with the pad idle and the box answerable (RefuseWhy passed)
};

}  // namespace wwe2k14::box_answer
