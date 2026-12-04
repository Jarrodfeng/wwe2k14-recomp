// Session 98 (phone tron video, Jarrod: "Titantrons and other videos don't seem to reliably play when entrance mode is selected, often
// stuck on the first frame"): the Android backend of video_player.h, the phone's twin of video_player.cpp (Media Foundation). The MP4s
// are the ones the phone's tron export wrote (src\tron_export.h, NDK encoder) or the player's own mod videos.
//   The phone's one decode routine (src\tron_video_android.h ndk_video::Decoder, S114 TRONBLACK: the game's tron shim decodes through it
//   too, so the TRONS card shows what the game will play): extractor -> decoder into its own memory -> tight I420 by the layout the
//   decoder describes (8-bit and 10-bit) -> RGBA here (BT.601 limited range, as the export's PNGs). Before it this player read an 8-bit
//   AImageReader surface, which a 10-bit file never reaches.
// Same rules as the PC backend: one decoder guarded by a mutex; a picture is chosen by time stamp only (the last frame with pts <= t), so
// a seek and a forward read give the same picture; a request less than 2 s ahead of the current picture decodes forward, anything else
// seeks to the previous key frame (the export writes one a second) and decodes forward from there.
#include "../../thread_name.h"  // S102 H1
#include "../../tron_video_android.h"  // S114 TRONBLACK: ndk_video::Decoder, the phone's one decode routine (the game's tron shim uses it)
#include "video_player.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace view {
namespace {

constexpr int64_t kSec = 1000000;  // microseconds (the NDK's time unit)

void Log(const char* fmt, const char* path, const char* what) {
  __android_log_print(ANDROID_LOG_WARN, "wwe2k14-viewer", fmt, path, what);
  std::fprintf(stderr, fmt, path, what);
  std::fprintf(stderr, "\n");
}

inline uint8_t Clamp8(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

}  // namespace

struct VideoPlayer::Impl {
  // ---- the decoder (guarded by `mu`)
  std::mutex mu;
  std::string path;
  wwe2k14::ndk_video::Decoder dec;
  double duration = 0;
  bool open = false, have_cur = false;
  int64_t cur_pts = 0;
  VideoFrame cur;
  wwe2k14::ndk_video::Frame nxt, pick;  // nxt: decoded ahead, not yet shown (have_nxt); pick: GetLocked's choice (kept: its buffers are reused)
  bool have_nxt = false;
  std::string open_err;
  // Review: a decoder error marks the player broken; the next request reopens it once; broken again = given up: the player reports
  // not open and refuses to open that file again (dead_path), so the stage slot keeps its still with no stall per frame.
  bool broken = false;
  int reopens = 0;
  std::string dead_path;

  // ---- the worker
  std::thread th;
  std::mutex wmu;
  std::condition_variable cv;
  bool stop = false, has_req = false;
  double req_t = 0;
  VideoFrame latest;
  uint64_t serial = 0;

  void CloseLocked() {
    dec.Close();
    open = have_cur = have_nxt = broken = false;
    cur = VideoFrame();
  }

  bool OpenLocked(const std::string& p, std::string& err) {
    CloseLocked();
    path = p;
    if (!dec.Open(p, err)) return false;
    duration = dec.duration_us > 0 ? double(dec.duration_us) / double(kSec) : 0;
    open = true;
    return true;
  }

  // Decodes the next frame into nxt. False at the end of the stream / on an error (the decoder's reason is logged; broken).
  bool ReadNext() {
    have_nxt = false;
    if (dec.Read(nxt)) {
      if (dec.frames() == 1)  // (one line per open: what the phone's decoder handed back)
        Log("video_player: %s: %s", path.c_str(), ("decoder " + dec.codec() + " (" + dec.mime() + "), " + dec.asked() + ": " + dec.layout()).c_str());
      return have_nxt = true;
    }
    if (dec.at_end()) return false;
    // a codec error (e.g. the system took the hardware decoder back), nothing for 2 s, a layout it cannot read: mark broken - one reopen,
    // then the still (GetLocked; not once per frame)
    Log("video_player: %s: %s", path.c_str(), dec.why().c_str());
    return broken = true, false;
  }

