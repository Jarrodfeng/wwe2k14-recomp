// S111 EVENTID review: the unit of src/event_bus_msgbox.h (pure: no SDK, no game). Built and run by tools\bus\msgbox_selftest.py.
// Drives NotePost (the post hook's note) and Fields (the msgbox line's extra keys, as events::Tick appends them) against synthetic guest
// words laid out as the game's: the manager pointer [0x839294BC], its state +16, the 56-byte event of sub_8291F5D8, the box's +1792 / +1800
// and its expanded text at +361 (one NUL-ended line per wrapped line, sub_829201D8's copy loop).
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>

#include "event_bus_msgbox.h"

using namespace wwe2k14::events::msgbox;

static int fails = 0;
static void Check(bool ok, const std::string& what, const std::string& got) {
  if (!ok) {
    ++fails;
    std::printf("FAIL: %s\n  got: %s\n", what.c_str(), got.c_str());
  }
}

struct Fake {
  std::map<uint32_t, uint8_t> b;
  uint8_t r8(uint32_t a) const { auto i = b.find(a); return i == b.end() ? 0 : i->second; }
  uint32_t r32(uint32_t a) const { return uint32_t(r8(a)) << 24 | uint32_t(r8(a + 1)) << 16 | uint32_t(r8(a + 2)) << 8 | r8(a + 3); }
  void w8(uint32_t a, uint8_t v) { b[a] = v; }
  void w32(uint32_t a, uint32_t v) { w8(a, uint8_t(v >> 24)); w8(a + 1, uint8_t(v >> 16)); w8(a + 2, uint8_t(v >> 8)); w8(a + 3, uint8_t(v)); }
  // the box's expanded text: each line NUL-ended, one after the other, the rest of the 1358 bytes zero (the post's slot 2 clears them)
  void Lines(uint32_t box, std::initializer_list<const char*> lines) {
    for (uint32_t i = 0; i < 1358; ++i) w8(box + kBoxChars + i, 0);
    uint32_t at = box + kBoxChars;
    for (const char* s : lines) {
      for (; *s; ++s) w8(at++, uint8_t(*s));
      w8(at++, 0);
    }
  }
  // an event as sub_8291F5D8 leaves it, then the caller's kind / text id / title / B
  void Event(uint32_t ev, uint32_t kind, uint32_t text, uint32_t title, uint32_t bflag) {
    w32(ev + kEvKind, kind);
    w32(ev + kEvText, text);
    w32(ev + 8, 0);
    w32(ev + kEvTitle, title);
    w32(ev + kEvB, bflag);
  }
};

static bool Has(const std::string& s, const std::string& w) { return s.find(w) != std::string::npos; }

int main() {
  const uint32_t box = 0x40100000u, ev = 0x70000100u, other = 0x40200000u;
  Fake m;
  m.w32(kBoxPtr, box);

  // 1. no post seen yet (a run that started with the box up, or the bus switched on late): the box's own words only
  m.w32(box + kState, 1);
  m.w32(box + kBoxText, 50017);
  m.w32(box + kBoxKind, 2);
  m.Lines(box, {"Plant one line here?"});
  std::string f = Fields(m, box, 1);
  Check(f == ", \"box_text_id\": 50017, \"box_kind_now\": 2, \"body\": \"Plant one line here?\"", "no post yet: the box's words only", f);

  // 2. a post the box takes (state 5 at entry): every post key, exactly as the line prints them
  m.w32(box + kState, 5);
  m.Event(ev, 2, 50017, 99999, 0);
  NotePost(m, box, ev, 0x82801F4Cu, 899);
  m.w32(box + kState, 1);
  f = Fields(m, box, 1);
  Check(f.rfind(", \"post_f\": 899, \"poster\": \"0x82801F4C\", \"text_id\": 50017, \"title_id\": 99999, \"b_allowed\": 0, \"box_kind\": 2, "
                "\"box_text_id\": 50017", 0) == 0, "a taken post: its keys first, in order", f);

  // 3. a post the box refuses (state 2 at entry: the post returns silently) does not rename the box that is up
  m.w32(box + kState, 2);
  m.Event(ev, 0, 50232, 99999, 1);
  NotePost(m, box, ev, 0x82268CE8u, 950);
  f = Fields(m, box, 2);
  Check(Has(f, "\"text_id\": 50017") && Has(f, "\"post_f\": 899") && !Has(f, "50232"), "a refused post (state 2) keeps the earlier one", f);

  // 4. a post on another object (not [0x839294BC]) never renames the one box the line reads
  m.w32(other + kState, 5);
  m.Event(ev, 0, 50113, 99999, 0);
  NotePost(m, other, ev, 0x82268CE8u, 960);
  f = Fields(m, box, 2);
  Check(Has(f, "\"text_id\": 50017") && !Has(f, "50113"), "a post on another object is not noted", f);

  // 5. state 0 (never posted) at entry is taken too; title and B come through
  m.w32(box + kState, 0);
  m.Event(ev, 0, 50232, 50053, 1);
  NotePost(m, box, ev, 0, 1000);
  m.w32(box + kState, 1);
  f = Fields(m, box, 1);
  Check(Has(f, "\"post_f\": 1000, \"poster\": \"0x00000000\", \"text_id\": 50232, \"title_id\": 50053, \"b_allowed\": 1, \"box_kind\": 0"),
        "state 0 at entry: taken; poster 0 = a host call", f);

  // 6. the box idle (5) or never posted (0): its words are stale, no box keys; the post keys stay
  f = Fields(m, box, 5);
  Check(Has(f, "\"text_id\": 50232") && !Has(f, "box_text_id") && !Has(f, "body"), "state 5: post keys only", f);
  f = Fields(m, 0, 1);
  Check(!Has(f, "box_text_id"), "no box pointer: no box keys", f);

  // 7. the body: the game wraps the text into NUL-ended lines; the body joins them with a space (the planted twin: a reader that stops at
  //    the first NUL says only the first line)
  m.Lines(box, {"A planted test text that", "wraps over three lines of", "the box."});
  f = Fields(m, box, 2);
  Check(Has(f, "\"body\": \"A planted test text that wraps over three lines of the box.\""), "wrapped lines are joined", f);

  // 8. at most 60 characters; no trailing space when the cut falls on a line end
  m.Lines(box, {"0123456789012345678901234567890123456789", "abcdefghijklmnopqrst", "UVWXYZ"});
  f = Fields(m, box, 2);
  Check(Has(f, "\"body\": \"0123456789012345678901234567890123456789 abcdefghijklmnopqrs\""), "the body is cut at 60 characters", f);
  m.Lines(box, {"01234567890123456789012345678901234567890123456789012345678", "next"});
  f = Fields(m, box, 2);
  Check(Has(f, "\"body\": \"01234567890123456789012345678901234567890123456789012345678\""), "no trailing space at the cut", f);

  // 9. a quote and a backslash are escaped; a byte outside printable ASCII ends the body (the encoding past ASCII is not read)
  m.Lines(box, {"Say \"yes\" \\ or no", "caf\xE9 x"});
  f = Fields(m, box, 2);
  Check(Has(f, "\"body\": \"Say \\\"yes\\\" \\\\ or no caf\""), "escapes; a non-ASCII byte ends the body", f);

  // 10. an empty text (the box has no string: +1960 unset or GetString returned none): no body key
  m.Lines(box, {});
  f = Fields(m, box, 2);
  Check(!Has(f, "body"), "no text: no body key", f);

  std::printf("msgbox unit: %d failures\n", fails);
  return fails ? 1 : 0;
}
