// screen_planes_unit: the offline proof of S103 lane M, the stage screens' live PlaneSource (docs\renderer\STAGE_LIVE_WRITERS.md section 2b). 0 game runs, no SDK, no game memory.
//   screen_planes_unit [--plant NAME]
// It runs the SHIPPED code: the flush copy, the channel -> set chain and the store (src\scene_live\screen_planes_core.h), the render-side PlaneSource and the latch-side rows
// (screen_planes_contrib.h), the flush entry's mode gate (screen_planes_hook.h), the stage-fx contributor's screen rows, and the YuvScreenFeed's shared conversion (screen_feed_yuv.h) against a FAKE GUEST
// built from the offsets the listings give (screen_planes_core.h header: the titan manager T -> controller -> slot record -> movie -> display set with the BINKFRAMEBUFFERS block).
// THE ORACLE is a pattern per (movie, buffer, frame): Y(x, y) = (3x + 5y + 40 movie + 17 buffer + 7 frame) & 255, the chroma and alpha planes analogous, so a wrong movie, a wrong half of the
// double buffer, a frame too old, a swapped chroma plane or a wrong pitch each shows as a different byte at a named place.
// A plant is a FAULT in the code under test (screen_planes_core.h Plants) or in the input; each must make a NAMED check fail (exit 1):
//   swap_channels      channels 1 and 2 are resolved to each other's movie (a screen bound to the WRONG MOVIE SLOT: the "reversed / wrong-surface" class)   -> "bind.key_to_movie"
//   wrong_buffer       the other half of the display double buffer is copied                                                                              -> "copy.display_buffer"
//   ignore_pitch       rows are read as if pitch == width                                                                                                  -> "copy.pitch"
//   swap_chroma        data planes 1 and 2 in the old wrong order                                                                                          -> "copy.chroma_order"
//   lazy_copy          the "copy" keeps a view of the guest bytes (tears when the decoder rewrites the source)                                              -> "copy.stable"
//   unbound_falls_back a key with no binding shows the first bound key's movie                                                                            -> "bind.unbound_none"
//   ignore_serial      the row's serial is ignored (always the newest frame)                                                                              -> "serial.exact"
//   ignore_state       a channel whose record is not ready (state != 1) is treated as ready                                                                -> "bind.not_ready_not_copied"
//   banner_to_ch5      the default table binds the banner band 807 to channel 5 (the UI nameplate movie)                                                  -> "bind.default_table"
//   panels_ch2         the default table binds the panels 801 802 806 808 809 to channel 2 (the mini-tron movie) instead of channel 1                       -> "bind.panels_channel1"
//   size_ignored       the expected-size check is skipped (an alias frame of another size is copied and given a row)                                         -> "bind.expected_size"
//   stamp_always       the decision input "screens" is stamped though a shown screen has no row                                                            -> "screens.complete_gate"
//   gate_800           the gate waits for screen 800 too (the front end owns it)                                                                          -> "screens.complete_gate"
//   stage_ignored      the flush copies with no stage object live                                                                                          -> "copy.needs_stage"
//   show_unread        S103 SCF: the stage's show bits cannot be read (the fixed sets by look: the gate waits for screens the game switched off)                -> "show.read_bits" + "show.gate_follows_bits"
//   art_erased         S103 SCF: the live loader erases the art slots 301 / 302 / 304 (the pre-SCF rule: black quads over the art the game shows)               -> "show.loader_keeps_art"
//   idle_black         S103 SCF: a shown screen with no movie is painted black in the match look (the pre-SCF rule)                                           -> "show.idle_draw"
//   arena_ignored      S111 TRONKEY: the latch never hands the binding the stage's arena (a created arena keeps the shipped key -> channel table)              -> "bind.arena_table"
//   tron_by_key        S111 TRONLIVE: "a tron plays" = a row for 804 / 807 (the shipped keys; a created arena's panel / wall movies) instead of the tron's channel  -> "screens.tron_by_channel"
//   look_by_remap      S112 STAGEBLACK: the screens' look is "a light set is remapped" (set 500 left by the entrance) instead of the match phase word            -> "screens.look_phase"
//   titan_unread       S112 FREEZETRON: the latch never reads the game's titan state (a paused movie has no row: the walls take the grab)                    -> "screens.paused_movie_holds"
//   titan_ignored      S112 FREEZETRON: every bound channel counts as shown whatever its titan state (a released movie keeps its row)                       -> "screens.released_movie_grab"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/assets/load_plants.h"   // S103 SCF
#include "../../src/renderer_scene/rows_stage_fx.h"
#include "../../src/renderer_scene/screen_feed_yuv.h"
#include "../../src/renderer_scene/screen_idle_rows.h"
#include "../../src/scene_live/safe_guest_pages.h"   // S108 RDS: ReadRows (the game's plane read)
#include "../../src/scene_live/screen_planes_contrib.h"
#include "../../src/scene_live/screen_planes_hook.h"
#include "../../src/scene_live/stage_fx_contrib.h"

using namespace rdr_scene;
using rdr_scene::live::Counters;
using rdr_scene::live::FrameInfo;
namespace scr = rdr_scene::live::screens;
namespace sfx = rdr_scene::live::stagefx;

static int g_fail = 0, g_checks = 0;
static std::string g_plant;
static bool Plant(const char* n) { return g_plant == n; }
static void Check(bool ok, const char* name, const std::string& why = "") {
  ++g_checks;
  std::printf("%s  %-34s %s\n", ok ? "PASS" : "FAIL", name, why.c_str());
  if (!ok) ++g_fail;
}

// ---- the fake guest: header words (host order, read back big-endian) + byte regions for the planes
struct Region {
  uint32_t base = 0;
  std::vector<uint8_t> bytes;
};
struct Guest {
  std::map<uint32_t, uint32_t> words;
  std::vector<Region> regions;
  void Put(uint32_t a, uint32_t v) { words[a] = v; }
  bool Read(uint32_t a, void* dst, size_t n) const {
    auto* p = static_cast<uint8_t*>(dst);
    for (const Region& r : regions)
      if (a >= r.base && uint64_t(a) + n <= uint64_t(r.base) + r.bytes.size()) {
        std::memcpy(p, r.bytes.data() + (a - r.base), n);
        return true;
      }
    if ((a & 3) || (n & 3)) return false;
    for (size_t i = 0; i < n; i += 4) {
      auto it = words.find(a + uint32_t(i));
      if (it == words.end()) return false;
      const uint32_t be = sfx::Swap32(it->second);
      std::memcpy(p + i, &be, 4);
    }
    return true;
  }
  Region& Alloc(uint32_t base, size_t n) {
    regions.push_back(Region{base, std::vector<uint8_t>(n, 0)});
    return regions.back();
  }
  Region* Find(uint32_t base) {
    for (Region& r : regions)
      if (r.base == base) return &r;
    return nullptr;
  }
};
static Guest g_guest;
static bool ReadThunk(uint32_t a, void* dst, size_t n) { return g_guest.Read(a, dst, n); }

// ---- the layout: T (titan manager) -> controller -> slot record -> movie -> display set
static constexpr uint32_t kT = 0x40100000, kCtrl = 0x40200000;
static constexpr uint32_t kW = 64, kH = 40, kCW = 32, kCH = 20, kPitchY = 96, kPitchC = 64, kBufs = 2;
static uint32_t MovieOfSlot(uint32_t slot) { return 0x40300000 + slot * 0x1000; }
static uint32_t SetOfSlot(uint32_t slot) { return 0x40400000 + slot * 0x1000; }
static uint32_t PlanePtr(uint32_t slot, uint32_t buf, uint32_t k) { return 0x50000000 + slot * 0x100000 + buf * 0x40000 + k * 0x10000; }
static uint32_t PitchOf(uint32_t k) { return (k == 0 || k == 3) ? kPitchY : kPitchC; }

// pattern oracle
static uint8_t Pat(uint32_t k, uint32_t x, uint32_t y, uint32_t slot, uint32_t buf, uint32_t frame) { return uint8_t(3 * x + 5 * y + 40 * slot + 17 * buf + 7 * frame + 11 * k); }

static void BuildSet(uint32_t slot, bool alpha) {
  const uint32_t S = SetOfSlot(slot);
  g_guest.Put(S + 128, kBufs);
  g_guest.Put(S + 132, kW), g_guest.Put(S + 136, kH), g_guest.Put(S + 140, kCW), g_guest.Put(S + 144, kCH);
  g_guest.Put(S + 148, 0);
  for (uint32_t b = 0; b < kBufs; ++b)
    for (uint32_t k = 0; k < 4; ++k) {
      const uint32_t base = S + 152 + 12 * k + 48 * b;
      const bool present = k < 3 || alpha;
      g_guest.Put(base, present ? 1 : 0);
      g_guest.Put(base + 4, present ? PlanePtr(slot, b, k) : 0);
      g_guest.Put(base + 8, present ? PitchOf(k) : 0);
      if (present) g_guest.Alloc(PlanePtr(slot, b, k), size_t(PitchOf(k)) * kH);
    }
}
// The decoder's present: toggle, write the new frame into the display buffer, then the game's flush is called.
static void Decode(uint32_t slot, uint32_t buf, uint32_t frame, bool alpha) {
  g_guest.Put(SetOfSlot(slot) + 148, buf);
  g_guest.Put(MovieOfSlot(slot) + 192, buf);   // the toggle the present flipped (sub_827E0018 0x827E0098): equal to the set index at every real flush
  for (uint32_t k = 0; k < (alpha ? 4u : 3u); ++k) {
    Region* r = g_guest.Find(PlanePtr(slot, buf, k));
    const uint32_t w = (k == 0 || k == 3) ? kW : kCW, h = (k == 0 || k == 3) ? kH : kCH;
    for (uint32_t y = 0; y < h; ++y)
      for (uint32_t x = 0; x < w; ++x) r->bytes[size_t(y) * PitchOf(k) + x] = Pat(k, x, y, slot, buf, frame);
    for (uint32_t y = 0; y < h; ++y)   // the pitch padding holds a marker that must never be copied
      for (uint32_t x = w; x < PitchOf(k); ++x) r->bytes[size_t(y) * PitchOf(k) + x] = 0xEE;
  }
}
static void Scribble(uint32_t slot) {   // the decoder rewriting the source after our copy
  for (uint32_t b = 0; b < kBufs; ++b)
    for (uint32_t k = 0; k < 4; ++k)
      if (Region* r = g_guest.Find(PlanePtr(slot, b, k))) std::fill(r->bytes.begin(), r->bytes.end(), uint8_t(0x5A));
}
static void OpenChannel(uint32_t ch, uint32_t slot, uint32_t state = 1) {
  g_guest.Put(kT + 84 * ch + 32, slot);
  const uint32_t rec = kCtrl + 2144 + 32 * slot;
  g_guest.Put(rec + 4, state);
  g_guest.Put(rec + 28, MovieOfSlot(slot));
  g_guest.Put(MovieOfSlot(slot) + 36, SetOfSlot(slot));
}
// S112 FREEZETRON: the game finds a screen channel's titan record by its word +32 (sub_827FA158: the first of records 0..5 whose +32 is the channel) and reads its state +72; this writes the state
// there. (The unit's world maps channel -> slot through record `ch`'s +32, SetOfChannel's chain, so the record found here is another one; every titan opener the game has writes +32 = the record's own
// index, sub_827FABA0 +A8..+B4 / sub_827FAE08 +AC..+B4 with the request's +40 = 0x7FFFFFFF from sub_82344228 or the record's own number.)
static void TitanState(uint32_t channel, uint32_t state) {
  for (uint32_t i = 0; i < 6; ++i) {
    const auto it = g_guest.words.find(kT + 84 * i + 32);
    if (it != g_guest.words.end() && it->second == channel) {
      g_guest.Put(kT + 84 * i + 72, state);
      return;
    }
  }
}

