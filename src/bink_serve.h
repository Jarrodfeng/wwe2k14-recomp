// wwe2k14 - the game's own Bink as a lean headless decoder (S112 BINKSERVE1; docs\research\s112\TRONBUILD.md option 4, piece 1).
//
// The Bink core: one Open / Frame / Close path through the game's recompiled RAD code, the calls the movie module makes (src\tron_shim.h
// header): BinkSetIOSize(0x400000) / BinkSetIO (the game's IO provider 0x83598F78), BinkOpen (0x03000400 from a file, 0x07000400 from
// memory, plus the alpha bit 0x00100000 when the file's header has it), BinkGetFrameBuffersInfo, our own plane buffers in guest memory
// (pitch rounded up to 128), BinkRegisterFrameBuffers, BinkDoFrame / BinkNextFrame per frame, BinkClose. Never BinkWait: the caller owns
// pacing. The tron export (src\tron_export.h ExportOne / ExportMedia) runs this core; so does the self-test below, and the serve mode
// (piece 2) will. The pure part (Planes, the picks, the pac directory, the matrix) is src\bink_core.h.
//
// --wwe2k14_bink_selftest=DIR turns the exe into a headless self-test: Wwe2k14App::OnPostInitLogging calls MaybeRun() right after the
// equivalence tester's (empty setting: returns false at once, nothing changes). Otherwise, before any window, GPU, audio or game thread:
//   1. src\headless_start.h StartToolRuntime (tool-mode runtime, game:\default.xex loaded, the function table initialised), then
//      SetFunction for EVERY recompiled function (Bink's IO provider callbacks and its background thread's entry are indirect calls);
//   2. one XHostThread (a host function on a guest thread: guest stack, PCR, ThreadState) runs the test: tron N (the lowest listed, or
//      --wwe2k14_bink_selftest_tron) opened from its file and one stage movie (the first listed, or --wwe2k14_bink_selftest_media
//      GROUP_Mnnn) opened from memory; each: open, the first frame decoded, its planes copied out, DIR\tron_N.png / DIR\media_STEM.png
//      written, closed;
//   3. one log line "[wwe2k14][bink] selftest: exit N (...)", rex::FlushLogging(), std::_Exit(N).
// Every step logs ONE line BEFORE it runs, flushed at once, so a fault or a hang leaves the step it was in as the last line; a test
// that does not finish within kSelfTestSeconds logs the step it is stuck in and exits 7.
// Exit codes: 0 both pictures decoded and written, 1 a step failed (its line says which; a Y plane left all 0 by the decode is a failed
// decode), 5 set-up failed, 7 timed out (the line names the step),
// 9 the process aborted (REX_FATAL; the log has the reason). Windows only (src\headless_start.h); elsewhere a non-empty setting logs
// that and exits 5.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <chrono>
#include <future>

#include <rex/image_info.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/xthread.h>

#include "headless_start.h"
#else
#include <rex/image_info.h>
#endif

#include "bink_core.h"
#include "diag_jpeg.h"    // the PNGs off Windows (stb_image_write)
#include "game_files.h"
#include "input_script.h"  // SavePngWic
#include "tron_shim.h"     // GP / Ld32 / St32, GuestCall, the Bink hooks (sub_8359E140 ...), BinkHeader

REXCVAR_DECLARE(std::string, wwe2k14_bink_selftest);
REXCVAR_DECLARE(int32_t, wwe2k14_bink_selftest_tron);
REXCVAR_DECLARE(std::string, wwe2k14_bink_selftest_media);

REX_EXTERN(sub_83599C58);  // BinkSetIOSize
REX_EXTERN(sub_83599C68);  // BinkSetIO
REX_EXTERN(sub_83599390);  // BinkGetError