  // A decoded frame (tight I420) into RGBA.
  static bool Convert(const wwe2k14::ndk_video::Frame& f, VideoFrame& out) {
    const int w = int(f.w), h = int(f.h), cw = (w + 1) / 2;
    if (w <= 0 || h <= 0 || f.y.size() < size_t(w) * h || f.u.size() < size_t(cw) * ((h + 1) / 2) || f.v.size() < f.u.size()) return false;
    out.w = w, out.h = h;
    out.rgba.resize(size_t(w) * h * 4);
    // BT.601 limited range in 16.16 fixed point (the export's WritePng: 1.164, 1.596, 0.392, 0.813, 2.017), row by row: the luma term
    // from a table, the three chroma terms once per chroma sample (two pixels share one).
    static const struct Lut {
      int y[256], rv[256], gu[256], gv[256], bu[256];
      Lut() {
        for (int i = 0; i < 256; ++i)
          y[i] = (i - 16) * 76284 + 32768, rv[i] = 104595 * (i - 128), gu[i] = -25690 * (i - 128), gv[i] = -53281 * (i - 128),
          bu[i] = 132186 * (i - 128);
      }
    } L;
    for (int y = 0; y < h; ++y) {
      const uint8_t* yr = &f.y[size_t(y) * w];
      const uint8_t* ur = &f.u[size_t(y / 2) * cw];
      const uint8_t* vr = &f.v[size_t(y / 2) * cw];
      uint8_t* d = &out.rgba[size_t(y) * w * 4];
      int r = 0, g = 0, b = 0, last_cx = -1;
      for (int x = 0; x < w; ++x, d += 4) {
        const int cx = x >> 1;
        if (cx != last_cx) {
          const int U = ur[cx], V = vr[cx];
          r = L.rv[V], g = L.gu[U] + L.gv[V], b = L.bu[U], last_cx = cx;
        }
        const int Y = L.y[yr[x]];
        d[0] = Clamp8((Y + r) >> 16), d[1] = Clamp8((Y + g) >> 16), d[2] = Clamp8((Y + b) >> 16), d[3] = 255;
      }
    }
    return true;
  }

  void Seek(int64_t t) {
    dec.SeekUs(t);
    have_nxt = have_cur = false;
  }

  // The picture for time t (seconds, already inside [0, duration)). Caller holds mu.
  bool GetLocked(double t, VideoFrame& out, std::string& err) {
    if (open && broken) {
      const std::string p = path;
      std::string e;
      if (reopens++ < 1 && OpenLocked(p, e)) {
        broken = false;
        Log("video_player: %s: %s", p.c_str(), "reopened after a decoder error");
      } else {
        CloseLocked();
        path = p, dead_path = p, open_err = e.empty() ? "the video decoder stopped" : e;
        Log("video_player: %s: %s", p.c_str(), "given up after a decoder error (the still stays)");
      }
    }
    if (!open) return err = open_err.empty() ? "no video open" : open_err, false;
    const int64_t target = int64_t(std::llround(std::max(0.0, t) * double(kSec)));
    const bool forward = have_cur && target >= cur_pts && target - cur_pts < 2 * kSec;
    if (!forward) Seek(target);
    bool have_pick = false;  // pick: the newest frame with pts <= target
    int loops = 0;
    for (; loops < 4000; ++loops) {
      if (!have_nxt && !dec.at_end() && !ReadNext()) break;
      if (!have_nxt) break;
      if (nxt.pts_us <= target || (!have_cur && !have_pick)) {  // (a clip that starts after t still shows its first picture)
        std::swap(pick, nxt);
        have_pick = true, have_nxt = false;
        if (pick.pts_us > target) break;
      } else {
        break;
      }
    }
    if (loops >= 4000) {  // the decode-forward cap: a wrong frame would be worse than none
      std::fprintf(stderr, "video_player: %s: gave up reading forward to %.3f s\n", path.c_str(), t);
      return err = "could not reach the requested time in the video", false;
    }
    if (have_pick) {
      if (!Convert(pick, cur)) return err = "could not convert a video frame", false;
      cur_pts = pick.pts_us, have_cur = true;
    }
    if (!have_cur || !cur.ok()) return err = "no frame could be read from the video", false;
    out = cur;
    return true;
  }
  double Wrap(double t) const {
    if (duration > 0.05) {
      t = std::fmod(t, duration);
      if (t < 0) t += duration;
    } else if (t < 0) {
      t = 0;
    }
    return t;
  }

