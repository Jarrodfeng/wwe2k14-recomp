#pragma once
// S115 RIGTOOLS (docs\research\s115\RIGTOOLS.md): host_rig's --who and --step-dump (src\renderer\rig_dump.h). The rig prints RAW lines only; tools\scene\who.py
// (which draw wrote these pixels) and tools\scene\rig_lifetime.py (each image's writers / readers per render, the halfway lint) read them.
//   --who X0,Y0,X1,Y1   inclusive pixels of the --size output: every draw counts the samples it wrote inside the box (rig_dump.inc). After the frames:
//                       "who serial S overflow K box X0 Y0 X1 Y1 size W H rows N", one "who row ..." per draw that wrote samples, "who label DRAW TEXT" for those draws.
//   --step-dump FILE    one JSON line per Render (the compiled step list, what ran, images written / read, image facts); the draw labels are on with it.
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>

#include "../../src/renderer/renderer.h"
#include "../../src/renderer/rig_dump.h"

namespace host_rig_who {

inline int g_box[4] = {0, 0, 0, 0};
inline uint32_t g_w = 0, g_h = 0;

// Arms the who queries and the draw labels before the first Render. false = a malformed box (said on stderr).
inline bool Arm(const std::string& arg, uint32_t w, uint32_t h) {
  if (arg.empty()) return true;
  int b[4] = {0, 0, 0, 0};
  if (std::sscanf(arg.c_str(), "%d,%d,%d,%d", &b[0], &b[1], &b[2], &b[3]) != 4 || b[0] < 0 || b[1] < 0 || b[2] < b[0] || b[3] < b[1] || b[2] >= int(w) || b[3] >= int(h)) {
    std::fprintf(stderr, "host_rig: FAIL --who %s: want X0,Y0,X1,Y1 (inclusive pixels) inside %ux%u\n", arg.c_str(), w, h);
    return false;
  }
  for (int k = 0; k < 4; ++k) g_box[k] = b[k];
  g_w = w, g_h = h;
  rdr::rigdump::WhoBox box;
  box.x0 = float(b[0]) / float(w), box.y0 = float(b[1]) / float(h), box.x1 = float(b[2] + 1) / float(w), box.y1 = float(b[3] + 1) / float(h);
  box.aspect = float(w) / float(h);
  rdr::rigdump::g_who_box = box;
  rdr::rigdump::g_labels_on.store(true);
  rdr::rigdump::g_who_on.store(true);
  return true;
}

inline bool OpenDump(const std::string& path) {
  if (path.empty()) return true;
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) {
    std::fprintf(stderr, "host_rig: FAIL --step-dump %s: cannot open\n", path.c_str());
    return false;
  }
  rdr::rigdump::g_labels_on.store(true);
  rdr::rigdump::g_steps.store(f);
  return true;
}

inline void CloseDump() {   // after the last Render (ref: after WaitIdle; host: after Stop)
  if (std::FILE* f = rdr::rigdump::g_steps.exchange(nullptr)) std::fclose(f);
}

// The who rows of the last render that ran them (Renderer::WhoRows waits for the GPU): only the draws that wrote samples, then their labels.
inline void Report(rdr::Renderer& renderer) {
  if (!rdr::rigdump::g_who_on.load()) return;
  const rdr::rigdump::WhoResult res = renderer.WhoRows();
  size_t hit = 0;
  std::set<uint32_t> draws;
  for (const rdr::rigdump::WhoRow& r : res.rows) hit += r.samples ? 1 : 0;
  std::printf("who serial %llu overflow %u box %d %d %d %d size %u %u rows %zu hit %zu\n", (unsigned long long)res.serial, res.overflow, g_box[0], g_box[1], g_box[2], g_box[3], g_w, g_h, res.rows.size(), hit);
  for (const rdr::rigdump::WhoRow& r : res.rows) {
    if (!r.samples) continue;
    std::string reads;
    for (uint32_t k = 0; k < 4 && r.reads[k]; ++k) reads += (reads.empty() ? "" : ",") + std::to_string(r.reads[k]);
    std::printf("who row pass %u op %u draw %u target %u pw %u ph %u mapped %u box_px %u samples %llu reads %s prog %s\n", r.pass, r.op, r.draw, r.target, r.pass_w, r.pass_h, unsigned(r.mapped), r.box_px,
                (unsigned long long)r.samples, reads.empty() ? "-" : reads.c_str(), r.program_name.c_str());
    draws.insert(r.draw);
  }
  for (const auto& l : rdr::rigdump::Labels()) {
    if (!draws.count(l.first)) continue;
    std::string t = l.second;
    for (char& ch : t) if (ch == '\n' || ch == '\r') ch = ' ';
    std::printf("who label %u %s\n", l.first, t.c_str());
  }
  std::fflush(stdout);
}

}  // namespace host_rig_who