namespace wwe2k14::bink {

using tron_shim::GP;
using tron_shim::GuestCall;
using tron_shim::Ld32;
using tron_shim::St32;

inline constexpr uint32_t kIoProvider = 0x83598F78;  // the game's Bink IO provider (TRONBUILD.md [C tool]: XAPI create-file / read wrappers)
inline constexpr uint32_t kOpenFile = 0x03000400;    // BINKIOSIZE | BINKIOPROCESSOR | BINKNOFRAMEBUFFERS (the movie module's file opens, no sound track)
inline constexpr uint32_t kOpenMemory = 0x07000400;  // the same + 0x04000000 from memory (sub_82806020)
inline constexpr uint32_t kAlphaBit = 0x00100000;    // header flag = open flag BINKALPHA (the title reveals)

// One open movie: the Bink handle, the BINKFRAMEBUFFERS block (fb: +0 buffer count, +4.. Y / chroma sizes, +20 the buffer Bink last
// decoded into, +24 one 48-byte record per buffer: Y, cR, cB, A, each {allocated, address, pitch}) and our plane buffers.
struct Stream {
  uint32_t handle = 0, fb = 0, total = 0;
  uint32_t src = 0;                 // a memory movie's guest copy (LoadMedia), freed by Close
  uint32_t w = 0, h = 0, frames = 0;  // the handle's +0 / +4 / +8
  tron_shim::BinkHeader hd;         // the file's header (size, rate, flags)
  std::vector<uint32_t> allocs;     // our plane buffers
  std::string error;
};

// BinkSetIOSize / BinkSetIO, BinkOpen(src, flags | the header's alpha bit), then the frame buffers. On failure s.error is Bink's own message.
inline bool OpenAt(uint8_t* base, uint32_t src, uint32_t flags, Stream& s) {
  auto* mem = REX_KERNEL_MEMORY();
  GuestCall(sub_83599C58, base, 0x400000);  // BinkSetIOSize (the movie slot's default)
  GuestCall(sub_83599C68, base, kIoProvider);  // BinkSetIO
  s.handle = GuestCall(sub_8359E140, base, src, flags | (s.hd.flags & kAlphaBit));  // BinkOpen
  if (!s.handle) {
    const uint32_t e = GuestCall(sub_83599390, base);  // BinkGetError
    s.error = e ? std::string(reinterpret_cast<const char*>(GP(base, e))) : "BinkOpen failed";
    return false;
  }
  s.w = Ld32(base, s.handle + 0), s.h = Ld32(base, s.handle + 4), s.frames = Ld32(base, s.handle + 8);
  s.fb = mem->SystemHeapAlloc(128);
  std::memset(GP(base, s.fb), 0, 128);
  GuestCall(sub_8359AB88, base, s.handle, s.fb);  // BinkGetFrameBuffersInfo
  s.total = std::max(1u, std::min(2u, Ld32(base, s.fb + 0)));
  const uint32_t yw = Ld32(base, s.fb + 4), yh = Ld32(base, s.fb + 8), cw = Ld32(base, s.fb + 12), ch = Ld32(base, s.fb + 16);
  for (uint32_t f = 0; f < s.total; ++f) {
    const uint32_t rec = s.fb + 24 + f * 48;
    for (uint32_t pl = 0; pl < 4; ++pl) {
      if (!Ld32(base, rec + pl * 12)) continue;  // not allocated (e.g. no alpha)
      const uint32_t pw = pl == 0 || pl == 3 ? yw : cw, ph = pl == 0 || pl == 3 ? yh : ch;
      const uint32_t pitch = (pw + 127) & ~127u;
      const uint32_t a = mem->SystemHeapAlloc(pitch * ph, 4096);
      s.allocs.push_back(a);
      St32(base, rec + pl * 12 + 4, a);
      St32(base, rec + pl * 12 + 8, pitch);
    }
  }
  GuestCall(sub_8359AC90, base, s.handle, s.fb);  // BinkRegisterFrameBuffers
  return true;
}

// Tron N from its file (the header read through GAME: for the alpha bit and the rate).
inline bool OpenTron(uint8_t* base, int tron, Stream& s) {
  auto* mem = REX_KERNEL_MEMORY();
  s.hd = tron_shim::ReadGameBinkHeader(tron);
  const std::string path = TronPath(tron);
  const uint32_t name = mem->SystemHeapAlloc(uint32_t(path.size() + 1));
  std::memcpy(GP(base, name), path.c_str(), path.size() + 1);
  const bool ok = OpenAt(base, name, kOpenFile, s);
  mem->SystemHeapFree(name);
  return ok;
}

// A stage movie read out of its pac into guest memory (s.src, every word byte-swapped) and its header into s.hd.
inline bool LoadMedia(uint8_t* base, const MediaEntry& e, Stream& s) {
  uint32_t head[11] = {};
  if (game_files::Read(e.pac, {reinterpret_cast<uint8_t*>(head), sizeof(head)}, e.offset) != sizeof(head) || !IsBinkTag(head)) {
    s.error = "no Bink header";
    return false;
  }
  s.hd = tron_shim::ParseBinkHeader(head, true);
  const size_t size = size_t(head[1]) + 8, padded = (size + 3) & ~size_t(3);
  std::vector<uint8_t> file(padded + 4, 0);
  if (game_files::Read(e.pac, {file.data(), size}, e.offset) != size) {
    s.error = "short read";
    return false;
  }
  s.src = REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(padded + 16), 4096);
  SwapWords(file.data(), GP(base, s.src), padded);
  return true;
}
inline bool OpenMedia(uint8_t* base, Stream& s) { return OpenAt(base, s.src, kOpenMemory, s); }

