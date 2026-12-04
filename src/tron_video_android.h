// wwe2k14 - the phone's one MP4 / MOV / MKV decode routine (ndk_video::Decoder), shared by the game and the launcher: the tron shim's
// NdkVideo (src\tron_shim.h, TronVideo on Android; MfVideo, Media Foundation, on Windows) and the TRONS card's / Arena Viewer's player
// (src\assets\view\video_player_android.cpp) both decode through it, so the card shows what the game will play. S114 TRONSPHONE made the
// phone play MP4 / MOV / MKV trons at all (TryOpen returned 0 off Windows); S114 TRONBLACK (Jarrod 2026-12-04: "custom Titantrons are
// showing up as black for android players") moved the decoder's output from an AImageReader surface to the decoder's own memory
// (ByteBuffer output), read by its described layout:
//   AMediaExtractor (the file's video track) -> AMediaCodec decoder (the phone's, usually hardware), configured with NO surface and asked for
//   flexible YUV 4:2:0 (every video decoder takes it since Android 5.0; a decoder that refuses gets its own format) -> each output buffer read
//   through its layout (src\yuv_planes_core.h: MediaImage2 "image-data", else colour format + stride + slice height) and its crop into tight
//   I420 at the visible size.
// Why no surface: an AImageReader is fixed at YUV_420_888, 8-bit; a decoder whose picture is anything else (10-bit HEVC / VP9 / AV1 from a
// phone camera's HDR recording, P010) never delivers an image into it, so every frame timed out, the decoder was given up and the big screen
// stayed on planes no frame was written to. In its own memory every format the decoder can give is described, 10-bit included (the high
// byte), and the caller logs the layout chosen (layout()). Synchronous: the caller asks for one frame at a time (the movie thread once per
// BinkDoFrame; the player's worker per request). NDK and std only (no rex logging: the launcher builds it too); the callers log what it
// reports (layout(), why()).
#pragma once

#if defined(__ANDROID__)
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "yuv_planes_core.h"  // S114 TRONBLACK: the one decode-to-planes rule (strides, crop, 8 / 16-bit samples)

namespace wwe2k14::ndk_video {

// One decoded picture: tightly packed I420 at the visible size (chroma (w+1)/2 x (h+1)/2) and its presentation time.
struct Frame {
  std::vector<uint8_t> y, u, v;
  uint32_t w = 0, h = 0;
  int64_t pts_us = 0;
};

class Decoder {
 public:
  Decoder() = default;
  Decoder(const Decoder&) = delete;
  Decoder& operator=(const Decoder&) = delete;
  ~Decoder() { Close(); }

