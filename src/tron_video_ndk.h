// wwe2k14 - S114 TRONSPHONE: the tron shim's video decoder on Android (src\tron_shim.h's TronVideo there; MfVideo, Media Foundation, on
// Windows). Before it the shim answered no MP4 / MOV / MKV tron on the phone (TryOpen returned 0 off Windows): a custom tron or a
// replacement video showed the game's own tron, or an idle big screen for a custom slot number. Same interface as MfVideo: Open, Next
// (the next frame into y / u / v, tightly packed I420 at the visible size, looping at the end), Rewind, SeekFrame; w, h, fps_num /
// fps_den, duration_100ns.
//   AMediaExtractor (the file's video track) -> AMediaCodec decoder (the phone's, usually hardware) -> an AImageReader surface
//   (YUV_420_888: the plane layout comes with each image as row / pixel strides, so no vendor colour format is guessed) -> the planes.
// The same pipeline as the Arena Viewer's player (src\assets\view\video_player_android.cpp), synchronous here: the movie thread asks for
// one frame per BinkDoFrame, as with Media Foundation's source reader on the PC.
#pragma once

#if defined(__ANDROID__)
#include <fcntl.h>
#include <media/NdkImage.h>
#include <media/NdkImageReader.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace wwe2k14::tron_shim {

class NdkVideo {
 public:
  NdkVideo() = default;
  NdkVideo(const NdkVideo&) = delete;
  NdkVideo& operator=(const NdkVideo&) = delete;
  ~NdkVideo() { Close(); }