inline void DoFrame(uint8_t* base, const Stream& s) { GuestCall(sub_8359E6E8, base, s.handle); }    // BinkDoFrame
inline void NextFrame(uint8_t* base, const Stream& s) { GuestCall(sub_8359E6F0, base, s.handle); }  // BinkNextFrame

// The frame Bink last decoded, copied out of guest memory (the visible size rounded down to even). Bink owns the buffer index (block +20):
// each BinkDoFrame decodes into the OTHER buffer, using the current one as its reference picture, then points the index at the buffer it
// wrote (run 1356 log); never write it, read which buffer was filled. True when the movie has an alpha plane.
inline bool CopyFrame(uint8_t* base, const Stream& s, Planes& f) {
  const uint32_t vw = s.w & ~1u, vh = s.h & ~1u;
  f.w = vw, f.h = vh;
  f.y.resize(size_t(vw) * vh), f.u.resize(size_t(vw / 2) * (vh / 2)), f.v.resize(f.u.size());
  f.a.clear();
  const uint32_t rec = s.fb + 24 + (Ld32(base, s.fb + 20) % s.total) * 48;
  const uint32_t yb = Ld32(base, rec + 4), yp = Ld32(base, rec + 8);
  const uint32_t rb = Ld32(base, rec + 16), rp = Ld32(base, rec + 20);
  const uint32_t bb = Ld32(base, rec + 28), bp = Ld32(base, rec + 32);
  const uint32_t ab = Ld32(base, rec + 36) ? Ld32(base, rec + 40) : 0, ap = Ld32(base, rec + 44);
  CopyRows(f.y.data(), GP(base, yb), vw, vh, yp);
  if (ab) {
    f.a.resize(f.y.size());
    CopyRows(f.a.data(), GP(base, ab), vw, vh, ap);
  }
  CopyRows(f.v.data(), GP(base, rb), vw / 2, vh / 2, rp);  // cR = V
  CopyRows(f.u.data(), GP(base, bb), vw / 2, vh / 2, bp);  // cB = U
  return ab != 0;
}

// BinkClose (when open) and every guest buffer of the stream; safe on a stream whose open failed half way.
inline void Close(uint8_t* base, Stream& s) {
  auto* mem = REX_KERNEL_MEMORY();
  if (s.handle) GuestCall(sub_8359EBC8, base, s.handle);  // BinkClose
  for (uint32_t a : s.allocs) mem->SystemHeapFree(a);
  if (s.fb) mem->SystemHeapFree(s.fb);
  if (s.src) mem->SystemHeapFree(s.src);
  s.handle = s.fb = s.src = s.total = 0;
  s.allocs.clear();
}

// The directory of one evtmov pac, and of all four.
inline void ListMedia(const std::string& pac, std::vector<MediaEntry>& out) {
  std::vector<uint8_t> hd(kMediaDirBytes);
  if (game_files::Read(pac, {hd.data(), hd.size()}) != hd.size()) return;
  ParseMediaDir(hd.data(), hd.size(), pac, out);
}
inline std::vector<MediaEntry> ListAllMedia() {
  std::vector<MediaEntry> list;
  for (const char* f : kMediaPacs) ListMedia(MediaPacPath(f), list);
  return list;
}

// One frame -> PNG (RGBA through the game's movie matrix, bink_core.h ToRgba; the alpha kept when the movie has it).
inline bool SavePng(const std::filesystem::path& path, const Planes& f) {
  rex::ui::RawImage img;
  img.width = f.w, img.height = f.h, img.stride = f.w * 4;
  if (!ToRgba(f, img.data)) return false;
#if defined(_WIN32)
  return SavePngWic(path, img, !f.a.empty());
#else
  // (SavePngWic is the diagnostic run's JPEG path off Windows and writes nothing outside it: stb_image_write, alpha kept)
  return diag::WritePngRgba(path, img.data.data(), img.width, img.height, img.stride, !f.a.empty());
#endif
}

#if defined(_WIN32)

inline constexpr uint32_t kSelfTestStack = 1u << 20;  // the test thread's guest stack
inline constexpr int kSelfTestSeconds = 120;          // a hang ends the process with 7 and the step it was in