static bool MatchesFrame(const scr::Frame& f, uint32_t slot, uint32_t buf, uint32_t frame, bool alpha, std::string* why = nullptr) {
  auto bad = [&](const char* what, uint32_t x, uint32_t y) {
    if (why) *why = std::string(what) + " at " + std::to_string(x) + "," + std::to_string(y);
    return false;
  };
  if (f.w != kW || f.h != kH || f.cw != kCW || f.ch != kCH || f.y.size() != size_t(kW) * kH || f.cb.size() != size_t(kCW) * kCH) return bad("size", f.w, f.h);
  for (uint32_t y = 0; y < kH; ++y)
    for (uint32_t x = 0; x < kW; ++x) {
      if (f.y[size_t(y) * kW + x] != Pat(0, x, y, slot, buf, frame)) return bad("y", x, y);
      if (alpha && f.a[size_t(y) * kW + x] != Pat(3, x, y, slot, buf, frame)) return bad("a", x, y);
    }
  for (uint32_t y = 0; y < kCH; ++y)
    for (uint32_t x = 0; x < kCW; ++x) {
      if (f.cb[size_t(y) * kCW + x] != Pat(2, x, y, slot, buf, frame)) return bad("cb", x, y);
      if (f.cr[size_t(y) * kCW + x] != Pat(1, x, y, slot, buf, frame)) return bad("cr", x, y);
    }
  return true;
}

