// S115 PIPESAVE (docs\research\s115\PIPESAVE.md): WHEN the pipeline store saves (the list pipelines.bin and the driver's pipeline_cache.bin).
// Header-only, no Vulkan, no clock of its own (the caller passes milliseconds): tools\renderer\psave_unit.cpp includes it alone.
//
// Before S115 the store saved only on a 30 s timer started at boot (and at a clean quit), so a phone killed by the low-memory killer (SIGKILL: no
// shutdown code runs) in its first 30 s kept none of the pipelines it had compiled, and compiled them all again at every start. Now new work is
// saved as soon as it exists, at the natural points:
//   - Renderer::Create's end (Renderer::Impl::StoreBootSave): the compute pipelines it made, at once;
//   - a burst of builds is over (none for kQuietMs): the end of a loading hold, the list's prebuild done, an on-demand group mid-play;
//   - builds that never pause (a long loading hold) are still saved every kLongBuildMs, so a kill mid-hold keeps what was made;
//   - two saves of new work start at least kMinGapMs apart (coalesced).
// What is dirty WITHOUT new work (the list's "seen" stamps of prebuilt pipelines drawn, a failed write to retry) keeps the old slow cadence
// (RendererOptions::pipeline_save_interval_ms, 30 s): it only ages records, a kill that loses it costs nothing at the next start.
// The save itself runs on the store's worker (pipeline_store.inc StoreSave), so no trigger here stalls a frame.
#pragma once
#include <cstdint>

namespace rdr::psave {

inline constexpr int64_t kQuietMs = 1000;       // a burst of builds is over when none came for this long
inline constexpr int64_t kMinGapMs = 5000;      // saves of new work start at least this far apart (coalesced)
inline constexpr int64_t kLongBuildMs = 10000;  // builds that never pause are saved this long after the first unsaved one

enum class Why : uint8_t { None, Settled, Building, Ageing };

// The render thread's save clock (Renderer::Impl::store_clock). All times in ms of one steady clock.
struct Clock {
  bool new_work = false;          // a pipeline was built since the last save began
  int64_t first_new_ms = 0;       // the oldest unsaved build
  int64_t last_build_ms = 0;      // the newest build
  int64_t last_save_ms = -(int64_t(1) << 40);   // the last save began (no save yet: the gap test passes at once)
  int64_t ageing_from_ms = 0;     // the slow cadence counts from here: the store's start (StoreInit), then each save
  void Start(int64_t now) { ageing_from_ms = now; }
  void Built(int64_t now) {
    if (!new_work) first_new_ms = now;
    new_work = true;
    last_build_ms = now;
  }
  void Saved(int64_t now) {
    new_work = false;
    last_save_ms = ageing_from_ms = now;
  }
};

// Whether to save now. `other_dirty`: the list or the cache is dirty, or a write is to be retried, with or without new work. `ageing_ms`: the slow cadence.
inline Why Decide(const Clock& c, int64_t now, bool other_dirty, int64_t ageing_ms) {
  if (c.new_work) {
    if (now - c.last_save_ms < kMinGapMs) return Why::None;
    if (now - c.last_build_ms >= kQuietMs) return Why::Settled;
    if (now - c.first_new_ms >= kLongBuildMs) return Why::Building;
    return Why::None;
  }
  if (other_dirty && now - c.ageing_from_ms >= ageing_ms) return Why::Ageing;
  return Why::None;
}

// The log's words for a save (pipeline_store.inc: "[rdr][pipestore] saved<tag>: ...").
inline const char* Tag(Why w) {
  switch (w) {
    case Why::Settled: return " (builds settled)";
    case Why::Building: return " (still building)";
    case Why::Ageing: return " (list ageing)";
    default: return "";
  }
}

}  // namespace rdr::psave