inline std::atomic<const char*> g_step{"start"};  // the step running now (a string literal), for the time-out line

// One line BEFORE the step runs, flushed, so a fault or a hang leaves it last in the log.
inline void Step(const char* id, const std::string& what) {
  g_step.store(id);
  REXLOG_INFO("[wwe2k14][bink] selftest {}: {}", id, what);
  rex::FlushLogging();
}

// An open stream: the first frame decoded, copied, written, closed. `what` names the movie in every line.
inline bool FirstFrame(uint8_t* base, Stream& s, const std::string& what, const std::filesystem::path& png) {
  Step("decode", fmt::format("{}: BinkDoFrame, frame 1 of {} ({}x{}, {} buffer(s))", what, s.frames, s.w, s.h, s.total));
  DoFrame(base, s);
  Step("copy", fmt::format("{}: decoded into buffer {}; copying the planes out of guest memory", what, Ld32(base, s.fb + 20) % s.total));
  Planes f;
  const bool alpha = CopyFrame(base, s, f);
  Step("png", fmt::format("{}: {}x{}{}, mean luma {:.1f}; writing {}", what, f.w, f.h, alpha ? " with alpha" : "", MeanLuma(f), png.string()));
  const bool written = SavePng(png, f);
  if (!written) REXLOG_ERROR("[wwe2k14][bink] selftest png: {}: FAILED to write {}", what, png.string());
  // A PNG alone is no proof of a decode: the buffers start zeroed, so a BinkDoFrame that wrote nothing still gives a (green) picture.
  const bool decoded = !NoPicture(f);
  if (!decoded) REXLOG_ERROR("[wwe2k14][bink] selftest decode: {}: FAILED: the Y plane is all 0 (a decoded black is 16): Bink wrote no picture", what);
  Step("close", what + ": BinkClose");
  Close(base, s);
  return written && decoded;
}

// Runs on the test's guest thread. Returns the exit code (0 both written, 1 a step failed).
inline int SelfTestThread(uint8_t* base, const std::filesystem::path& dir) {
  rex::runtime::ThreadState::Get()->context()->fpscr.InitHost();  // the host-thread path skips it (only the guest entry path calls it)
  int fails = 0;

  Step("tron_list", "listing game:\\movies\\titantron");
  const std::set<int> trons = TronNumbers(game_files::ListFiles("game:\\movies\\titantron"));
  const int tron = PickTron(trons, REXCVAR_GET(wwe2k14_bink_selftest_tron));
  if (tron < 0) {
    REXLOG_ERROR("[wwe2k14][bink] selftest tron_list: FAILED: no tron to open ({} listed, asked for {})", trons.size(),
                 REXCVAR_GET(wwe2k14_bink_selftest_tron));
    ++fails;
  } else {
    Stream s;
    const std::string what = "tron " + std::to_string(tron);
    Step("tron_open", fmt::format("{} of {} listed: BinkOpen {} (flags 0x{:08X} + the header's alpha bit; Bink's file IO through "
                                  "the game's provider 0x{:08X})", what, trons.size(), TronPath(tron), kOpenFile, kIoProvider));
    if (!OpenTron(base, tron, s)) {
      REXLOG_ERROR("[wwe2k14][bink] selftest tron_open: {}: FAILED: {}", what, s.error);
      Close(base, s);
      ++fails;
    } else {
      fails += !FirstFrame(base, s, what, dir / ("tron_" + std::to_string(tron) + ".png"));
    }
  }

  Step("media_list", "listing the stage movies in the evtmov pacs");
  const std::vector<MediaEntry> media = ListAllMedia();
  const std::string want = REXCVAR_GET(wwe2k14_bink_selftest_media);
  const int pick = PickMedia(media, want);
  if (pick < 0) {
    REXLOG_ERROR("[wwe2k14][bink] selftest media_list: FAILED: no stage movie to open ({} listed, asked for '{}')", media.size(), want);
    ++fails;
  } else {
    const MediaEntry& e = media[size_t(pick)];
    const std::string what = "media " + MediaStem(e);
    Stream s;
    Step("media_read", fmt::format("{} of {} listed: reading it from {} at 0x{:X} into guest memory", what, media.size(), e.pac, e.offset));
    if (!LoadMedia(base, e, s)) {
      REXLOG_ERROR("[wwe2k14][bink] selftest media_read: {}: FAILED: {}", what, s.error);
      ++fails;
    } else {
      Step("media_open", fmt::format("{}: BinkOpen from memory 0x{:08X} (flags 0x{:08X}{})", what, s.src, kOpenMemory,
                                     s.hd.flags & kAlphaBit ? " + alpha" : ""));
      if (!OpenMedia(base, s)) {
        REXLOG_ERROR("[wwe2k14][bink] selftest media_open: {}: FAILED: {}", what, s.error);
        Close(base, s);
        ++fails;
      } else {
        fails += !FirstFrame(base, s, what, dir / ("media_" + MediaStem(e) + ".png"));
      }
    }
  }
  g_step.store("done");
  return fails ? 1 : 0;
}