  void WorkerMain() {
    std::unique_lock<std::mutex> lk(wmu);
    while (!stop) {
      cv.wait(lk, [&] { return stop || has_req; });
      if (stop) break;
      const double t = req_t;
      has_req = false;
      lk.unlock();
      VideoFrame f;
      std::string e;
      bool ok;
      {
        std::lock_guard<std::mutex> g(mu);
        ok = GetLocked(Wrap(t), f, e);
      }
      lk.lock();
      if (ok) latest = std::move(f), ++serial;
    }
  }
  void StopWorker() {
    if (!th.joinable()) return;
    {
      std::lock_guard<std::mutex> g(wmu);
      stop = true;
    }
    cv.notify_all();
    th.join();
    stop = false, has_req = false;
  }
};

VideoPlayer::VideoPlayer() : p_(new Impl) {}
VideoPlayer::~VideoPlayer() { Close(); }

bool VideoPlayer::Open(const std::string& utf8_path, std::string& err) {
  Close();
  std::lock_guard<std::mutex> g(p_->mu);
  if (!p_->dead_path.empty() && p_->dead_path == utf8_path) {  // (its decoder failed twice: keep the still, do not stall again)
    err = p_->open_err.empty() ? "the video decoder stopped" : p_->open_err;
    p_->path = utf8_path;
    return false;
  }
  p_->reopens = 0;
  if (!p_->OpenLocked(utf8_path, err)) {
    p_->open_err = err;
    Log("video_player: %s: %s", utf8_path.c_str(), err.c_str());
    p_->CloseLocked();
    p_->path = utf8_path;
    return false;
  }
  p_->open_err.clear();
  return true;
}
void VideoPlayer::Close() {
  p_->StopWorker();
  {
    std::lock_guard<std::mutex> g(p_->mu);
    p_->CloseLocked();
    p_->path.clear();
  }
  std::lock_guard<std::mutex> g2(p_->wmu);
  p_->latest = VideoFrame();
  p_->serial = 0;
}
bool VideoPlayer::IsOpen() const { return p_->open; }
const std::string& VideoPlayer::Path() const { return p_->path; }
double VideoPlayer::Duration() const { return p_->duration; }

bool VideoPlayer::FrameAt(double t, VideoFrame& out, std::string& err) {
  std::lock_guard<std::mutex> g(p_->mu);
  return p_->GetLocked(p_->Wrap(t), out, err);
}

void VideoPlayer::Request(double t) {
  if (!p_->open) return;
  if (!p_->th.joinable()) p_->th = std::thread([this] { wwe2k14::NameThread(L"view_video"); p_->WorkerMain(); });
  {
    std::lock_guard<std::mutex> g(p_->wmu);
    p_->req_t = t, p_->has_req = true;
  }
  p_->cv.notify_one();
}

bool VideoPlayer::TakeLatest(VideoFrame& out, uint64_t& serial) {
  std::lock_guard<std::mutex> g(p_->wmu);
  if (p_->serial == serial || !p_->latest.ok()) return false;
  out = p_->latest, serial = p_->serial;
  return true;
}

}  // namespace view