  bool Open(const std::string& path, std::string& err) {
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
    size_t track = 0;
    for (size_t i = 0, n = AMediaExtractor_getTrackCount(ex_); i < n && !fmt; ++i) {
      AMediaFormat* f = AMediaExtractor_getTrackFormat(ex_, i);
      const char* m = nullptr;
      if (f && AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &m) && m && std::strncmp(m, "video/", 6) == 0) {
        AMediaExtractor_selectTrack(ex_, i);
        fmt = f, mime = m, track = i;  // (the string belongs to the format: copied)
      } else if (f) {
        AMediaFormat_delete(f);
      }
    }
    if (!fmt) return err = "no video stream", false;
    int32_t vw = 0, vh = 0;
    AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_WIDTH, &vw);
    AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_HEIGHT, &vh);
    int64_t dur = 0;
    duration_us = AMediaFormat_getInt64(fmt, AMEDIAFORMAT_KEY_DURATION, &dur) && dur > 0 ? dur : 0;
    int32_t ri = 0;
    float rf = 0;
    if (AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, &ri) && ri > 0) fps_num = uint32_t(ri) * 1000, fps_den = 1000;
    else if (AMediaFormat_getFloat(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, &rf) && rf > 1) fps_num = uint32_t(rf * 1000 + 0.5f), fps_den = 1000;
    if (vw <= 0 || vh <= 0 || vw > 8192 || vh > 8192) return AMediaFormat_delete(fmt), err = "bad video size", false;
    width = vw, height = vh;
    // The decoder writes into its own memory (no surface): flexible YUV 4:2:0 asked first; a decoder that refuses that configure is made
    // again with the track's own format (its native output, described the same way).
    dec_ = AMediaCodec_createDecoderByType(mime.c_str());
    if (!dec_) return AMediaFormat_delete(fmt), err = "this phone has no decoder for " + mime, false;
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_COLOR_FORMAT, kColorFlexible);
    media_status_t cs = AMediaCodec_configure(dec_, fmt, nullptr, nullptr, 0);
    AMediaFormat_delete(fmt);
    asked_ = "flexible YUV asked";
    if (cs != AMEDIA_OK) {
      AMediaCodec_delete(dec_);
      dec_ = AMediaCodec_createDecoderByType(mime.c_str());
      AMediaFormat* own = dec_ ? AMediaExtractor_getTrackFormat(ex_, track) : nullptr;
      cs = own ? AMediaCodec_configure(dec_, own, nullptr, nullptr, 0) : AMEDIA_ERROR_UNKNOWN;
      if (own) AMediaFormat_delete(own);
      asked_ = "the decoder's own format (flexible YUV refused)";
    }
    if (!dec_ || cs != AMEDIA_OK) return err = "the decoder refused the video (" + mime + ")", false;
    if (AMediaCodec_start(dec_) != AMEDIA_OK) return err = "the decoder did not start", false;
    started_ = true;
    char* cname = nullptr;
    if (AMediaCodec_getName(dec_, &cname) == AMEDIA_OK && cname) codec_ = cname, AMediaCodec_releaseName(dec_, cname);
    mime_ = mime;
    return true;
  }

  void Close() {
    if (dec_) {
      if (started_) AMediaCodec_stop(dec_);
      AMediaCodec_delete(dec_);
      dec_ = nullptr;
    }
    if (ex_) AMediaExtractor_delete(ex_), ex_ = nullptr;
    if (fd_ >= 0) ::close(fd_), fd_ = -1;
    started_ = input_eos_ = at_end_ = false;
    frames_ = 0;
    width = height = 0, duration_us = 0, fps_num = 30000, fps_den = 1001;
    why_.clear(), layout_.clear(), codec_.clear(), mime_.clear(), asked_.clear();
  }

  // To time t (microseconds): the key frame at or before it; Read decodes forward from there.
  void SeekUs(int64_t t) {
    if (!dec_ || !ex_) return;
    AMediaExtractor_seekTo(ex_, std::max<int64_t>(0, t), AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC);
    AMediaCodec_flush(dec_);
    input_eos_ = at_end_ = false;
  }

  // The next decoded frame into `out`; frames timed before `keep_from_us` are released uncopied (a seek's run-up; -1 = keep every frame).
  // False at the end of the stream (at_end()) or on an error (why(): nothing for 2 s, a codec error, a layout that cannot be read).
  bool Read(Frame& out, int64_t keep_from_us = -1) {
    if (!dec_) return why_ = "no decoder", false;
    const auto t0 = std::chrono::steady_clock::now();
    while (!at_end_) {
      Feed();
      AMediaCodecBufferInfo info{};
      const ssize_t o = AMediaCodec_dequeueOutputBuffer(dec_, &info, 10000);
      if (o >= 0) {
        if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) at_end_ = true;
        if (info.size <= 0 || (keep_from_us >= 0 && info.presentationTimeUs < keep_from_us)) {
          AMediaCodec_releaseOutputBuffer(dec_, size_t(o), false);
          continue;
        }
        const bool ok = Copy(size_t(o), info, out);
        AMediaCodec_releaseOutputBuffer(dec_, size_t(o), false);
        if (ok) out.pts_us = info.presentationTimeUs, ++frames_;
        return ok;
      }
      if (o != AMEDIACODEC_INFO_TRY_AGAIN_LATER && o != AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED && o != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED)
        return why_ = "the decoder reported an error (" + std::to_string(o) + ")", false;
      if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(2)) return why_ = "the decoder gave nothing for 2 s", false;
    }
    return false;
  }

  bool at_end() const { return at_end_; }
  uint64_t frames() const { return frames_; }              // frames delivered since Open
  const std::string& why() const { return why_; }          // the last failure
  const std::string& layout() const { return layout_; }    // the first frame's layout and crop (for the caller's log)
  const std::string& codec() const { return codec_; }
  const std::string& mime() const { return mime_; }
  const std::string& asked() const { return asked_; }      // what the decoder was configured with

  int32_t width = 0, height = 0;  // the track's size
  uint32_t fps_num = 30000, fps_den = 1001;
  int64_t duration_us = 0;        // 0 = unknown

 private:
  static constexpr int32_t kColorFlexible = 0x7F420888;  // MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible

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

  // Output buffer `index` into out: its layout (the buffer's own format: image-data, else colour format + stride + slice height), its
  // crop (at most the track's size). The first frame since Open records the layout chosen (layout()).
  bool Copy(size_t index, const AMediaCodecBufferInfo& info, Frame& out) {
    size_t cap = 0;
    const uint8_t* buf = AMediaCodec_getOutputBuffer(dec_, index, &cap);
    if (!buf || info.offset < 0 || size_t(info.offset) + size_t(info.size) > cap) return why_ = "an output buffer outside its memory", false;
    AMediaFormat* f = AMediaCodec_getBufferFormat(dec_, index);
    if (!f) f = AMediaCodec_getOutputFormat(dec_);
    if (!f) return why_ = "no output format", false;
    const uint8_t* base = buf + info.offset;
    const size_t len = size_t(info.size);
    yuv_planes::Layout L;
    void* blob = nullptr;
    size_t bn = 0;
    int32_t color = 0, fw = 0, fh = 0, stride = 0, slice = 0;
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, &color);
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_WIDTH, &fw);
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_HEIGHT, &fh);
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_STRIDE, &stride);
    AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_SLICE_HEIGHT, &slice);
    const bool ok = (AMediaFormat_getBuffer(f, "image-data", &blob, &bn) &&
                     yuv_planes::FromMediaImage(static_cast<const uint8_t*>(blob), bn, base, len, L)) ||
                    yuv_planes::FromColorFormat(color, fw, fh, stride, slice, base, len, L);
    int32_t cl = 0, ct = 0, cr = -1, cb = -1;
    const bool crop = AMediaFormat_getRect(f, AMEDIAFORMAT_KEY_DISPLAY_CROP, &cl, &ct, &cr, &cb) && cr >= cl && cb >= ct;  // (inclusive)
    AMediaFormat_delete(f);
    if (!ok) {
      char hex[16];
      std::snprintf(hex, sizeof hex, "0x%X", uint32_t(color));
      return why_ = std::string("an output layout this code does not read (colour format ") + hex + ", no image-data)", false;
    }
    const uint32_t x0 = crop ? uint32_t(std::max(0, cl)) : 0, y0 = crop ? uint32_t(std::max(0, ct)) : 0;
    const uint32_t cw = std::min(crop ? uint32_t(cr - cl + 1) : L.w, uint32_t(width)), ch = std::min(crop ? uint32_t(cb - ct + 1) : L.h, uint32_t(height));
    uint32_t ow = 0, oh = 0;
    if (!yuv_planes::ToI420(L, x0, y0, cw, ch, out.y, out.u, out.v, ow, oh))
      return why_ = "the frame's layout reads outside its buffer (" + L.what + ")", false;
    out.w = ow, out.h = oh;
    if (!frames_)
      layout_ = L.what + ", crop " + std::to_string(ow) + "x" + std::to_string(oh) + " at " + std::to_string(x0 & ~1u) + "," +
                std::to_string(y0 & ~1u);
    return true;
  }

  int fd_ = -1;
  AMediaExtractor* ex_ = nullptr;
  AMediaCodec* dec_ = nullptr;
  bool started_ = false, input_eos_ = false, at_end_ = false;
  uint64_t frames_ = 0;
  std::string why_, layout_, codec_, mime_, asked_;
};

}  // namespace wwe2k14::ndk_video
#endif  // __ANDROID__
