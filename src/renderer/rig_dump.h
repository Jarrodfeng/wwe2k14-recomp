#pragma once
// S115 RIGTOOLS (docs\research\s115\RIGTOOLS.md): the offline rigs' two instruments of the renderer. Both are OFF unless a rig sets them (tools\scene\host_rig.cpp
// --step-dump / --who). Compile-time dev only (kOn below): only a RDR_DEV build (the offline rigs, tools\scene\rig_objs.ps1; rplay / fview dev) READS the switches;
// the game and every player build compile each site out (no load, no label text, no name mutex).
//   1. g_steps: one JSON line per Render (renderer_parts\rig_dump.inc RigDumpSteps): the frame's compiled step list (Renderer::Impl::Compile), which of its steps THIS
//      render ran (the step loop's own skips: the RenderMode, the halfway frame's tick copy), each step's images written / read (a pass: its targets, its LOAD-ed targets,
//      the target / copy images its draws sample and which draws sample them; a copy: source / destination; a compute: its images; the present: its source) and each
//      image's facts (size, usage, class, carries state, the name its owner gave it: NameImage). tools\scene\rig_lifetime.py reads it (q lifetime).
//   2. g_who_on + g_who_box: every draw of every pass gets an occlusion query, and a pass of the box's shape (its aspect within 1 %) has each draw's scissor cut to the box:
//      the query then counts the samples the draw wrote INSIDE the box (depth / stencil / discard passed). Renderer::WhoRows reads them after the GPU is idle. A who render is
//      not a picture (outside the box the mapped passes draw nothing); tools\scene\who.py runs it and names the draws.
// Draw labels (g_labels_on): the scene front end (FrontEnd::Record / DrawInstanced) labels each draw it adds with its model / part / effect, by its index in the frame.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "api.h"

namespace rdr::rigdump {

// S115 RIGTOOLS review: the switches below exist in every build (a rig sets them), but every site in the renderer and the scene front end reads them through kOn, a
// compile-time constant: false outside RDR_DEV, so the game's per-Render / per-pass / per-draw sites fold away. The rigs build with RDR_DEV (tools\scene\rig_objs.ps1).
#ifdef RDR_DEV
inline constexpr bool kOn = true;
#else
inline constexpr bool kOn = false;
#endif

inline std::atomic<std::FILE*> g_steps{nullptr};   // the step dump (JSON lines); the rig opens and closes it

struct WhoBox {
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // the box, as fractions of the output (x1 / y1 exclusive)
  float aspect = 0;                        // the output's width / height: a pass of this shape is mapped to the box
};
inline std::atomic<bool> g_who_on{false};
inline WhoBox g_who_box{};   // written once by the rig BEFORE g_who_on is set (and before the first Render)
constexpr uint32_t kWhoCap = 16384;   // queries a render (one per draw); the rest are counted as overflow

struct WhoMeta {
  uint32_t pass = 0, op = 0, draw = 0;   // the pass (index in the frame's plan), the op, the draw (index in Frame::draws)
  uint32_t target = 0;                   // the pass's first colour target (else its depth)
  uint32_t pass_w = 0, pass_h = 0;       // the pass's real size
  uint32_t box_px = 0;                   // pixels of the box in this pass (0 = not mapped: the query counts the whole pass)
  uint32_t program = 0;
  uint8_t mapped = 0;
  uint32_t reads[4] = {};                // up to 4 target / copy-written images the draw samples (0 = none)
};
struct WhoRow : WhoMeta {
  std::string program_name;
  uint64_t samples = 0;
};
struct WhoResult {
  uint64_t serial = 0;     // the Render serial of the last render that ran the who queries
  uint32_t overflow = 0;   // draws past kWhoCap (not queried)
  std::vector<WhoRow> rows;
};

// The halfway frame's flag off (TEST ONLY: host_rig --tween-plant halfway_off): TickBlender::Blend leaves Frame::halfway false, so the renderer runs the tick's history
// copy in the halfway render too = the step behaviour before S112 CROWDBAND's fix (the lifetime lint's twin).
inline std::atomic<bool> g_plant_halfway_off{false};

// Image names: what the owner calls an image (set at creation; a dev view only, never read by the renderer's work).
inline std::mutex& NamesMutex() { static std::mutex m; return m; }
inline std::unordered_map<uint32_t, std::string>& NameMap() { static std::unordered_map<uint32_t, std::string> m; return m; }
inline void NameImage(ImageId id, const char* name) {
  if (!kOn || id == kNoImage || !name) return;
  std::lock_guard<std::mutex> lock(NamesMutex());
  NameMap()[uint32_t(id)] = name;
}
inline std::string ImageName(uint32_t id) {
  std::lock_guard<std::mutex> lock(NamesMutex());
  const auto it = NameMap().find(id);
  return it == NameMap().end() ? std::string() : it->second;
}

// Draw labels (index in the frame -> text). A label at an index not past the last one starts a new frame's list.
inline std::atomic<bool> g_labels_on{false};
inline std::mutex& LabelsMutex() { static std::mutex m; return m; }
inline std::vector<std::pair<uint32_t, std::string>>& LabelList() { static std::vector<std::pair<uint32_t, std::string>> v; return v; }
inline void Label(uint32_t draw, std::string text) {
  std::lock_guard<std::mutex> lock(LabelsMutex());
  auto& v = LabelList();
  if (!v.empty() && draw <= v.back().first) v.clear();
  v.emplace_back(draw, std::move(text));
}
inline std::vector<std::pair<uint32_t, std::string>> Labels() {
  std::lock_guard<std::mutex> lock(LabelsMutex());
  return LabelList();
}

// What the renderer's and the front end's sites read (kOn false = a constant false / null: the site folds away).
inline bool WhoOn() { return kOn && g_who_on.load(std::memory_order_relaxed); }
inline std::FILE* StepsFile() { return kOn ? g_steps.load(std::memory_order_relaxed) : nullptr; }
inline bool LabelsOn() { return kOn && g_labels_on.load(std::memory_order_relaxed); }
inline bool HalfwayOffPlant() { return kOn && g_plant_halfway_off.load(std::memory_order_relaxed); }

}  // namespace rdr::rigdump
