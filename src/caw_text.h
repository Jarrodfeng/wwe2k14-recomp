// wwe2k14 - the Create a Superstar editor's drawn state, read from a frame's text runs (S101 lane 118, N2 / L-6, docs/research/s101/N2_EDITOR_DRIVER.md).
// No game, no SDK, no Windows includes (the offline test tools/n2/caw_text_test.cpp links this header against a capture; the game exe reaches it through
// src/caw_live.h and one call in src/renderer_adapter/live.cpp's frame path).
//
// ReadCawState(frame) -> State: what the editor shows, from the draws the frame already holds:
//   seq / seq76   "screen seq=76" in the widget string of the text draws (names.h section 64): the game's sequence id, no memory peek
//   title         the glyph run at (140, 58)                                    [the drop shadow is at (138, 56): another place, never read]
//   rows          the glyph runs at x 144, y = 118 + 24 k, indexed by k           [a row sliding into place (a page change, 5 frames) is off the grid: not read]
//   hot           the one row whose text colour is red: the draw's VERTEX-shader constant bank, vec4 register 1 (r >= 0.15, g and b <= 0.25 r)
//   tab           the red one of the four 16 px sprite dots at x 362 + 16 k, y 66 (class sprite; VS bank register 1 r >= 0.6, g and b <= 0.25 r)
// The same rules, field for field, as tools/n2/caw_read.py (the gate compares them on every frame of the kept walks).
// The run strings exist only while labels are on (origin::g_labels_wanted): a frame without them reads has_text = false, "no text", never a guess.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>


namespace wwe2k14::caw {

// The planted twins' knobs only (tools/n2/caw_text_test.cpp --plant NAME); the shipped defaults are Options{}.
struct Options {
  bool ps_bank = false;     // twin: the pixel-shader bank read instead of the vertex-shader bank
  float min_r = 0.05f;      // twin: 0.3f (the first rule, lost the highlight at the pulse's low; the review's floor: the pulse goes to 0.165 on the kept walk)
  float ratio = 0.25f;
  bool white = false;       // twin: every colour reads as 1, 1, 1
  bool strip_runs = false;  // twin: the frame read as if section 69 were absent
};

struct State {
  uint64_t guest = 0;
  bool has_text = false;
  int seq = -1;
  bool seq76 = false;
  std::string title;
  std::vector<std::string> rows;   // indexed by k; "" where row k is not drawn
  std::vector<float> row_r, row_g, row_b;   // each row's text colour (VS bank register 1), finite-clamped: the driver tells grey (disabled) and amber (ACCEPT) rows by them
  bool complete = false;           // rows k = 0..n-1 with no gap, n >= 1
  int hot = -1;                    // the one hot row; -1 none, -2 more than one
  int hot_n = 0;
  float hot_r = 0;
  int tab = -1;                    // the red dot 0-3; -1 none, -2 more than one
  int dots = 0;                    // how many of the four dots are drawn
  bool flash = false;              // set by Flash(): the hot row changed or its red jumped by > 0.1 since the state before
};

using ReadGeometry = std::function<bool(uint64_t offset, uint32_t bytes, std::vector<uint8_t>& out)>;

inline bool IsHot(const float* c, const Options& o) { return c[0] >= o.min_r && c[1] <= o.ratio * c[0] && c[2] <= o.ratio * c[0]; }
inline bool IsRedDot(const float* c) { return c[0] >= 0.6f && c[1] <= 0.25f * c[0] && c[2] <= 0.25f * c[0]; }
inline bool Near(float a, float b, float e = 0.6f) { return std::fabs(a - b) <= e; }
inline float Fin(float v) { return std::isfinite(v) ? v : 0.0f; }

// The hot row changed, or its red jumped up by more than 0.1, between two states (a move shows as one frame at r 0.92).
inline bool Flash(const State& prev, const State& cur) {
  return cur.hot >= 0 && prev.hot >= 0 && (cur.hot != prev.hot || cur.hot_r - prev.hot_r > 0.1f);
}

inline std::string Line(const State& s) {
  char head[160];
  std::snprintf(head, sizeof(head), "%llu\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%.3f\t%d\t%d\t", (unsigned long long)s.guest, s.has_text ? 1 : 0, s.seq, s.seq76 ? 1 : 0,
                s.complete ? 1 : 0, s.hot, s.hot_n, s.tab, s.hot_r, s.dots, int(s.rows.size()));
  std::string out = head;
  out += s.title;
  for (size_t k = 0; k < s.rows.size(); ++k) {
    char r[64];
    std::snprintf(r, sizeof(r), "\t%.3f,%.3f,%.3f\t", s.row_r[k], s.row_g[k], s.row_b[k]);
    out += r;
    out += s.rows[k];
  }
  return out;
}

inline void JsonString(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
    else out += char(c);   // UTF-8 bytes pass through
  }
  out += '"';
}

