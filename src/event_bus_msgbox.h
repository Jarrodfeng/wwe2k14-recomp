#pragma once
// wwe2k14 - S111 EVENTID: the identity of a `msgbox` bus line (src/event_bus.h). The line used to say only {"state": 1, "from": 5}; which box
// it was had to be read from the game's code (probe FOREIGNSAVE). Two sources, both reads of the game's own words:
//   - the post: src/msgbox_post_hook.h hooks the message manager's post routine sub_8291FCA0 (slot 27, +108; docs/formats/message_catalogue.md
//     sections 1 / 2) at its entry and notes the event the caller built: +0 kind, +4 text id (99999 = none), +12 title id (99999 = the default
//     ATTENTION), +16 B allowed; the poster is the guest return address (ctx.lr = the instruction after the call: the callers reach the post
//     through the vtable, `bctrl`). Only a post on [0x839294BC] that the box takes (state 0 or 5 at entry; the post drops the others silently)
//     is kept, so a refused post never renames the box that is up.
//   - the box itself, at the Tick that sees the state change: +1792 text id, +1800 kind, and the expanded body text at +361 (MSGBOX claim 11).
//     The post expands it before it returns (its slot 88 sub_82920658 calls slot 92 sub_829201D8), one byte a character, and wrapped: each
//     line NUL-ended, one after the other (sub_829201D8 +0x338..+0x3CC; kinds 4 / 5 append the caller's rows the same way), the rest of the
//     1358 bytes zero (the post's slot 2 sub_8291F630 clears them). The body joins the lines with a space: printable ASCII only, the first
//     60 characters; empty when the box has no text (+1960 unset, or GetString gave none) or it starts outside ASCII. Nothing is invented: no text, no key.
// New keys of the line (the old ones, state and from, are unchanged): post_f, poster, text_id, title_id, b_allowed, box_kind (from the post), box_text_id, box_kind_now, body (from the box).
// No SDK here: the guest reads come in as `mem` (a reader with r8 / r32), so a host unit can drive it.
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace wwe2k14::events::msgbox {

constexpr uint32_t kBoxPtr = 0x839294BC;     // the one message manager
constexpr uint32_t kState = 16;              // +16: 0 never posted, 1 opening, 2 waiting, 3 answered, 4 closing, 5 idle
constexpr uint32_t kBoxText = 1792, kBoxKind = 1800, kBoxChars = 361;
constexpr uint32_t kEvKind = 0, kEvText = 4, kEvTitle = 12, kEvB = 16;  // the 56-byte event of sub_8291F5D8
constexpr size_t kBodyMax = 60;
constexpr uint32_t kBoxCharsLen = 1358;  // the text area +361..+1718 (sub_8291F630 clears 1358 bytes; sub_829201D8 writes below +1719)

struct Post {
  bool have = false;
  uint64_t frame = 0;     // the owner update's frame the post was made in
  uint32_t poster = 0;    // the guest return address of the post call (0 = a host call: our own box)
  uint32_t kind = 0, text = 0, title = 0, b = 0;
};

inline std::mutex g_mutex;
inline Post g_post;

inline bool Takes(uint32_t state) { return state == 0 || state == 5; }

// The post routine's entry: the event the caller built (read before the original runs). mgr = the post's r3: only a post on the one box the
// line reads ([0x839294BC]) is noted (the post sits in two vtables, the box's 0x82047548 and its base class 0x820473E8), and only when that
// box takes it: the post tests the state it loaded at its entry (r29 = [r3+16], the test at +D0..+DC).
template <class Mem>
inline void NotePost(const Mem& mem, uint32_t mgr, uint32_t ev, uint32_t lr, uint64_t frame) {
  if (mgr == 0 || mgr != mem.r32(kBoxPtr) || !Takes(mem.r32(mgr + kState))) return;
  Post p;
  p.have = true;
  p.frame = frame;
  p.poster = lr;
  p.kind = mem.r32(ev + kEvKind);
  p.text = mem.r32(ev + kEvText);
  p.title = mem.r32(ev + kEvTitle);
  p.b = mem.r32(ev + kEvB);
  std::lock_guard<std::mutex> lock(g_mutex);
  g_post = p;
}

// The box's expanded body text as one line: the wrapped lines (a NUL ends a line; two in a row, or a byte outside printable ASCII, end the
// text) joined with a space, at most `max` chars. r8(addr) reads one guest byte. ONE reader for every user (the event line here, the `home`
// route's box text in src\menu_home.h): S111 EVENTID review: a first-NUL reader kept only the box's first line.
template <class R8>
inline std::string BoxBody(R8 r8, uint32_t box, size_t max) {
  std::string body;
  auto printable = [](uint8_t c) { return c >= 0x20 && c < 0x7F; };
  for (uint32_t i = 0; i < kBoxCharsLen && body.size() < max; ++i) {
    const uint8_t c = r8(box + kBoxChars + i);
    if (c == 0 && !body.empty() && i + 1 < kBoxCharsLen && printable(r8(box + kBoxChars + i + 1))) {
      body += ' ';
      continue;
    }
    if (!printable(c)) break;
    body += char(c);
  }
  while (!body.empty() && body.back() == ' ') body.pop_back();
  return body;
}

inline std::string JsonText(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o;
}

// The extra keys (a JSON fragment starting with ", ") of a msgbox line whose box now holds `state`. box = [0x839294BC] (0 = none).
template <class Mem>
inline std::string Fields(const Mem& mem, uint32_t box, int64_t state) {
  Post p;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    p = g_post;
  }
  std::string o;
  char b[160];
  if (p.have) {
    std::snprintf(b, sizeof b, ", \"post_f\": %llu, \"poster\": \"0x%08X\", \"text_id\": %u, \"title_id\": %u, \"b_allowed\": %u, \"box_kind\": %u",
                  (unsigned long long)p.frame, p.poster, p.text, p.title, p.b, p.kind);
    o += b;
  }
  if (box && state >= 1 && state <= 4) {  // the box's words are valid only while it is not 0 / 5 (MSGBOX claim 4)
    std::snprintf(b, sizeof b, ", \"box_text_id\": %u, \"box_kind_now\": %u", mem.r32(box + kBoxText), mem.r32(box + kBoxKind));
    o += b;
    const std::string body = BoxBody([&](uint32_t a) { return mem.r8(a); }, box, kBodyMax);
    if (!body.empty()) o += ", \"body\": \"" + JsonText(body) + "\"";
  }
  return o;
}

}  // namespace wwe2k14::events::msgbox
