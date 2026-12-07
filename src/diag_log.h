// S115 DIAGLOG (docs\research\s115\DIAGLOG.md, docs\systems\logging.md "One diagnostic sink"): the ONE way a diagnostic line of ours leaves the process.
// The game sets the sink once (SceneHost::Start -> rdr::SetLogSink -> SetSink: HostLog, the rex run log that run_list keeps); a tool, rig or unit that sets
// none gets stderr, which is its own log. rdr::Log (src\renderer\problem.h) is the renderer's name for the same sink. Header only (an inline function's one
// static per module), no game or SDK includes, so any header can print through it without a link dependency.
// tools\scene\stderr_census_lint.py: a stderr / stdout print in src\ outside this file, the tools' own folders and the allow-list fails.
// Copyright (c) the wwe2k14-recomp authors. BSD-3-Clause.
#pragma once
#include <atomic>
#include <cstdarg>
#include <cstdio>

namespace wwe2k14::diag {

using Sink = void (*)(const char* line);   // one whole line, no trailing newline

inline std::atomic<Sink>& SinkRef() {
  static std::atomic<Sink> sink{nullptr};
  return sink;
}

// null = stderr (the default of every binary that sets nothing).
inline void SetSink(Sink sink) { SinkRef().store(sink, std::memory_order_release); }

inline void Line(const char* line) {
  if (const Sink sink = SinkRef().load(std::memory_order_acquire)) {
    sink(line);
  } else {
    std::fputs(line, stderr);
    std::fputc('\n', stderr);
  }
}

#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
inline void Print(const char* fmt, ...) {
  char line[8192];   // (rdr::Log's size: the longest census lines fit)
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(line, sizeof(line), fmt, args);
  va_end(args);
  Line(line);
}

}  // namespace wwe2k14::diag