inline std::string Json(const State& s) {
  char b[200];
  std::string o = "{";
  std::snprintf(b, sizeof(b), "\"guest\":%llu,\"has_text\":%s,\"seq\":%d,\"seq76\":%s,\"complete\":%s,\"hot\":%d,\"hot_n\":%d,\"hot_r\":%.3f,\"tab\":%d,\"dots\":%d,\"flash\":%s,\"title\":",
                (unsigned long long)s.guest, s.has_text ? "true" : "false", s.seq, s.seq76 ? "true" : "false", s.complete ? "true" : "false", s.hot, s.hot_n,
                s.hot_r, s.tab, s.dots, s.flash ? "true" : "false");
  o += b;
  JsonString(o, s.title);
  o += ",\"rows\":[";
  for (size_t k = 0; k < s.rows.size(); ++k) {
    if (k) o += ',';
    JsonString(o, s.rows[k]);
  }
  o += "]";
  const std::vector<float>* cols[3] = {&s.row_r, &s.row_g, &s.row_b};
  const char* names[3] = {"row_r", "row_g", "row_b"};
  for (int c = 0; c < 3; ++c) {   // S101 lane 118 review: the driver needs each row's colour (grey / amber rows), which the first Json() left out
    o += ",\"" + std::string(names[c]) + "\":[";
    for (size_t k = 0; k < cols[c]->size(); ++k) {
      char b2[32];
      std::snprintf(b2, sizeof(b2), "%s%.3f", k ? "," : "", double((*cols[c])[k]));
      o += b2;
    }
    o += "]";
  }
  o += "}";
  return o;
}

// ---- the live store: the states the game's frame path read while the `!caw` verb is on (src/caw_live.h answers from it) --------------------------
inline std::atomic<bool> g_on{false};
inline std::atomic<int64_t> g_last_read_ms{0};   // steady-clock ms of the newest `on` / `state` / `since` (the auto-off clock)
inline void (*g_auto_off)() = nullptr;           // set by src/caw_live.h: the same as `!caw off` (the labels back to what they were)
constexpr int64_t kIdleMs = 30000;               // no read for this long: the verb switches itself off (a driver that died must not leave labels on)
inline int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline std::mutex g_mu;
inline std::deque<State> g_ring;       // newest last, at most kRing
inline uint64_t g_dropped = 0;         // states pushed out of the ring unread (the client polls too slowly)
inline uint64_t g_frames = 0;          // frames read since the verb went on
constexpr size_t kRing = 512;

// The live frame path calls this for each frame it parses while g_on is set (src/renderer_adapter/live.cpp, S101 lane 118).
inline std::string Since(uint64_t gf, size_t max_states) {
  std::lock_guard<std::mutex> lock(g_mu);
  std::string out = "[";
  size_t n = 0;
  for (const State& s : g_ring) {
    if (s.guest <= gf) continue;
    if (n >= max_states) break;
    if (n) out += ',';
    out += Json(s);
    ++n;
  }
  return out + "]";
}

}  // namespace wwe2k14::caw