  bool Open(const std::filesystem::path& path, std::string& err) {
    Close();
    fd_ = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd_ < 0) return err = "the file cannot be opened", false;
    struct stat st {};
    if (fstat(fd_, &st) != 0 || st.st_size <= 0) return err = "the file is empty", false;
    ex_ = AMediaExtractor_new();
    if (!ex_ || AMediaExtractor_setDataSourceFd(ex_, fd_, 0, off64_t(st.st_size)) != AMEDIA_OK)
      return err = "not a video this phone can read", false;
    AMediaFormat* fmt = nullptr;
    std::string mime;
    for (size_t i = 0, n = AMediaExtractor_getTrackCount(ex_); i < n && !fmt; ++i) {
      AMediaFormat* f = AMediaExtractor_getTrackFormat(ex_, i);
      const char* m = nullptr;
      if (f && AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &m) && m && std::strncmp(m, "video/", 6) == 0) {
        AMediaExtractor_selectTrack(ex_, i);
        fmt = f, mime = m;  // (the string belongs to the format: copied)
      } else if (f) {
        AMediaFormat_delete(f);
      }
    }
    if (!fmt) return err = "no video stream", false;
    int32_t vw = 0, vh = 0;
    AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_WIDTH, &vw);
    AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_HEIGHT, &vh);
    int64_t dur = 0;
    duration_100ns = AMediaFormat_getInt64(fmt, AMEDIAFORMAT_KEY_DURATION, &dur) && dur > 0 ? uint64_t(dur) * 10 : 0;
    int32_t ri = 0;
    float rf = 0;
    if (AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, &ri) && ri > 0) fps_num = uint32_t(ri) * 1000, fps_den = 1000;
    else if (AMediaFormat_getFloat(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, &rf) && rf > 1) fps_num = uint32_t(rf * 1000 + 0.5f), fps_den = 1000;
    if (vw <= 0 || vh <= 0 || vw > 8192 || vh > 8192) return AMediaFormat_delete(fmt), err = "bad video size", false;
    vw_ = vw, vh_ = vh, w = uint32_t(vw), h = uint32_t(vh);
    // 4 images: one being copied, the rest for the decoder to render into.
    if (AImageReader_new(vw, vh, AIMAGE_FORMAT_YUV_420_888, 4, &reader_) != AMEDIA_OK || !reader_)
      return AMediaFormat_delete(fmt), err = "no image reader for the video", false;
    ANativeWindow* win = nullptr;
    if (AImageReader_getWindow(reader_, &win) != AMEDIA_OK || !win) return AMediaFormat_delete(fmt), err = "no image reader window", false;
    dec_ = AMediaCodec_createDecoderByType(mime.c_str());
    if (!dec_) return AMediaFormat_delete(fmt), err = "this phone has no decoder for " + mime, false;
    const media_status_t cs = AMediaCodec_configure(dec_, fmt, win, nullptr, 0);
    AMediaFormat_delete(fmt);
    if (cs != AMEDIA_OK) return err = "the decoder refused the video", false;
    if (AMediaCodec_start(dec_) != AMEDIA_OK) return err = "the decoder did not start", false;
    started_ = true;
    return true;
  }

  // The next frame into y / u / v; at the end of the file it starts again (the tron loops). False on a decode error, and from then on
  // at once (S114 TRONSPHONE review): BinkDoFrame asks once per movie-thread pass, and that pass holds the game's movie critical section
  // (0x839293D0, entered by movie_control_thread_loop sub_82806958; the present sub_827E0018 only try-enters it and skips its copy), so a
  // decoder that gives nothing must cost its 1-2 s wait once, not on every pass: every movie on that thread would stop with it.
  bool Next() {
    if (broken_) return false;
    for (int tries = 0; tries < 2; ++tries) {
      if (ReadFrame()) return true;
      if (!at_end_) return broken_ = true, false;  // an error, not the end
      Rewind();
    }
    return broken_ = true, false;
  }
  void Rewind() { SeekUs(0); }
  void SeekFrame(uint32_t index) {  // 0-based
    SeekUs(int64_t(double(index) * double(fps_den) * 1e6 / double(fps_num)));
  }

  uint32_t w = 0, h = 0;  // visible size
  uint32_t fps_num = 30000, fps_den = 1001;
  uint64_t duration_100ns = 0;
  std::vector<uint8_t> y, u, v;  // visible planes, tightly packed (chroma (w+1)/2 x (h+1)/2)

 private:
  void Close() {
    if (dec_) {
      if (started_) AMediaCodec_stop(dec_);
      AMediaCodec_delete(dec_);
      dec_ = nullptr;
    }
    if (reader_) AImageReader_delete(reader_), reader_ = nullptr;
    if (ex_) AMediaExtractor_delete(ex_), ex_ = nullptr;
    if (fd_ >= 0) ::close(fd_), fd_ = -1;
    started_ = input_eos_ = at_end_ = broken_ = false;
    skip_until_us_ = -1;
  }

  // To time t (microseconds): the key frame before it, then frames before t are skipped (ReadFrame), so the next frame is the asked one.
  void SeekUs(int64_t t) {
    if (!dec_ || !ex_) return;
    AMediaExtractor_seekTo(ex_, std::max<int64_t>(0, t), AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
    AMediaCodec_flush(dec_);
    for (AImage* stale = nullptr; AImageReader_acquireNextImage(reader_, &stale) == AMEDIA_OK && stale; stale = nullptr)
      AImage_delete(stale);  // (anything rendered before the flush)
    input_eos_ = at_end_ = false;
    skip_until_us_ = t > 0 ? t : -1;
  }

  // Feeds the decoder what input it takes now (no wait).
  void Feed() {
    while (!input_eos_) {
      const ssize_t in = AMediaCodec_dequeueInputBuffer(dec_, 0);
      if (in < 0) return;
      size_t cap = 0;
      uint8_t* buf = AMediaCodec_getInputBuffer(dec_, size_t(in), &cap);
      const ssize_t n = buf ? AMediaExtractor_readSampleData(ex_, buf, cap) : -1;
      if (n < 0) {
        AMediaCodec_queueInputBuffer(dec_, size_t(in), 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
        input_eos_ = true;
        return;
      }
      AMediaCodec_queueInputBuffer(dec_, size_t(in), 0, size_t(n), uint64_t(std::max<int64_t>(0, AMediaExtractor_getSampleTime(ex_))), 0);
      AMediaExtractor_advance(ex_);
    }
  }

  // One decoded frame into the planes. False at the end of the stream (at_end_) or on an error (nothing for 2 s, a codec error).
  bool ReadFrame() {
    if (!dec_) return false;
    const auto t0 = std::chrono::steady_clock::now();
    const int64_t half_us = int64_t(0.5e6 * double(fps_den) / double(fps_num));
    while (!at_end_) {
      Feed();
      AMediaCodecBufferInfo info{};
      const ssize_t o = AMediaCodec_dequeueOutputBuffer(dec_, &info, 10000);
      if (o >= 0) {
        const bool eos = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
        const bool picture = info.size > 0;
        AMediaCodec_releaseOutputBuffer(dec_, size_t(o), picture);  // render = the picture goes to the image reader
        if (eos) at_end_ = true;
        if (!picture) continue;
        // The rendered picture reaches the reader asynchronously: wait for it (up to 1 s).
        const auto t1 = std::chrono::steady_clock::now();
        AImage* img = nullptr;
        while (AImageReader_acquireNextImage(reader_, &img) != AMEDIA_OK || !img) {
          img = nullptr;
          if (std::chrono::steady_clock::now() - t1 > std::chrono::seconds(1)) return false;
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (skip_until_us_ >= 0 && info.presentationTimeUs + half_us < skip_until_us_) {  // before the asked frame (a seek)
          AImage_delete(img);
          continue;
        }
        skip_until_us_ = -1;
        const bool ok = Copy(img);
        AImage_delete(img);
        return ok;
      }
      if (o != AMEDIACODEC_INFO_TRY_AGAIN_LATER && o != AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED && o != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)
        return false;  // a codec error
      if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(2)) return false;
    }
    return false;
  }

  // The image's visible part (its crop, at most the track's size) into y / u / v.
  bool Copy(AImage* img) {
    int32_t iw = 0, ih = 0;
    AImage_getWidth(img, &iw), AImage_getHeight(img, &ih);
    AImageCropRect crop{0, 0, iw, ih};
    AImage_getCropRect(img, &crop);
    int x0 = std::max(0, crop.left), y0 = std::max(0, crop.top);
    int cw_px = std::min(crop.right, iw) - x0, ch_px = std::min(crop.bottom, ih) - y0;
    if (cw_px <= 0 || ch_px <= 0) x0 = y0 = 0, cw_px = iw, ch_px = ih;
    x0 &= ~1, y0 &= ~1;  // (chroma pairs)
    const int vw = std::min(cw_px, vw_), vh = std::min(ch_px, vh_);
    if (vw <= 0 || vh <= 0) return false;
    uint8_t *py = nullptr, *pu = nullptr, *pv = nullptr;
    int ly = 0, lu = 0, lv = 0;
    int32_t sy = 0, su = 0, sv = 0, xu = 1, xv = 1;
    if (AImage_getPlaneData(img, 0, &py, &ly) != AMEDIA_OK || AImage_getPlaneData(img, 1, &pu, &lu) != AMEDIA_OK ||
        AImage_getPlaneData(img, 2, &pv, &lv) != AMEDIA_OK || !py || !pu || !pv)
      return false;
    AImage_getPlaneRowStride(img, 0, &sy), AImage_getPlaneRowStride(img, 1, &su), AImage_getPlaneRowStride(img, 2, &sv);
    AImage_getPlanePixelStride(img, 1, &xu), AImage_getPlanePixelStride(img, 2, &xv);
    if (sy <= 0 || su <= 0 || sv <= 0 || xu <= 0 || xv <= 0) return false;
    const uint32_t cw = (uint32_t(vw) + 1) / 2, ch = (uint32_t(vh) + 1) / 2;
    // (bounds: the last byte each plane read touches lies inside its data)
    auto inside = [](int64_t last, int len) { return last >= 0 && last < int64_t(len); };
    const int64_t cy1 = y0 / 2 + int64_t(ch) - 1, cx1 = x0 / 2 + int64_t(cw) - 1;
    if (!inside(int64_t(y0 + vh - 1) * sy + (x0 + vw - 1), ly) || !inside(cy1 * su + cx1 * xu, lu) || !inside(cy1 * sv + cx1 * xv, lv))
      return false;
    w = uint32_t(vw), h = uint32_t(vh);
    y.resize(size_t(w) * h), u.resize(size_t(cw) * ch), v.resize(size_t(cw) * ch);
    for (uint32_t r = 0; r < h; ++r) std::memcpy(&y[size_t(r) * w], py + int64_t(y0 + int(r)) * sy + x0, w);
    for (uint32_t r = 0; r < ch; ++r) {
      const uint8_t* ur = pu + int64_t(y0 / 2 + int(r)) * su + int64_t(x0 / 2) * xu;
      const uint8_t* vr = pv + int64_t(y0 / 2 + int(r)) * sv + int64_t(x0 / 2) * xv;
      uint8_t* du = &u[size_t(r) * cw];
      uint8_t* dv = &v[size_t(r) * cw];
      if (xu == 1) std::memcpy(du, ur, cw);
      else for (uint32_t c = 0; c < cw; ++c) du[c] = ur[int64_t(c) * xu];
      if (xv == 1) std::memcpy(dv, vr, cw);
      else for (uint32_t c = 0; c < cw; ++c) dv[c] = vr[int64_t(c) * xv];
    }
    return true;
  }

  int fd_ = -1;
  AMediaExtractor* ex_ = nullptr;
  AMediaCodec* dec_ = nullptr;
  AImageReader* reader_ = nullptr;
  int32_t vw_ = 0, vh_ = 0;
  bool started_ = false, input_eos_ = false, at_end_ = false;
  bool broken_ = false;  // the decoder failed (an error, nothing for 2 s, a picture that never reached the reader): Next gives up at once
  int64_t skip_until_us_ = -1;
};

}  // namespace wwe2k14::tron_shim
#endif  // __ANDROID__