inline int RunSelfTest(const rex::PPCImageInfo& image, const std::filesystem::path& game_root, const std::filesystem::path& user_root,
                       const std::filesystem::path& dir) {
  auto fail = [](const std::string& why) {
    REXLOG_ERROR("[wwe2k14][bink] selftest: set-up failed: {}", why);
    return 5;
  };
  // 1. the tool-mode runtime and the image, then every recompiled function in the table
  Step("runtime", "tool-mode runtime + game:\\default.xex (no GPU, no module launch)");
  std::string why;
  rex::Runtime* runtime = headless::StartToolRuntime(image, game_root, user_root, why);
  if (!runtime) return fail(why);
  auto* dispatcher = runtime->function_dispatcher();
  int listed = 0, set = 0;
  for (int i = 0; image.func_mappings && image.func_mappings[i].guest != 0; ++i) {
    if (!image.func_mappings[i].host) continue;
    ++listed;
    set += dispatcher->SetFunction(uint32_t(image.func_mappings[i].guest), image.func_mappings[i].host);
  }
  REXLOG_INFO("[wwe2k14][bink] selftest runtime: image loaded; {} of {} recompiled functions registered", set, listed);
  if (set == 0) return fail("no function registered in the table");
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) return fail("cannot create " + dir.string() + ": " + ec.message());

  // 2. the test on one guest thread
  auto* done = new std::promise<int>();  // never destroyed: a timed-out thread may still set it
  auto finished = done->get_future();
  uint8_t* base = runtime->memory()->virtual_membase();
  Step("thread", "starting the test's guest thread (XHostThread)");
  auto thread = rex::system::object_ref<rex::system::XHostThread>(new rex::system::XHostThread(
      runtime->kernel_state(), kSelfTestStack, 0, [done, base, dir] {
        done->set_value(SelfTestThread(base, dir));
        return 0;
      }));
  thread->set_name("Bink selftest");
  if (const rex::X_STATUS s = thread->Create(); XFAILED(s)) return fail(fmt::format("XHostThread::Create {:08X}", s));
  if (finished.wait_for(std::chrono::seconds(kSelfTestSeconds)) != std::future_status::ready) {
    REXLOG_ERROR("[wwe2k14][bink] selftest: TIMED OUT after {} s in step {}", kSelfTestSeconds, g_step.load());
    return 7;
  }
  return finished.get();
}

// The second statement of Wwe2k14App::OnPostInitLogging (after equiv::MaybeRun). Empty --wwe2k14_bink_selftest: returns false (nothing
// else happens). Otherwise it never returns: the self-test runs and the process exits with its code.
inline bool MaybeRun(const rex::PPCImageInfo& image, const std::filesystem::path& game_root, const std::filesystem::path& user_root) {
  const std::string dir = REXCVAR_GET(wwe2k14_bink_selftest);
  if (dir.empty()) return false;
  headless::QuietProcess();
  REXLOG_INFO("[wwe2k14][bink] selftest: headless (no window, GPU, audio or game thread); PNGs to {}", dir);
  const int rc = RunSelfTest(image, game_root, user_root, std::filesystem::path(dir));
  REXLOG_INFO("[wwe2k14][bink] selftest: exit {} ({})", rc,
              rc == 0   ? "both pictures written"
              : rc == 1 ? "a step failed: see its FAILED line"
              : rc == 5 ? "set-up failed"
                        : "timed out");
  rex::FlushLogging();
  std::_Exit(rc);
}

#else  // !_WIN32

inline bool MaybeRun(const rex::PPCImageInfo&, const std::filesystem::path&, const std::filesystem::path&) {
  if (REXCVAR_GET(wwe2k14_bink_selftest).empty()) return false;
  REXLOG_ERROR("[wwe2k14][bink] selftest: Windows only for now (the headless start, src/headless_start.h)");
  rex::FlushLogging();
  std::_Exit(5);
}

#endif  // _WIN32

}  // namespace wwe2k14::bink