static uint64_t g_now = 1000;
static int g_hook_calls = 0;

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i)
    if (!std::strcmp(argv[i], "--plant") && i + 1 < argc) g_plant = argv[++i];
  scr::g_now = +[]() -> uint64_t { return g_now; };

  // The world: channel 1 -> controller slot 2 (movie A, no alpha), channel 2 -> slot 4 (movie B, with alpha), channel 3 -> slot 5 opened but NOT ready (state 0).
  g_guest.Put(sfx::kStageModels, 0);   // (unused word so the map is never empty)
  g_guest.Put(scr::kTitanGlobal, kT);
  g_guest.Put(kT + 16, kCtrl);
  BuildSet(2, false);
  BuildSet(4, true);
  BuildSet(5, false);
  BuildSet(3, false);   // channel 0: the streamed titantron (320x320 in the game; the unit keeps the small test size)
  BuildSet(1, false);   // channel 5: the entrance UI movie
  OpenChannel(1, 2);
  OpenChannel(2, 4);
  OpenChannel(3, 5, 0);
  OpenChannel(0, 3);
  OpenChannel(5, 1);
  g_guest.Put(kT + 84 * 4 + 32, 0);   // record 4 unopened: +32 = 0, the manager constructor's value (sub_827FB358)
  for (uint32_t i = 0; i < 6; ++i) g_guest.Put(kT + 84 * i + 72, 5);   // S112 FREEZETRON: every titan record plays (state 5): the game shows each channel's movie (TitanShowsMovie)

  scr::PlaneStore& st = scr::Store();
  st.titan_read = &ReadThunk;   // S112 FREEZETRON: the rows read the game's titan state (the glue's ReadBase)
  st.plants.wrong_buffer = Plant("wrong_buffer");
  st.plants.swap_channels = Plant("swap_channels");
  st.plants.lazy_copy = Plant("lazy_copy");
  st.plants.swap_chroma = Plant("swap_chroma");
  st.plants.unbound_falls_back = Plant("unbound_falls_back");
  st.plants.ignore_pitch = Plant("ignore_pitch");
  st.plants.ignore_serial = Plant("ignore_serial");
  st.plants.ignore_state = Plant("ignore_state");
  st.plants.ignore_expected_size = Plant("size_ignored");

  // ---------------------------------------------------------------- 0. the binding text
  {
    scr::ScreenBinding b;
    const int ok = b.Parse("801:1,802:1, 803:2");
    Check(ok == 3 && b.ChannelOf(801) == 1 && b.ChannelOf(802) == 1 && b.ChannelOf(803) == 2 && b.ChannelOf(800) == -1, "binding.parse", "n " + std::to_string(ok));
    const int bad1 = b.Parse("801:9"), bad2 = b.Parse("700:1"), bad3 = b.Parse("801");
    Check(bad1 < 0 && bad2 < 0 && bad3 < 0 && b.ChannelOf(801) == 1, "binding.refuses_malformed", "a malformed text leaves the old table");
    b.Parse("");
    Check(!b.AnyBound(), "binding.empty_is_unbound");
  }

  // ---------------------------------------------------------------- 1. nothing bound: the flush copies nothing, the rows are empty, the feed gives no picture
  {
    st.binding.Clear();   // (the shipped default table is tested in section 15)
    Decode(2, 0, 1, false);
    const bool stored = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    uint16_t keys[10];
    uint32_t se[10], ws[10], hs[10];
    const size_t n = st.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    scr::StorePlaneSource ps(&st);
    rf::c::YuvScreenFeed feed(&ps);
    rf::c::YuvPlanes pl;
    uint64_t pid = 0;
    Check(!stored && n == 0 && !feed.Planes(801, 1, pl, pid) && st.Census().copied == 0 && st.Census().unbound_skipped == 1, "bind.unbound_none_at_start", "copied " + std::to_string(st.Census().copied));
  }

  // ---------------------------------------------------------------- 2. bind: panels 801 and 802 show channel 1, 803 shows channel 2; 805 / 806 are unbound
  st.binding.Parse("801:1,802:1,803:2,804:3");
  scr::StorePlaneSource ps(&st);
  rf::c::YuvScreenFeed feed(&ps);
  Decode(2, 0, 10, false);
  Decode(4, 1, 20, true);   // movie B's display buffer is 1 this frame
  Decode(5, 0, 30, false);
  const bool s2 = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
  const bool s4 = st.OnFlush(&ReadThunk, SetOfSlot(4), g_now);
  const bool s5 = st.OnFlush(&ReadThunk, SetOfSlot(5), g_now);
  Check(s2 && s4, "copy.flushes_stored", "stored " + std::to_string(int(s2)) + std::to_string(int(s4)));
  Check(!s5 && scr::PlaneStore::SetOfChannel(ReadThunk, 3, scr::Plants{}) == 0 && scr::PlaneStore::SetOfChannel(ReadThunk, 1, scr::Plants{}) == SetOfSlot(2), "bind.not_ready_not_copied", "channel 3 (bound to 804) has record state 0: no set, no copy");

  rf::c::YuvPlanes p801;
  uint64_t id801 = 0;
  std::shared_ptr<const scr::Frame> first801 = st.Find(nullptr, 801, 0, g_now);   // (serial 0 names no frame: the newest)
  const uint32_t serial_a = first801 ? uint32_t(first801->id) : 0;
  const bool g801 = ps.Planes(801, serial_a, p801, id801);
  std::string why801;
  std::shared_ptr<const scr::Frame> f801 = st.Find(nullptr, 801, serial_a, g_now);
  std::shared_ptr<const scr::Frame> f803 = st.Find(nullptr, 803, 0, g_now);
  Check(g801 && f801 && MatchesFrame(*f801, 2, 0, 10, false, &why801), "bind.key_to_movie", "801 -> channel 1 -> movie slot 2: " + (f801 ? why801 : std::string("none")));
  std::string why803;
  Check(f803 && MatchesFrame(*f803, 4, 1, 20, true, &why803), "bind.key_to_movie_b", "803 -> channel 2 -> movie slot 4 (alpha): " + (f803 ? why803 : std::string("none")));
  // 'the right buffer' = the toggle the game published (buffer 1 for movie B): a copy of the OTHER half fails here (the pattern carries the buffer number)
  Check(f803 && MatchesFrame(*f803, 4, 1, 20, true), "copy.display_buffer", "movie B toggled to buffer 1");
  Check(f801 && f801->y.size() == size_t(kW) * kH && f801->y[kW * 3 + kW - 1] == Pat(0, kW - 1, 3, 2, 0, 10) && f801->y[kW * 3] == Pat(0, 0, 3, 2, 0, 10), "copy.pitch", "row 3 ends at the picture's edge, not in the padding marker");
  Check(f801 && f801->cb[5] == Pat(2, 5, 0, 2, 0, 10) && f801->cr[5] == Pat(1, 5, 0, 2, 0, 10) && f801->cb[5] != f801->cr[5], "copy.chroma_order", "data plane 1 (cR) -> Cr, data plane 2 (cB) -> Cb (the game's crossed dispatch, sub_827F9D88)");

  {   // S108 RDS phase 2: a plane in one call (the game's wrestler_hook.h ReadGuestRows runs safe_pages::ReadRows over the page table): the same frame as the row reads, one hull check a plane, no row read
    static uint32_t hull_checks = 0, row_reads = 0;
    const scr::RowsFn rows = [](uint32_t g, uint32_t pitch, uint32_t n, uint32_t w, uint8_t* d) {
      return wwe2k14::safe_pages::ReadRows(
          g, pitch, n, w, d, [](uint32_t, uint64_t) { return true; },
          [](uint32_t a, uint64_t len) {
            ++hull_checks;
            for (const Region& r : g_guest.regions) if (a >= r.base && a + len <= uint64_t(r.base) + r.bytes.size()) return true;
            return false;
          },
          [](uint32_t a, uint8_t* dst, uint32_t len) { return g_guest.Read(a, dst, len); }, [](uint32_t a, uint8_t* dst, uint32_t len) { ++row_reads; return g_guest.Read(a, dst, len); });
    };
    scr::PlaneStore cp;
    scr::Frame fa, fb;
    const bool ra = cp.CopyDisplay(&ReadThunk, SetOfSlot(4), fa), rb = cp.CopyDisplay(&ReadThunk, SetOfSlot(4), fb, rows);
    std::string whyb;
    Check(ra && rb && fa.y == fb.y && fa.cr == fb.cr && fa.cb == fb.cb && fa.a == fb.a && MatchesFrame(fb, 4, 1, 20, true, &whyb) && hull_checks == 4 && row_reads == 0, "rds.plane_rows_one_check",
          "the frame read a plane at a time equals the row reads' (" + whyb + "), hull checks " + std::to_string(hull_checks) + " (4 planes), row reads " + std::to_string(row_reads));
  }

  // ---------------------------------------------------------------- 3. no tearing: the decoder rewrites the source after the flush; the copy is untouched
  Scribble(2);
  Scribble(4);
  std::shared_ptr<const scr::Frame> after = st.Find(nullptr, 801, serial_a, g_now);
  std::string why_after;
  Check(after && MatchesFrame(*after, 2, 0, 10, false, &why_after), "copy.stable", why_after);

  // ---------------------------------------------------------------- 4. S112 MOVIEYUV: the feed hands each decoded frame's planes with its content id; the two screens that show one frame get the same id (the front end uploads and converts it once)
  {
    rf::c::YuvPlanes p1, p2, p3;
    uint64_t i1 = 0, i2 = 0, i3 = 0;
    const uint32_t sA = uint32_t(st.Find(nullptr, 801, 0, g_now)->id), sB = uint32_t(st.Find(nullptr, 803, 0, g_now)->id);
    const bool a = feed.Planes(801, sA, p1, i1), b = feed.Planes(802, sA, p2, i2), c = feed.Planes(803, sB, p3, i3);
    Check(a && b && c && p1.w == kW && p1.h == kH, "feed.pictures", "a " + std::to_string(int(a)) + std::to_string(int(b)) + std::to_string(int(c)));
    Check(i1 == i2 && i1 != i3, "feed.shared_once", "ids " + std::to_string((unsigned long long)i1) + " " + std::to_string((unsigned long long)i2) + " " + std::to_string((unsigned long long)i3));
    // a NEW decoded frame of movie A: a new id for the pair
    Decode(2, 1, 11, false);
    st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    const uint32_t sA2 = uint32_t(st.Find(nullptr, 801, 0, g_now)->id);
    rf::c::YuvPlanes q1, q2;
    uint64_t j1 = 0, j2 = 0;
    const bool a2 = feed.Planes(801, sA2, q1, j1), b2 = feed.Planes(802, sA2, q2, j2);
    Check(a2 && b2 && sA2 != sA && j1 == j2 && j1 != i1, "feed.one_per_frame", "ids " + std::to_string((unsigned long long)j1) + " " + std::to_string((unsigned long long)j2) + " after " + std::to_string((unsigned long long)i1));
  }

  // ---------------------------------------------------------------- 4b. S103 UPL (review): the content id names the decoded frame (S112 MOVIEYUV: the feed passes the source's id and planes through; nothing is cached or converted)
  {
    struct Fake : rf::c::PlaneSource {
      std::vector<uint8_t> yp, cbp, crp;
      bool Planes(uint32_t, uint32_t serial, rf::c::YuvPlanes& out, uint64_t& id) override {
        yp.assign(16 * 16, uint8_t(serial * 7)), cbp.assign(8 * 8, 128), crp.assign(8 * 8, 128);
        out = rf::c::YuvPlanes();
        out.w = out.h = 16, out.y = yp.data(), out.y_pitch = 16, out.cb = cbp.data(), out.cb_pitch = 8, out.cr = crp.data(), out.cr_pitch = 8;
        id = 1000 + serial;
        return true;
      }
    } fake;
    rf::c::YuvScreenFeed f4(&fake);
    rf::c::YuvPlanes pl;
    uint64_t ids[6] = {};
    bool all = true;
    for (uint32_t i = 1; i <= 5; ++i) all = f4.Planes(800 + i, i, pl, ids[i]) && all;
    const bool again = f4.Planes(801, 1, pl, ids[0]);
    Check(all && again && ids[0] == 1001 && ids[1] == 1001 && ids[2] == 1002 && ids[3] != ids[4] && ids[5] == 1005 && pl.y == fake.yp.data(), "feed.content_id",
          "ids " + std::to_string((unsigned long long)ids[1]) + " " + std::to_string((unsigned long long)ids[2]) + " again " + std::to_string((unsigned long long)ids[0]));
  }

  // ---------------------------------------------------------------- 5. the row's serial picks its frame (the record lags the game by a frame): the earlier frame is still found
  {
    const std::shared_ptr<const scr::Frame> cur = st.Find(nullptr, 801, 0, g_now);
    std::string w1;
    const std::shared_ptr<const scr::Frame> old = st.Find(nullptr, 801, serial_a, g_now);   // movie A's FIRST frame, asked for by its serial after a newer one arrived
    Check(old && cur && uint32_t(old->id) == serial_a && cur->id != old->id && MatchesFrame(*old, 2, 0, 10, false, &w1), "serial.exact", old ? ("got id " + std::to_string((unsigned long long)old->id) + " " + w1) : std::string("none"));
    Check(st.Census().serial_exact >= 1, "serial.counted");
  }

  // ---------------------------------------------------------------- 6. unbound keys: no picture, no row
  {
    rf::c::YuvPlanes q;
    uint64_t id = 0;
    const bool p805 = ps.Planes(805, 0, q, id), p800 = ps.Planes(800, 0, q, id), pf = feed.Planes(806, 1, q, id);
    Check(!p805 && !p800 && !pf, "bind.unbound_none", "805 " + std::to_string(int(p805)) + " 800 " + std::to_string(int(p800)) + " 806 " + std::to_string(int(pf)));
    uint16_t keys[10];
    uint32_t se[10], ws[10], hs[10];
    const size_t n = st.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    const bool only = n == 3 && keys[0] == 801 && keys[1] == 802 && keys[2] == 803;
    Check(only && ws[0] == kW && hs[0] == kH && se[0] == se[1] && se[2] != se[0], "rows.bound_keys_only", "n " + std::to_string(n));
  }

  // ---------------------------------------------------------------- 7. S112 FREEZETRON: the game's titan state, never a frame age, says whether a screen keeps its movie
  // [C sub_8276A928 +14..+68]: the record whose word +32 is the screen's channel, first of 0..5 (sub_827FA158); states 5 / 10 / 11 / 8 / 9 draw the movie, any other the grab; no titan manager = the
  // grab. Paused (9) long after the last flush: the row and the frame stay (the post-match freeze frame). Released (16) with a fresh frame: no row. No manager: no row.
  {
    if (Plant("titan_unread")) st.titan_read = nullptr;   // planted: the latch never reads the titan state
    st.plants.ignore_titan_state = Plant("titan_ignored");   // planted: every bound channel counts as shown
    TitanState(1, 9);
    uint16_t keys[10];
    uint32_t se[10], ws[10], hs[10];
    const uint64_t late = g_now + 100000;   // no flush for 100000 guest frames
    const size_t n = st.Rows(nullptr, late, keys, se, ws, hs, 10);
    bool r801 = false;
    uint32_t s801 = 0;
    for (size_t i = 0; i < n; ++i)
      if (keys[i] == 801) r801 = true, s801 = se[i];
    const bool pic = r801 && st.Find(nullptr, 801, s801, late) != nullptr;
    Check(r801 && pic, "screens.paused_movie_holds", std::string("paused channel 100000 frames after its last flush: row ") + (r801 ? "kept" : "DROPPED (the grab)") + ", picture " + (pic ? "kept" : "none"));
    TitanState(1, 16);
    const size_t m = st.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    bool fresh801 = false;
    for (size_t i = 0; i < m; ++i) fresh801 = fresh801 || keys[i] == 801;
    TitanState(1, 5);
    g_guest.Put(scr::kTitanGlobal, 0);   // no titan manager
    const size_t z = st.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    g_guest.Put(scr::kTitanGlobal, kT);
    Check(!fresh801 && z == 0, "screens.released_movie_grab", std::string("a releasing channel with a fresh frame: ") + (fresh801 ? "row KEPT" : "no row (the grab)") + "; no titan manager: rows " + std::to_string(z));
    st.titan_read = &ReadThunk;
    st.plants.ignore_titan_state = false;
  }

  // ---------------------------------------------------------------- 8. a layout we do not trust is refused, counted, never copied
  {
    const uint64_t before = st.Census().bad_layout;
    g_guest.Put(SetOfSlot(2) + 148, 7);   // display index beyond the buffer count
    g_guest.Put(MovieOfSlot(2) + 192, 7);   // (the toggle agrees, so the layout check is what refuses)
    const bool r1 = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    g_guest.Put(SetOfSlot(2) + 148, 0);
    g_guest.Put(MovieOfSlot(2) + 192, 0);
    g_guest.Put(SetOfSlot(2) + 132, 0);   // zero width
    const bool r2 = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    g_guest.Put(SetOfSlot(2) + 132, kW);
    g_guest.Put(SetOfSlot(2) + 140, 3);   // chroma narrower than half the luma
    const bool r3 = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    g_guest.Put(SetOfSlot(2) + 140, kCW);
    Check(!r1 && !r2 && !r3 && st.Census().bad_layout >= before + 3, "layout.refused", "bad_layout " + std::to_string((unsigned long long)(st.Census().bad_layout - before)));
  }

  // ---------------------------------------------------------------- 9. (S115 STREAMRIGS: the mode-0 gate check went with the stream's mode switch)

  // ---------------------------------------------------------------- 10. the stage-fx contributor turns the bound keys into kFxScreen rows
  {
    sfx::StageFxContributor con;
    con.SetReader(ReadThunk);
    con.SetScreens(&scr::ScreensFnImpl);
    con.SetExtraCensus([](std::string& o) { scr::CensusLine(o, nullptr); });
    FrameInfo fi;
    fi.guest_frame = 700;
    SceneTables t;
    for (uint8_t k = 0; k < 10; ++k) {   // the arena contributor's part: a TronPicture Target (index = key - 800) + an OnTarget Movie per screen
      Target tg;
      tg.role = rdr_adapter::SurfaceRole::TronPicture;
      tg.index = k;
      t.targets.push_back(tg);
      Movie m;
      std::memset(static_cast<void*>(&m), 0, sizeof m);
      m.show = uint8_t(MovieShow::OnTarget);
      m.target = uint32_t(t.targets.size() - 1);
      t.movies.push_back(m);
    }
    con.Latch(fi);
    Counters c;
    con.Emit(fi, t, c);
    size_t rows = 0, r801 = 0, r803 = 0, r805 = 0;
    uint32_t seq801 = 0;
    for (const StageFxRow& r : t.stage_fx) {
      if (r.kind != kFxScreen) continue;
      ++rows;
      if (r.slot == 801) ++r801, seq801 = r.seq;
      if (r.slot == 803) ++r803;
      if (r.slot == 805) ++r805;
    }
    Check(rows == 3 && r801 == 1 && r803 == 1 && r805 == 0 && seq801 == uint32_t(st.Find(nullptr, 801, 0, g_now)->id), "rows.contributor", "rows " + std::to_string(rows) + " seq801 " + std::to_string(seq801));
    std::string census;
    con.Census(census);
    const size_t at = census.find("[screens_live");
    Check(at != std::string::npos && census.find("copied", at) != std::string::npos, "census.line", at == std::string::npos ? std::string("missing") : census.substr(at, 110));
  }

  // ---------------------------------------------------------------- 11. review F2: header values that cannot be a real set are refused
  {
    const uint32_t S2 = SetOfSlot(2);
    const uint64_t before = st.Census().bad_layout;
    g_guest.Put(S2 + 128, 3);   // three buffers: a set holds two
    const bool a = st.OnFlush(&ReadThunk, S2, g_now);
    g_guest.Put(S2 + 128, kBufs);
    g_guest.Put(S2 + 160, 9000);   // plane 0 buffer 0 pitch beyond 8192
    const bool b = st.OnFlush(&ReadThunk, S2, g_now);
    g_guest.Put(S2 + 160, kPitchY);
    g_guest.Put(S2 + 156, 0xFFFFFF00u);   // rows that would run past 2^32
    const bool c = st.OnFlush(&ReadThunk, S2, g_now);
    g_guest.Put(S2 + 156, PlanePtr(2, 0, 0));
    g_guest.Put(S2 + 164, 0);   // plane 1 not allocated
    const bool d = st.OnFlush(&ReadThunk, S2, g_now);
    g_guest.Put(S2 + 164, 1);
    Check(!a && !b && !c && !d && st.Census().bad_layout >= before + 4, "layout.refused_f2", "bad_layout +" + std::to_string((unsigned long long)(st.Census().bad_layout - before)));
  }
  // ---------------------------------------------------------------- 12. review F7: a flush with no copy behind it (toggle != set index) stores nothing
  {
    Decode(2, 0, 12, false);
    g_guest.Put(MovieOfSlot(2) + 192, 1);   // the toggle flipped, the copy has not happened
    const uint64_t before = st.Census().toggle_mismatch, copied = st.Census().copied;
    const bool r = st.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    g_guest.Put(MovieOfSlot(2) + 192, 0);
    Check(!r && st.Census().toggle_mismatch == before + 1 && st.Census().copied == copied, "copy.toggle_mismatch", "no frame stored");
  }
  // ---------------------------------------------------------------- 13. review F5: a slot whose [T + 84 slot + 60] is set is not a movie (the planes come from another object)
  {
    g_guest.Put(kT + 84 * 4 + 60, 0xA0000000u);
    bool nm = false;
    const uint32_t r = scr::PlaneStore::SetOfChannel(ReadThunk, 2, scr::Plants{}, nullptr, &nm);
    g_guest.Put(kT + 84 * 4 + 60, 0);
    Check(r == 0 && nm && scr::PlaneStore::SetOfChannel(ReadThunk, 2, scr::Plants{}) == SetOfSlot(4), "bind.non_movie_refused", "channel 2 -> slot 4 with the non-movie word set");
  }
  // ---------------------------------------------------------------- 14. review F3: a set nobody shows any more is dropped
  {
    scr::PlaneStore s2;
    s2.binding.Parse("801:1");
    Decode(2, 0, 20, false);
    s2.OnFlush(&ReadThunk, SetOfSlot(2), 100);
    OpenChannel(1, 5);   // channel 1 now plays another movie (slot 5)
    Decode(5, 0, 21, false);
    s2.OnFlush(&ReadThunk, SetOfSlot(5), 300);
    OpenChannel(1, 2);
    const scr::StoreCensus c = s2.Census();
    Check(c.pruned == 1 && c.sets_seen == 1, "store.prunes_dead_sets", "pruned " + std::to_string((unsigned long long)c.pruned) + " sets " + std::to_string((unsigned long long)c.sets_seen));
  }

  // ---------------------------------------------------------------- 15. the shipped DEFAULT table: the tron surfaces take channel 0's whole plane, the mini-tron channel 2, nothing else is bound
  {
    scr::ScreenBinding b;
    b.LoadDefaults(Plant("banner_to_ch5"), Plant("panels_ch2"));   // the plant binds the banner band 807 to channel 5 (the entrance UI's movie)
    uint32_t ew = 0, eh = 0;
    const bool sizes = b.ExpectedSize(804, ew, eh) && ew == 320 && eh == 320 && b.ExpectedSize(803, ew, eh) && ew == 320 && eh == 320 && b.ExpectedSize(805, ew, eh) && ew == 256 && eh == 128;
    const bool table = sizes && b.ChannelOf(800) == -1 && b.ChannelOf(803) == 0 && b.ChannelOf(804) == 0 && b.ChannelOf(807) == 0 && b.ChannelOf(805) == 2 &&   // S111 TRONKEY: 803 on the tron (the game's table)
                       b.ChannelOf(801) == 1 && b.ChannelOf(802) == 1 && b.ChannelOf(806) == 1 && b.ChannelOf(808) == 1 && b.ChannelOf(809) == 1 &&
                       b.ExpectedSize(802, ew, eh) && ew == 256 && eh == 256;   // S103 M2: the panels = channel 1 @ 256x256 (run 18)
    scr::PlaneStore sd;
    sd.binding.LoadDefaults(Plant("banner_to_ch5"), Plant("panels_ch2"));
    for (uint32_t k : {803u, 804u, 807u, 805u, 801u, 802u, 806u, 808u, 809u}) sd.binding.Set(k, sd.binding.ChannelOf(k), kW, kH);   // (the unit's movies are 64x40; the shipped sizes were checked above)
    Decode(3, 0, 40, false);   // channel 0: the titantron
    Decode(4, 1, 41, true);    // channel 2: the mini-tron movie
    Decode(1, 0, 42, false);   // channel 5: the UI movie
    Decode(2, 0, 43, false);   // channel 1: the panel sheet
    sd.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
    sd.OnFlush(&ReadThunk, SetOfSlot(3), g_now);
    sd.OnFlush(&ReadThunk, SetOfSlot(4), g_now);
    sd.OnFlush(&ReadThunk, SetOfSlot(1), g_now);
    auto f804 = sd.Find(nullptr, 804, 0, g_now), f807 = sd.Find(nullptr, 807, 0, g_now), f803 = sd.Find(nullptr, 803, 0, g_now), f805 = sd.Find(nullptr, 805, 0, g_now);
    std::string w;
    const bool tron = f804 && f807 && f803 && f804 == f807 && f804 == f803 && MatchesFrame(*f804, 3, 0, 40, false, &w);   // ONE frame shared by the centre, the banner band and the sheet quad
    Check(table && tron && f805 && MatchesFrame(*f805, 4, 1, 41, true), "bind.default_table",
          std::string("table ") + (table ? "ok" : "WRONG") + " tron " + (tron ? "ok" : ("WRONG " + w)));
    // S103 M2: the panels (all five keys) show channel 1's frame: ONE frame shared (the same pooled movie), not the tron's, not the mini-tron's
    std::string wp;
    bool panels = true;
    std::shared_ptr<const scr::Frame> first_panel;
    for (uint32_t k : {801u, 802u, 806u, 808u, 809u}) {
      auto fp = sd.Find(nullptr, k, 0, g_now);
      if (!fp) { panels = false; wp = "no frame for " + std::to_string(k); break; }
      if (!first_panel) first_panel = fp;
      if (fp != first_panel || !MatchesFrame(*fp, 2, 0, 43, false, &wp)) { panels = false; break; }
    }
    Check(panels && table, "bind.panels_channel1", panels ? "801 802 806 808 809 -> channel 1 -> one shared 256x256 sheet" : "WRONG " + wp);

    // S110 TRONSHEET (TRONBLACK.md): the texture the tron shim registers for an MP4 sheet tron is accepted by the default binding of channel 0
    // (the old rule gave it a width of at least 512: every frame was wrong_size_skipped and the big screen was black). Plant "sheet_512" = the old rule.
    namespace ts = wwe2k14::tron_sheet;
    std::string ws;
    bool shim_ok = true;
    const uint32_t vids[][2] = {{320, 320}, {640, 360}, {1280, 720}, {1920, 1080}};
    for (const auto& v : vids) {
      ts::TronTex t = ts::TronTextureSize(v[0], v[1], true, 1280, 720, 0);
      if (Plant("sheet_512")) t.w = ts::SafeWidth(std::min(v[0], 1280u), 1280), t.h = 320;   // the pre-fix rule (width at least 512)
      if (!b.ChannelAccepts(0, t.w, t.h)) {
        shim_ok = false;
        ws += " " + std::to_string(v[0]) + "x" + std::to_string(v[1]) + "->" + std::to_string(t.w) + "x" + std::to_string(t.h);
      }
    }
    Check(shim_ok, "default.accepts_shim_sheet", shim_ok ? "320x320 640x360 1280x720 1920x1080 sheets -> 320x320 accepted by channel 0 (804, 807)" : "REFUSED:" + ws);
  }

  // TronTextureSize itself: a sheet is always 320x320 k 1 (the override and the maximum do not matter); a non-sheet keeps the stream-era rule.
  {
    namespace ts = wwe2k14::tron_sheet;
    const ts::TronTex a = ts::TronTextureSize(1920, 1080, true, 1280, 720, 0), a2 = ts::TronTextureSize(640, 360, true, 4096, 4096, 1024);
    const ts::TronTex n1 = ts::TronTextureSize(1280, 720, false, 1280, 720, 0), n2 = ts::TronTextureSize(1920, 1080, false, 1280, 720, 0);
    const ts::TronTex n3 = ts::TronTextureSize(640, 360, false, 1280, 720, 0), n4 = ts::TronTextureSize(640, 360, false, 1280, 720, 800);
    const bool sheet_ok = a.w == 320 && a.h == 320 && a.k == 1 && a2.w == 320 && a2.h == 320 && a2.k == 1;
    // (the old rule: SafeWidth of the scaled width, the scaled height rounded up to 8; 1920x1080 scales by 2/3 to 1280x720)
    const bool non_ok = n1.w == 1024 && n1.h == 720 && n2.w == 1024 && n2.h == 720 && n3.w == 1024 && n3.h == 360 && n4.w == 800 && n4.h == 360;
    Check(sheet_ok && non_ok, "tron_texture_size", std::string("sheet ") + (sheet_ok ? "ok" : "WRONG") + " non-sheet " + (non_ok ? "ok" : "WRONG"));
  }

  // ---------------------------------------------------------------- 16. review B1: an unopened channel ALIASES slot 0's movie (another size): never copied, never a row, the expected size stays
  {
    scr::PlaneStore sb;
    sb.titan_read = &ReadThunk;
    sb.plants.ignore_expected_size = Plant("size_ignored");
    sb.binding.Clear();
    sb.binding.Set(804, 0, kW, kH);
    const uint32_t S3 = SetOfSlot(3);
    g_guest.Put(S3 + 132, 48), g_guest.Put(S3 + 136, 32), g_guest.Put(S3 + 140, 24), g_guest.Put(S3 + 144, 16);   // channel 0 -> slot 3, which for now holds a smaller movie (the title logo's role)
    Decode(3, 0, 50, false);
    const bool alias_copied = sb.OnFlush(&ReadThunk, S3, g_now);
    uint16_t keys[10];
    uint32_t se[10], ws[10], hs[10];
    const size_t n_alias = sb.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    const uint64_t skipped = sb.Census().wrong_size_skipped;
    uint32_t ew = 0, eh = 0;
    const bool size_kept = sb.binding.ExpectedSize(804, ew, eh) && ew == kW && eh == kH;
    g_guest.Put(S3 + 132, kW), g_guest.Put(S3 + 136, kH), g_guest.Put(S3 + 140, kCW), g_guest.Put(S3 + 144, kCH);   // the tron opens: the real size
    Decode(3, 0, 51, false);
    const bool real_copied = sb.OnFlush(&ReadThunk, S3, g_now);
    const size_t n_real = sb.Rows(nullptr, g_now, keys, se, ws, hs, 10);
    Check(!alias_copied && n_alias == 0 && skipped == 1 && size_kept && real_copied && n_real == 1 && keys[0] == 804 && ws[0] == kW && hs[0] == kH, "bind.expected_size",
          "alias copied " + std::to_string(int(alias_copied)) + " rows " + std::to_string(n_alias) + " skipped " + std::to_string((unsigned long long)skipped) + "; real rows " + std::to_string(n_real));
  }
  // ---------------------------------------------------------------- 17. review B2: the decision input "screens" is stamped only when every screen the LOOK shows (that has a Movie) has a row
  {
    scr::PlaneStore& g = scr::Store();
    g.binding.Clear();
    g.binding.Set(805, 2, kW, kH);   // only the mini-tron is bound (no titantron playing)
    Decode(4, 1, 61, true);
    g.OnFlush(&ReadThunk, SetOfSlot(4), g_now);
    static bool s_show801 = true;
    static int s_look = 1;   // the published arena look: 0 unknown, 1 match, 2 entrance
    s_show801 = true, s_look = 1;
    sfx::StageFxContributor con;
    con.SetReader(ReadThunk);
    con.SetScreens(&scr::ScreensFnImpl);
    con.SetScreenGate(+[](uint32_t key) -> bool { return key == 800 || key == 805 || (key == 801 && s_show801); }, +[](uint32_t key) -> bool { return scr::Store().binding.ChannelOf(key) >= 0; },
                      +[]() -> int { return s_look; });
    con.PlantStampAlways(Plant("stamp_always"));
    con.PlantRequire800(Plant("gate_800"));   // the front end owns 800 in the match look: the gate must not wait for it
    SceneTables t;
    for (uint8_t k = 0; k < 10; ++k) {
      Target tg;
      tg.role = rdr_adapter::SurfaceRole::TronPicture;
      tg.index = k;
      t.targets.push_back(tg);
      Movie m;
      std::memset(static_cast<void*>(&m), 0, sizeof m);
      m.show = uint8_t(MovieShow::OnTarget);
      m.target = uint32_t(t.targets.size() - 1);
      t.movies.push_back(m);
    }
    const int bit = scene_inputs::kInStageScreens;
    auto run = [&](uint64_t frame) {
      rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].store(0);
      FrameInfo f;
      f.guest_frame = frame;
      con.Latch(f);
      Counters c;
      SceneTables tt = t;
      con.Emit(f, tt, c);
      return rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].load();
    };
    const uint64_t s1 = run(800);                    // match look, 801 shown with a Movie and no row (unbound): NOT complete
    s_show801 = false;
    const uint64_t s2 = run(801);                    // 801 gone: the match set is 800 (the front end's, no tron playing: skipped) and 805 (row): complete
    s_look = 0;
    const uint64_t s3 = run(802);                    // look unknown: fails closed, 800 is required again
    s_look = 1;
    g.binding.Set(804, 0, kW, kH);                   // a titantron plays (a row for 804): the main rectangle carries it, so 800 is required in the match look
    Decode(3, 0, 62, false);
    g.OnFlush(&ReadThunk, SetOfSlot(3), g_now);
    const uint64_t s4 = run(803);
    std::string census;
    con.Census(census);
    Check(s1 == 0 && s2 == 800 && s3 == 0 && s4 == 0 && census.find("of_which_unbound") != std::string::npos, "screens.complete_gate",
          "stamps: match+unbound 801 " + std::to_string((unsigned long long)s1) + ", complete " + std::to_string((unsigned long long)s2) + ", unknown look " + std::to_string((unsigned long long)s3) + ", tron playing " + std::to_string((unsigned long long)s4));
    // S111 TRONLIVE: "a titantron plays" = a row for a key the binding puts on the tron's channel (stage_channels kTronChannel), never a key list. s4 above is the shipped twin (804 on channel 0).
    // The created table's twins (stage_channels_core.h StageChannelOfKey, arenas 200..249): the tron on 808 (channel 0 -> slot 3, flushed for s4): 800 required, no stamp; 804 on the panel movie
    // (channel 1 -> slot 2, flushed here) with no key on channel 0: 800 skipped, stamped. 805 keeps its wall-movie row (slot 4) in both, so 800 alone decides. Plant tron_by_key: rows for 804 / 807.
    {
      con.PlantTronByKey(Plant("tron_by_key"));
      g.binding.Clear();
      g.binding.Set(805, 2, kW, kH);
      g.binding.Set(808, 0, kW, kH);                 // created table: the tron on 808
      const uint64_t c808 = run(804);
      g.binding.Clear();
      g.binding.Set(805, 2, kW, kH);
      g.binding.Set(804, 1, kW, kH);                 // created table: 804 on the panel movie; no key on the tron's channel
      Decode(2, 0, 64, false);
      g.OnFlush(&ReadThunk, SetOfSlot(2), g_now);
      const uint64_t c804 = run(805);
      con.PlantTronByKey(false);
      Check(c808 == 0 && c804 == 804, "screens.tron_by_channel",
            "stamps: created tron on 808 " + std::to_string((unsigned long long)c808) + " (want 0: 800 required), created panel on 804 without a tron " + std::to_string((unsigned long long)c804) +
                " (want 804: 800 skipped)");
    }
    {   // S115 HOOKWAIT review: the gate's inputs (the published look, the shown keys) are the LATCH's. The emit runs after the game's release, while the update thread publishes the next frame's look:
      // here the look turns unknown and 801 shown between the latch and the emit, which an emit reading them live would take (no stamp). State as c804 above: complete in the match look.
      rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].store(0);
      FrameInfo f;
      f.guest_frame = 806;
      con.Latch(f);
      s_look = 0, s_show801 = true;   // published after the latch
      Counters c;
      SceneTables tt = t;
      con.Emit(f, tt, c);
      const uint64_t s806 = rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].load();
      s_look = 1, s_show801 = false;
      Check(s806 == 805, "screens.gate_at_latch", "stamp " + std::to_string((unsigned long long)s806) + " (want 805, record 806's hook frame: the latch's match look and shown keys, not the ones published after it)");
    }
    sfx::StageFxContributor nogate;
    nogate.SetReader(ReadThunk);
    nogate.SetScreens(&scr::ScreensFnImpl);
    rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].store(0);
    FrameInfo f3;
    f3.guest_frame = 810;
    nogate.Latch(f3);
    SceneTables t3 = t;
    Counters c3;
    nogate.Emit(f3, t3, c3);
    Check(rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].load() == 0, "screens.no_provider_no_stamp", "without a `shown` provider the input is never stamped (fails closed)");
    // S103 E7: the game plays NO movie (run 26: a match with the entrances skipped, 0 flushes in 3949 match frames): a shown screen without a row is then complete without one, in the KNOWN MATCH look only.
    // Only 805 is bound (channel 2 -> controller slot 4), so a flush of slot 4 is the only flush and the 60-frame window is what separates the stamps (review B1: +30, +60, +61); an OPEN channel or a
    // non-movie flag keeps the rule off (review B4); the idle rows tell the applier to drop a live texture a movie left behind (review B3).
    {
      scr::PlaneStore& gs = scr::Store();
      gs.binding.Clear();
      gs.binding.Set(805, 2, kW, kH);
      gs.SetIdleWindow(Plant("idle_window0") ? 0 : scr::kIdleFlushFrames);
      gs.plants.ignore_channels = Plant("idle_ignores_channels");
      const uint64_t keep_now = g_now;
      Decode(4, 1, 63, true);
      gs.OnFlush(&ReadThunk, SetOfSlot(4), keep_now);   // the last flush of any set, at keep_now
      sfx::StageFxContributor ic;
      ic.SetReader(ReadThunk);
      ic.SetScreens(&scr::ScreensFnImpl);
      ic.SetScreenGate(+[](uint32_t key) -> bool { return key == 800 || key == 805 || key == 801; }, +[](uint32_t key) -> bool { return scr::Store().binding.ChannelOf(key) >= 0; }, +[]() -> int { return s_look; });
      ic.SetScreenIdle(+[](sfx::ReadFn read) -> bool { return scr::Store().Idle(scr::Now()) && scr::Store().ChannelsQuiet(read); });
      ic.PlantNoIdle(Plant("idle_off"));
      std::vector<StageFxRow> last_rows;
      size_t idle_rows = 0;
      auto runi = [&](uint64_t frame, uint64_t at) {
        g_now = keep_now + at;
        rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].store(0);
        FrameInfo fx;
        fx.guest_frame = frame;
        ic.Latch(fx);
        Counters cx;
        SceneTables tx = t;
        ic.Emit(fx, tx, cx);
        last_rows = tx.stage_fx;
        idle_rows = 0;
        for (const StageFxRow& r : tx.stage_fx) idle_rows += (r.kind == kFxScreen && (r.flags & kFxfScreenIdle)) ? 1 : 0;
        return rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].load();
      };
      const uint32_t rec4 = kCtrl + 2144 + 32 * 4 + 4;
      s_look = 1;
      const uint64_t o200 = runi(900, 200);        // the channel is still OPEN (state 1): a movie may be about to flush: not idle
      g_guest.Put(rec4, 0);                        // the movie closed
      const uint64_t w30 = runi(901, 30), w60 = runi(902, 60);   // inside the window
      const uint64_t w61 = runi(903, 61);          // 61 frames after the last flush: idle (805's titan record still plays: it keeps its row; 801 gets an idle row)
      const size_t idle_at_61 = idle_rows;
      TitanState(2, 0);                            // S112 FREEZETRON: the titan record of 805's channel is released (state 0): 805 has no row either
      const uint64_t w200 = runi(904, 200);        // both get idle rows
      const std::vector<StageFxRow> rows200 = last_rows;
      g_guest.Put(kT + 84 * 4 + 60, 1);            // a picture that does not come through the flush (the titan's non-movie flag)
      const uint64_t nm200 = runi(905, 200);
      g_guest.Put(kT + 84 * 4 + 60, 0);
      s_look = 2;
      const uint64_t ent = runi(906, 200);         // the entrance look: a movie may be about to start, the frame stays the game's
      s_look = 0;
      const uint64_t unk = runi(907, 200);         // unknown look: fails closed
      s_look = 1;
      OpenChannel(2, 4);
      TitanState(2, 5);
      g_now = keep_now;
      gs.SetIdleWindow(scr::kIdleFlushFrames);
      gs.plants.ignore_channels = false;
      std::string ics;
      ic.Census(ics);
      Check(o200 == 0 && w30 == 0 && w60 == 0 && w61 == 902 && idle_at_61 == 1 && w200 == 903 && nm200 == 0 && ent == 0 && unk == 0 && ics.find("idle_no_movie") != std::string::npos, "screens.idle_gate",
            "stamps: channel open " + std::to_string((unsigned long long)o200) + ", +30 " + std::to_string((unsigned long long)w30) + ", +60 " + std::to_string((unsigned long long)w60) + ", +61 " + std::to_string((unsigned long long)w61) + " (idle rows " +
                std::to_string((unsigned long long)idle_at_61) + "), +200 " + std::to_string((unsigned long long)w200) + ", non-movie flag " + std::to_string((unsigned long long)nm200) + ", entrance look " + std::to_string((unsigned long long)ent) +
                ", unknown look " + std::to_string((unsigned long long)unk));
      // review B3: a movie ran (805 had a live texture) and stopped; once its titan record is released, the idle rows take the texture out so the file's own picture is drawn
      std::map<int, std::pair<uint32_t, uint32_t>> live_tex;
      live_tex[805] = {kW, kH};
      const size_t dropped = rdr_scene::rf::c::DropIdleScreens(live_tex, rows200, !Plant("idle_keeps_texture"));
      Check(dropped == 1 && live_tex.count(805) == 0, "screens.idle_drops_texture", "idle rows at +200: dropped " + std::to_string((unsigned long long)dropped) + ", live texture of 805 " + (live_tex.count(805) ? "kept" : "gone"));
      // S110 MINITRON: a shown screen with no sized row is idle AT ONCE (IdleNow), in every frame; no frame counting. A row coming back ends it.
      {
        const bool a = rdr_scene::rf::c::IdleNow(true, false), b = rdr_scene::rf::c::IdleNow(true, true), c = rdr_scene::rf::c::IdleNow(false, false);
        Check(a && !b && !c, "screens.idle_now", std::string("shown, no row ") + (a ? "idle" : "NOT idle") + "; shown, row " + (b ? "IDLE" : "movie") + "; not shown " + (c ? "IDLE" : "skipped"));
        // the frame jump (a phone dropping ticks): no sized row at guest frames 1000 / 1003 / 1006 / 1009 in a MATCH look; the key is in the idle mask (the grab) on EVERY one. Twin gap_reset = the old two-frame
        // debounce that started again on a jump > 2 (NoRowGoesBlack of S103 HN): never reaches the second frame, so the mask is empty.
        uint64_t old_nr = 0, old_lg = 0;
        const auto decide = [&](uint64_t gf) {
          if (Plant("gap_reset")) {
            if (old_lg && (gf < old_lg || gf > old_lg + 2)) old_nr = 0;
            old_lg = gf;
            if (!old_nr) old_nr = gf;
            return gf >= old_nr + 2;
          }
          return rdr_scene::rf::c::IdleNow(true, false);
        };
        int in_mask = 0;
        std::string pat;
        for (uint64_t gf = 1000; gf <= 1009; gf += 3) {
          const bool idle = decide(gf);
          const bool grab = rdr_scene::rf::c::IdleDrawFor(false, idle) == rdr_scene::rf::c::IdleDraw::FrameGrab;   // MATCH look
          in_mask += grab, pat += grab ? 'G' : '-';
        }
        // the ENTRANCE look is unchanged: an idle screen is painted black, never marked (the second, still-open path)
        const bool ent_black = rdr_scene::rf::c::IdleDrawFor(true, rdr_scene::rf::c::IdleNow(true, false)) == rdr_scene::rf::c::IdleDraw::Black && rdr_scene::rf::c::IdleDrawFor(true, rdr_scene::rf::c::IdleNow(true, true)) == rdr_scene::rf::c::IdleDraw::Own;
        Check(in_mask == 4 && ent_black, "screens.idle_frame_jump", "no row at guest frames 1000 / 1003 / 1006 / 1009 (match look): " + pat + " (want GGGG), entrance idle black " + (ent_black ? "ok" : "CHANGED"));
        // a row coming back with the SAME serial after the entrance black must repaint the texture
        const bool skip_plain = rdr_scene::rf::c::SameSerialSkips(7, 7, false), skip_black = rdr_scene::rf::c::SameSerialSkips(7, 7, true);
        Check(skip_plain && !skip_black, "screens.same_serial_repaint", std::string("same serial, plain ") + (skip_plain ? "skipped" : "UPLOADED") + ", after the black " + (skip_black ? "SKIPPED" : "repainted"));
      }
    }
  }
  // ---------------------------------------------------------------- 18. review B3: the cvar text goes through ApplySpec (the glue's call); a malformed text keeps the DEFAULT table
  {
    scr::ScreenBinding b;
    std::string m;
    const int a = b.ApplySpec("", m);
    const bool def = a == 0 && b.ChannelOf(804) == 0 && b.ChannelOf(805) == 2;
    const int bad = b.ApplySpec("804:9", m);
    const bool kept = bad < 0 && m.find("DEFAULT") != std::string::npos && b.ChannelOf(804) == 0 && b.ChannelOf(805) == 2;
    const int bad2 = b.ApplySpec("804:0@320", m);
    b.ApplySpec("none", m);
    const bool none = !b.AnyBound();
    const int n = b.ApplySpec("804:0@320x240,805:2", m);
    uint32_t w = 0, h = 0;
    const bool replaced = n == 2 && b.ExpectedSize(804, w, h) && w == 320 && h == 240 && !b.ExpectedSize(805, w, h) && b.ChannelOf(805) == 2 && b.ChannelOf(803) == -1;
    Check(def && kept && bad2 < 0 && none && replaced, "binding.apply_spec", std::string("default ") + (def ? "ok" : "no") + " malformed-keeps " + (kept ? "ok" : "no") + " none " + (none ? "ok" : "no") + " replace " + (replaced ? "ok" : "no"));
  }
  // ---------------------------------------------------------------- 19. review C1: no stage object, no resolution and no copy
  {
    scr::PlaneStore sc;
    sc.binding.Clear();
    sc.binding.Set(804, 0, kW, kH);
    if (!Plant("stage_ignored")) sc.stage_live = +[]() -> bool { return false; };
    Decode(3, 0, 70, false);
    const bool off = sc.OnFlush(&ReadThunk, SetOfSlot(3), g_now);
    const uint64_t skipped = sc.Census().no_stage_skipped;
    sc.stage_live = +[]() -> bool { return true; };
    const bool on = sc.OnFlush(&ReadThunk, SetOfSlot(3), g_now);
    Check(!off && skipped == 1 && on, "copy.needs_stage", "stage not live: skipped " + std::to_string((unsigned long long)skipped) + "; live: copied");
  }

  // ---------------------------------------------------------------- 20. S103 SCN (A): the mini-tron 805 (channel 2, 256x128) shows a MOVING picture: a synthetic equaliser at serial 1, a changed one at serial 2.
  // The live texture's bytes (the shipped store -> StorePlaneSource -> YuvScreenFeed -> the applier's "new serial" rule) must equal an INDEPENDENT convert (integer BT.601, written here, +-2) and CHANGE within
  // one flush. Twin stale_screen_pic (the store keeps only the first copy of a set) must fail "screens.pic_refresh" with "static picture" (run 38: 805 identical in frames 300 apart).
  {
    const Guest saved = g_guest;
    g_guest = Guest();
    constexpr uint32_t EW = 256, EH = 128, ECW = 128, ECH = 64, EPY = 256, EPC = 160;   // chroma pitch wider than the width (a padded row): the pitch must be honoured
    const uint32_t set = 0x41000000, movie = 0x41100000, ctrl = 0x41200000, tt = 0x41300000;
    g_guest.Put(scr::kTitanGlobal, tt);
    g_guest.Put(tt + 16, ctrl);
    for (uint32_t i = 0; i < 6; ++i) g_guest.Put(tt + 84 * i + 32, 0), g_guest.Put(tt + 84 * i + 72, 0);   // S112 FREEZETRON: six titan records, unopened (+32 = 0, state 0)
    g_guest.Put(tt + 84 * 2 + 32, 2);                          // titan record 2 opened on channel 2 (+32 = its own index, as every opener writes) -> controller slot 2
    g_guest.Put(tt + 84 * 2 + 72, 5);                          // playing (state 5): the game shows the movie
    g_guest.Put(ctrl + 2144 + 32 * 2 + 4, 1);                  // record state 1 = open
    g_guest.Put(ctrl + 2144 + 32 * 2 + 28, movie);
    g_guest.Put(movie + 36, set);
    g_guest.Put(set + 128, 2), g_guest.Put(set + 132, EW), g_guest.Put(set + 136, EH), g_guest.Put(set + 140, ECW), g_guest.Put(set + 144, ECH), g_guest.Put(set + 148, 0);
    const uint32_t pitch[4] = {EPY, EPC, EPC, EPY}, pw[4] = {EW, ECW, ECW, EW}, ph[4] = {EH, ECH, ECH, EH};
    auto ptr = [](uint32_t b, uint32_t k) { return 0x60000000u + b * 0x40000 + k * 0x10000; };
    for (uint32_t b = 0; b < 2; ++b)
      for (uint32_t k = 0; k < 4; ++k) {
        const uint32_t base = set + 152 + 12 * k + 48 * b;
        const bool present = k < 3;
        g_guest.Put(base, present ? 1 : 0), g_guest.Put(base + 4, present ? ptr(b, k) : 0), g_guest.Put(base + 8, present ? pitch[k] : 0);
        if (present) g_guest.Alloc(ptr(b, k), size_t(pitch[k]) * ph[k]);
      }
    // an equaliser: 16 bars of 16 px, bar i is lit up to a height that depends on (i, frame); lit = bright (Y 200, red chroma), dark = Y 20 (blue chroma); the padding marker must never show
    std::vector<uint8_t> want[2];   // the oracle's RGBA per frame
    auto decode = [&](uint32_t buf, uint32_t frame, std::vector<uint8_t>& rgba) {
      g_guest.Put(set + 148, buf), g_guest.Put(movie + 192, buf);
      uint8_t* pl[3];
      for (uint32_t k = 0; k < 3; ++k) {
        pl[k] = g_guest.Find(ptr(buf, k))->bytes.data();
        std::fill(g_guest.Find(ptr(buf, k))->bytes.begin(), g_guest.Find(ptr(buf, k))->bytes.end(), uint8_t(0xEE));
      }
      std::vector<uint8_t> Y(EW * EH), cr(ECW * ECH), cb(ECW * ECH);
      for (uint32_t y = 0; y < EH; ++y)
        for (uint32_t x = 0; x < EW; ++x) {
          const uint32_t bar = x / 16, top = 8 + ((bar * 37 + frame * 53) % 100);   // lit from row `top` down
          Y[y * EW + x] = y >= top ? 200 : 20;
        }
      for (uint32_t y = 0; y < ECH; ++y)
        for (uint32_t x = 0; x < ECW; ++x) {
          const bool lit = Y[(y * 2) * EW + x * 2] == 200;
          cr[y * ECW + x] = lit ? 200 : 110, cb[y * ECW + x] = lit ? 100 : 190;
        }
      for (uint32_t y = 0; y < EH; ++y) std::memcpy(pl[0] + size_t(y) * EPY, &Y[y * EW], EW);
      for (uint32_t y = 0; y < ECH; ++y) std::memcpy(pl[1] + size_t(y) * EPC, &cr[y * ECW], ECW), std::memcpy(pl[2] + size_t(y) * EPC, &cb[y * ECW], ECW);   // plane 1 = cR, plane 2 = cB
      rgba.assign(size_t(EW) * EH * 4, 0);   // the independent convert: integer BT.601 limited range
      auto cl = [](int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); };
      for (uint32_t y = 0; y < EH; ++y)
        for (uint32_t x = 0; x < EW; ++x) {
          const int c = int(Y[y * EW + x]) - 16, d = int(cb[(y / 2) * ECW + x / 2]) - 128, e = int(cr[(y / 2) * ECW + x / 2]) - 128;
          uint8_t* o = &rgba[(size_t(y) * EW + x) * 4];
          o[0] = cl((298 * c + 409 * e + 128) >> 8), o[1] = cl((298 * c - 100 * d - 208 * e + 128) >> 8), o[2] = cl((298 * c + 516 * d + 128) >> 8), o[3] = 255;
        }
    };
    scr::PlaneStore eq;
    eq.titan_read = &ReadThunk;
    eq.plants.stale_screen_pic = Plant("stale_screen_pic");
    eq.binding.LoadDefaults(false);   // the SHIPPED table: 805 -> channel 2 @ 256x128
    scr::StorePlaneSource eps(&eq);
    rf::c::YuvScreenFeed efeed(&eps);
    uint32_t texw = 0, texh = 0;
    std::vector<uint8_t> tex;   // the live texture of 805 as the applier keeps it (it uploads only when the row's serial is new)
    uint32_t tex_seq = 0xFFFFFFFFu;
    auto flush_and_apply = [&](uint32_t buf, uint32_t frame, std::vector<uint8_t>& oracle, uint64_t gf) {
      decode(buf, frame, oracle);
      eq.OnFlush(&ReadThunk, set, gf);
      uint16_t keys[10];
      uint32_t se[10], ws[10], hs[10];
      const size_t n = eq.Rows(nullptr, gf, keys, se, ws, hs, 10);
      for (size_t i = 0; i < n; ++i) {
        if (keys[i] != 805 || se[i] == tex_seq) continue;   // rf_screens.cpp: `if (r.seq == sc->seq) continue`
        rf::c::YuvPlanes pl;
        uint64_t pid = 0;
        std::vector<uint8_t> px;   // S112 MOVIEYUV: the feed hands planes; the picture the GPU makes of them equals the reference converter's (yuv_rgba.h YuvaToRgba)
        if (efeed.Planes(805, se[i], pl, pid) && pl.w == EW && pl.h == EH && rf::c::YuvaToRgba(pl, px)) tex.swap(px), tex_seq = se[i], texw = pl.w, texh = pl.h;
      }
    };
    flush_and_apply(0, 1, want[0], 2000);
    const std::vector<uint8_t> tex1 = tex;
    flush_and_apply(1, 2, want[1], 2002);
    const std::vector<uint8_t> tex2 = tex;
    auto maxdiff = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
      if (a.size() != b.size() || a.empty()) return 999;
      int m = 0;
      for (size_t i = 0; i < a.size(); ++i) m = std::max(m, std::abs(int(a[i]) - int(b[i])));
      return m;
    };
    const int d1 = maxdiff(tex1, want[0]), d2 = maxdiff(tex2, want[1]);
    const int moved = maxdiff(tex1, tex2) > 40 && want[0] != want[1];
    std::string why = "texture " + std::to_string(texw) + "x" + std::to_string(texh) + ": serial 1 vs the independent convert max diff " + std::to_string(d1) + ", serial 2 vs it " + std::to_string(d2) + (moved ? ", changed within one flush" : ", static picture (serial 2 equals serial 1)");
    Check(d1 <= 2 && d2 <= 2 && moved, "screens.pic_refresh", why);
    g_guest = saved;
  }

  // ---------------------------------------------------------------- 22. S103 SCF: the game's show bits (docs\research\s103\SCM.md): a screen / art slot is drawn when its stage record has bit 0x80 of byte +9; never black
  {
    constexpr uint32_t kSt = 0x41000000;   // a fake stage object: key records at +6008 + 12 * (key - 800), slot records at +1220 + 12 * slot
    const auto put_rec = [&](uint32_t rec, bool on) {
      g_guest.Put(rec, 0), g_guest.Put(rec + 4, 0), g_guest.Put(rec + 8, on ? 0x00800000u : 0u);   // byte +9 = bit 0x80 of the word at +8, big-endian (b8 b9 b10 b11)
    };
    const auto set_bits = [&](uint16_t keys, uint8_t art) {
      for (int k = 800; k <= 809; ++k)
        if (!(Plant("show_unread") && k == 805)) put_rec(kSt + 6008 + 12 * uint32_t(k - 800), (keys >> (k - 800)) & 1);   // plant: one key record unreadable = the whole read fails = the fixed sets by look
      for (int a = 301; a <= 304; ++a) put_rec(kSt + 1220 + 12 * uint32_t(a), (art >> (a - 301)) & 1);
    };
    const auto rd = [](uint32_t a, void* d, size_t n) { return g_guest.Read(a, d, n); };
    const uint16_t kOff = 1u << 0;                                              // the screens OFF branch: only 800 (the art slots stand where the screens would be)
    const uint16_t kOn = 1u << 0 | 1u << 1 | 1u << 5 | 1u << 6 | 1u << 8;      // the screens ON branch: 800 801 805 806 808 (art slots off)
    StageShow so, sn;
    set_bits(kOff, 0xF);
    const bool r_off = ReadStageShow(rd, kSt, so);
    set_bits(kOn, 0x0);
    const bool r_on = ReadStageShow(rd, kSt, sn);
    Check(Plant("show_unread") ? false : (r_off && r_on && so.known && so.keys == kOff && so.art == 0xF && sn.keys == kOn && sn.art == 0 && so.ArtShown(303) && !sn.ArtShown(303) && sn.KeyShown(805) && !so.KeyShown(805)),
          "show.read_bits", "off branch keys " + std::to_string(so.keys) + " art " + std::to_string(so.art) + "; on branch keys " + std::to_string(sn.keys) + " art " + std::to_string(sn.art));
    // S111 CAAVIS [C sub_82C2FA10]: the second gate, the screen object's render-node enable word (object + 32 of [stage + 22916 + 4 (key - 800)]): 0 hides a key whose record bit is set, 1 and a null object leave the
    // bit; a non-null object whose word cannot be read fails the read (fail closed). The ON branch's records are in place (800 801 805 806 808 shown). Every word put here is erased again (the sections below see none).
    {
      constexpr uint32_t kObjOff = 0x47E00000, kObjOn = 0x47E00100, kObjGone = 0x47E00200;
      for (uint32_t k = 0; k < 10; ++k) g_guest.Put(kSt + 22916 + 4 * k, 0);
      g_guest.Put(kSt + 22916 + 4 * 8, kObjOff), g_guest.Put(kObjOff + 32, 0);   // 808: a created arena's Titantron switched off (sub_824E6130 writes 0)
      g_guest.Put(kSt + 22916 + 4 * 1, kObjOn), g_guest.Put(kObjOn + 32, 1);     // 801: its node enabled
      StageShow sg;
      const bool r_g = ReadStageShow(rd, kSt, sg);
      g_guest.Put(kSt + 22916 + 4 * 5, kObjGone);                                 // 805: an object whose enable word is not readable
      StageShow su;
      const bool r_u = ReadStageShow(rd, kSt, su);
      for (uint32_t k = 0; k < 10; ++k) g_guest.words.erase(kSt + 22916 + 4 * k);
      g_guest.words.erase(kObjOff + 32), g_guest.words.erase(kObjOn + 32);
      StageShow sb;
      const bool r_b = ReadStageShow(rd, kSt, sb);                                // the array unreadable again: the record bits alone (the ON branch)
      Check(Plant("show_unread") || (r_g && sg.known && !sg.KeyShown(808) && sg.KeyShown(801) && sg.KeyShown(800) && sg.KeyShown(805) && sg.KeyShown(806) && !r_u && r_b && sb.keys == kOn),
            "show.screen_node_gate", "keys with 808's node off " + std::to_string(sg.keys) + " (want " + std::to_string(unsigned(kOn) & ~(1u << 8)) + "), unreadable node read " + std::to_string(int(r_u)) + ", array gone keys " + std::to_string(sb.keys));
    }
    // the per-frame masks: the OFF branch hides every screen but 800 and shows the art; the ON branch hides the art and shows the screens; 805 is drawn from the Screens model only
    const auto ca = ArtCull(so), cn = ArtCull(sn), cs = ScreenCull(sn, false, false), ce = ScreenCull(sn, true, false), cso = ScreenCull(so, false, false), cse = ScreenCull(sn, true, true), css = ScreenCull(sn, false, true);
    Check(ca[301] == 0 && ca[302] == 0 && ca[303] == 0 && ca[304] == 0 && cn[301] == 3 && cn[302] == 3 && cn[303] == 3 && cn[304] == 3 && cso[801] == 3 && cso[800] == 0 && cs[801] == 0 && cs[802] == 3 && cs[805] == 0 && ce[805] == 3 && cse[805] == 0 && css[805] == 3 && cs[803] == 3,
          "show.masks", "off: art " + std::to_string(ca[301]) + std::to_string(ca[302]) + std::to_string(ca[303]) + std::to_string(ca[304]) + ", on: art " + std::to_string(cn[301]) + std::to_string(cn[304]) + ", 805 (screens/entrance) " + std::to_string(cs[805]) + std::to_string(ce[805]));
    // the rows and the fail-closed rule: 14 rows round-trip; a frame with none keeps the LAST bits (never all-on, never all-off)
    std::vector<StageFxRow> srows;
    ShowToRows(sn, srows);
    StageShow back = so;   // the applier's last bits (the OFF branch); the rows below replace them
    const bool got = ShowFromRows(srows, back);
    std::vector<StageFxRow> none;
    StageShow keep = sn;
    const bool got_none = ShowFromRows(none, keep);
    StageShow unread;
    std::vector<StageFxRow> unread_rows;
    ShowToRows(unread, unread_rows);   // known = false writes nothing
    Check(srows.size() == 14 && got && back == sn && !got_none && keep == sn && unread_rows.empty(), "show.rows_fail_closed", "rows " + std::to_string(srows.size()) + ", round trip " + std::to_string(int(back == sn)) + ", no rows keeps the last " + std::to_string(int(!got_none && keep == sn)));
    // the writer's gate follows the bits: every screen has a Movie and none has a picture row; the match look, no titantron. OFF branch: only 800 is shown (the front end's own) = complete. ON branch: 801 is shown with no row = NOT complete.
    {
      static int s_lk = 1;
      s_lk = 1;
      sfx::StageFxContributor con;
      con.SetReader(ReadThunk);
      con.SetStage(kSt);
      con.SetScreenGate(+[](uint32_t) -> bool { return true; }, +[](uint32_t) -> bool { return true; }, +[]() -> int { return s_lk; });
      SceneTables t;
      for (uint8_t k = 0; k < 10; ++k) {
        Target tg;
        tg.role = rdr_adapter::SurfaceRole::TronPicture;
        tg.index = k;
        t.targets.push_back(tg);
        Movie m;
        std::memset(static_cast<void*>(&m), 0, sizeof m);
        m.show = uint8_t(MovieShow::OnTarget);
        m.target = uint32_t(t.targets.size() - 1);
        t.movies.push_back(m);
      }
      const int bit = scene_inputs::kInStageScreens;
      size_t show_rows = 0;
      const auto run = [&](uint64_t frame) {
        rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].store(0);
        FrameInfo f;
        f.guest_frame = frame;
        con.Latch(f);
        Counters c;
        SceneTables tt = t;
        con.Emit(f, tt, c);
        show_rows = 0;
        for (const StageFxRow& r : tt.stage_fx) show_rows += r.kind == kFxShow;
        return rdr_own::S(rdr_own::Pass::Scene3D).input_frame[bit].load();
      };
      // S111 CUTREACH2 review: the show bits are model-class (the screens' draw sub_8276AEF8 reads them in the walk), so record r carries latch r - 1's bits (stage_fx_contrib.h Latch): a branch read at latch r
      // decides record r + 1; the first latch is its own.
      set_bits(kOff, 0xF);
      const uint64_t g_off = run(2200);                             // the first latch: its own bits (OFF: only 800) = complete
      const size_t rows_off = show_rows;
      set_bits(kOn, 0x0);
      const uint64_t g_edge = run(2201);                            // record 2201: latch 2200's OFF bits (the walk of 2200 drew the OFF set) = still complete
      const uint64_t g_on = run(2202);                              // record 2202: latch 2201's ON bits, 801 shown with no row = NOT complete
      set_bits(kOff, 0xF);
      run(2203);                                                    // read: the last bits are now the OFF branch
      g_guest.words.erase(kSt + 6008 + 8);                         // the key block stops reading
      run(2204);                                                    // record 2204: latch 2203's OFF read
      const uint64_t g_keep = run(2205);                           // record 2205: latch 2204's take, fail closed: the LAST bits (800 only) still decide = complete; the fixed match set would wait for 801
      const size_t rows_keep = show_rows;
      Check(g_keep != 0 && rows_keep == 14, "show.writer_keeps_last", "unreadable bits: stamp " + std::to_string((unsigned long long)g_keep) + " (want set: the last bits kept), rows " + std::to_string(rows_keep));
      set_bits(kOn, 0x0);
      run(2206);
      std::string cen;
      con.Census(cen);
      const bool census_ok = cen.find("[stage_show art 301:0 302:0 303:0 304:0, keys 800:1 801:1 802:0 803:0 804:0 805:1 806:1 807:0 808:1 809:0,") != std::string::npos;
      Check(g_off != 0 && g_edge != 0 && g_on == 0 && (Plant("show_unread") || (rows_off == 14 && census_ok)), "show.gate_follows_bits",
            "screens-off branch stamp " + std::to_string((unsigned long long)g_off) + " (want set), the record after the switch " + std::to_string((unsigned long long)g_edge) + " (want set: its period's OFF bits), screens-on branch with no 801 row " +
                std::to_string((unsigned long long)g_on) + " (want 0), show rows " + std::to_string(rows_off) + ", census " + (census_ok ? "ok" : "MISSING: " + cen.substr(cen.find("[stage_show") == std::string::npos ? 0 : cen.find("[stage_show"))));
      // S112 STAGEBLACK review: the gate takes the screens' look from the SAME test as the applier (stage_look::ScreensEntrance). Set 500 still remapped in the match (the game's entrance reset never clears it)
      // with the phase word 1: the match look, so the front end's own 800 is not waited for (OFF branch: only 800 shown = complete). Phase 4 with the same remap: the entrance look, 800 required, no row = NOT complete.
      set_bits(kOff, 0xF);
      run(2207);
      run(2208);                                                    // record 2208: latch 2207's OFF bits
      {
        LightObjectRow mg;
        mg.kind = kLoManager, mg.aux0 = 1;
        mg.words[kLmSetInfoBase] = 500u | (1u << 16);   // set 500 remapped into pool 0
        t.light_objects.push_back(mg);
        StageLookRow ph;
        ph.kind = kSlPhase, ph.flags = 1;
        t.stage_look.push_back(ph);
      }
      const uint64_t g_stale_match = run(2209);
      t.stage_look.back().flags = 4;
      const uint64_t g_stale_entrance = run(2210);
      t.light_objects.clear(), t.stage_look.clear();
      Check(Plant("show_unread") || (g_stale_match != 0 && g_stale_entrance == 0), "screens.gate_look_phase",
            "set 500 remapped, phase 1: stamp " + std::to_string((unsigned long long)g_stale_match) + " (want set: the match look, 800 is the front end's own), phase 4: stamp " + std::to_string((unsigned long long)g_stale_entrance) + " (want 0: the entrance look waits for 800)");
    }
    Check(LegacyShow(false, false).art == 0xF && LegacyShow(false, true).art == 4 && !LegacyShow(false, true).known && LegacyShow(true, true).KeyShown(804) && !LegacyShow(true, true).KeyShown(800), "show.legacy_art",
          "an arena with no 801 / 802 draws every art slot; with them only 303 (the old loader's rule)");
    // the loader keeps the art slots in the LIVE model (all_keys): the game draws them whenever the match turns the screens off; plant: the old rule (erased)
    const bool live_erases = assets::load_detail::ErasesArtSlots(true, Plant("art_erased") ? false : true);
    const bool viewer_erases = assets::load_detail::ErasesArtSlots(true, false);
    Check(!live_erases && viewer_erases, "show.loader_keeps_art", std::string("live model erases 301 / 302 / 304: ") + (live_erases ? "yes (the pre-SCF rule: the art the game shows is gone)" : "no") + ", viewer: " + (viewer_erases ? "yes" : "no"));
    // a shown screen with no movie draws the live frame grab in the match, never black (the game's sub_8276A808); the entrance keeps the measured black; a screen with a movie draws its own
    const bool pb = Plant("idle_black");
    Check(rf::c::IdleDrawFor(false, true, pb) == rf::c::IdleDraw::FrameGrab && rf::c::IdleDrawFor(true, true, pb) == rf::c::IdleDraw::Black && rf::c::IdleDrawFor(false, false, pb) == rf::c::IdleDraw::Own,
          "show.idle_draw", std::string("match idle -> ") + (rf::c::IdleDrawFor(false, true, pb) == rf::c::IdleDraw::FrameGrab ? "frame grab" : "BLACK"));
    // S112 STAGEBLACK: set 500 still remapped in the match (the game's reset never clears it) must not make the screens' look the entrance: the phase word 1 wins; phase 4 or no phase row = Entrance()
    {
      SceneTables lt;
      LightObjectRow mg;
      mg.kind = kLoManager, mg.aux0 = 1;
      mg.words[kLmSetInfoBase] = 500u | (1u << 16);   // set 500 remapped into pool 0
      lt.light_objects.push_back(mg);
      const auto look = [](const SceneTables& t) { return Plant("look_by_remap") ? stage_look::Entrance(t) : stage_look::ScreensEntrance(t); };
      const bool no_phase = look(lt) == stage_look::Entrance(lt) && stage_look::Entrance(lt);
      StageLookRow ph;
      ph.kind = kSlPhase, ph.flags = 1;
      lt.stage_look.push_back(ph);
      const bool match = !look(lt);
      lt.stage_look.back().flags = 4;
      const bool other = look(lt);
      Check(no_phase && match && other, "screens.look_phase", std::string("no phase row ") + (no_phase ? "Entrance()" : "DIFFERS") + ", phase 1 with set 500 remapped " + (match ? "match look" : "ENTRANCE (screens black)") + ", phase 4 " + (other ? "entrance" : "MATCH"));
    }
  }

  // ---------------------------------------------------------------- 20. S111 TRONKEY: the game's two key -> channel tables by the arena id (stage_channels_core.h; sub_824EC3C0 +1E0..+290, sub_822AA2F8 200..249),
  //     the binding refilled when the stage's arena moves to the other table, a dev spec pinning it, and the latch's rows provider handing the binding the arena (ScreensFnImpl -> ForArena)
  {
    namespace sc = wwe2k14::stage_channels;
    static const int kWantShipped[10] = {-1, 1, 1, 0, 0, 2, 1, 0, 1, 1}, kWantCreated[10] = {-1, 1, -1, 0, 1, -1, 2, 2, 0, -1};   // keys 800..809
    auto table_is = [](const scr::ScreenBinding& x, const int* want) {
      for (uint32_t k = 0; k < 10; ++k)
        if (x.ChannelOf(800 + k) != want[k]) return false;
      return true;
    };
    uint32_t w = 0, h = 0;
    scr::ScreenBinding b;   // a new binding = the shipped table (no arena known yet)
    const bool shipped = table_is(b, kWantShipped) && b.ExpectedSize(803, w, h) && w == 320 && h == 320 && b.Table() == sc::kShippedTable;
    const bool kept = !b.ForArena(5) && !b.ForArena(-1) && table_is(b, kWantShipped);   // another shipped arena / no stage: nothing to refill
    const bool moved = b.ForArena(200) && table_is(b, kWantCreated) && b.Table() == sc::kCreatedTable && b.ExpectedSize(808, w, h) && w == 320 && h == 320 &&
                       b.ExpectedSize(807, w, h) && w == 256 && h == 128 && b.ExpectedSize(804, w, h) && w == 256 && h == 256 && !b.ExpectedSize(805, w, h);
    const bool unset_kept = !b.ForArena(-1) && table_is(b, kWantCreated) && b.Table() == sc::kCreatedTable;   // review: no stage between scenes (StageArena -1) keeps the created table, never flips to the shipped one
    const bool back = b.ForArena(0) && table_is(b, kWantShipped);
    std::string m;
    b.ApplySpec("808:3", m);
    const bool pinned = !b.ForArena(249) && b.ChannelOf(808) == 3 && b.ChannelOf(804) == -1;   // a dev spec is not replaced by the arena's table
    const bool fn = sc::StageChannelOfKey(200, 811) == 1 && sc::StageChannelOfKey(249, 814) == 1 && sc::StageChannelOfKey(200, 810) == -1 && sc::StageChannelOfKey(199, 808) == 1 &&
                    sc::StageChannelOfKey(250, 808) == 1 && sc::StageChannelOfKey(249, 808) == 0 && sc::StageChannelOfKey(5, 811) == -1 && sc::StageChannelOfKey(-1, 804) == 0;
    // the hook: the latch's rows provider hands the store's binding the stage's arena (the glue sets g_arena to StageFx().StageArena())
    st.binding.LoadDefaults(false);
    if (!Plant("arena_ignored")) scr::g_arena = +[]() -> int { return 207; };
    sfx::ScreenSource sbuf[16];
    scr::ScreensFnImpl(sbuf, 16);
    const bool hooked = table_is(st.binding, kWantCreated);
    scr::g_arena = nullptr;
    st.binding.LoadDefaults(false);
    Check(shipped && kept && moved && unset_kept && back && pinned && fn && hooked, "bind.arena_table",
          std::string("shipped ") + (shipped ? "ok" : "WRONG") + ", other shipped / unknown kept " + (kept ? "ok" : "WRONG") + ", arena 200 -> created " + (moved ? "ok" : "WRONG") + ", no stage keeps created " + (unset_kept ? "ok" : "WRONG") + ", back to 0 " +
              (back ? "ok" : "WRONG") + ", spec pins " + (pinned ? "ok" : "WRONG") + ", table fn " + (fn ? "ok" : "WRONG") + ", latch hands the arena " + (hooked ? "ok" : "NO (the shipped table stays in a created arena)"));
  }

  std::printf("%s: %d checks, %d failed\n", g_fail ? "FAIL" : "OK", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
