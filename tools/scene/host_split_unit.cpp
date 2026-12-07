// S115 MATCHSPLIT: unit of src\renderer_host\host_split.h (the scene host's frame split: the device's rung, the per-frame decision, the census line, the proof's frame hash).
// No game, no SDK, no GPU. Built and run by tools\scene\host_split_check.py. The stage itself (RecordStage on the real SceneHost, its order and its twin) is
// tools\scene\host_split_rig.py's.
// entry: wwe2k14::scene_host::host_split::Decide, Rung, RungLine, Census::Line, FrameHash
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/renderer_host/host_split.h"

namespace hs = wwe2k14::scene_host::host_split;

static int g_checks = 0, g_failed = 0;
static void Check(bool ok, const char* name) {
  ++g_checks;
  if (!ok) ++g_failed, std::printf("FAIL %s\n", name);
}

int main() {
  // The rung (S115 MATCHSPLIT review): every core counts, whatever its cluster: nothing is pinned (the scheduler places rdr_record as it places rdr_host), the split never
  // adds CPU work, and its critical path max(build + record, render) beats the serial sum unless the render's core is ~2.8x slower than the host's (#559: 17.8 / 6.4).
  // A cluster clock rule refused the 2+6 phones whose "slow" six are big cores (Snapdragon 8 Elite: 6 x 3.53 + 2 x 4.32 GHz) and an MT6835 whose A76s throttle below its A55s.
  Check(hs::Rung({2, 2, false}) == 0, "rung.two_cores");
  Check(hs::Rung({3, 3, false}) == 0, "rung.three_cores");
  Check(hs::Rung({4, 4, false}) == 1, "rung.four_alike");
  Check(hs::Rung({8, 8, false}) == 1, "rung.pc_alike");
  Check(hs::Rung({8, 4, true}) == 1, "rung.4_plus_4 (Snapdragon 6 Gen 1, #559)");
  Check(hs::Rung({8, 2, true}) == 1, "rung.2_plus_6 (Snapdragon 8 Elite: six 3.53 GHz cores are the slowest cluster; MT6835, #584)");
  Check(hs::Rung({6, 2, true}) == 1, "rung.2_plus_4");
  Check(hs::RungLine({3, 3, false}, 0).find("rung 0 of 1") != std::string::npos && hs::RungLine({3, 3, false}, 0).find("fewer than 4 cores") != std::string::npos, "rung.line");

  // The cores the device HAS (S115: /sys/devices/system/cpu/possible), not the ones online when the run starts: a phone with cores parked still splits.
  Check(hs::CountCpuList("0-7\n") == 8, "cores.range");
  Check(hs::CountCpuList("0-3,4-7") == 8, "cores.two_ranges");
  Check(hs::CountCpuList("0-3,6\n") == 5, "cores.range_and_one");
  Check(hs::CountCpuList("0") == 1, "cores.one");
  Check(hs::CountCpuList("") == 0 && hs::CountCpuList(nullptr) == 0, "cores.empty");
  Check(hs::CountCpuList("7-3") == 0 && hs::CountCpuList("0-x") == 0 && hs::CountCpuList("abc") == 0, "cores.damaged");
  Check(hs::Rung({hs::CountCpuList("0-7"), 8, false}) == 1, "cores.parked_phone_splits (4 online of 8 at start)");

  // The decision: the switch, the rung, then each reason the frame stays on rdr_host.
  hs::Inputs in;
  Check(hs::Decide(in) == hs::kOff, "decide.off");
  in.on = true;
  Check(hs::Decide(in) == hs::kNoRung, "decide.no_rung");
  in.rung = 1;
  Check(hs::Decide(in) == hs::kSplit, "decide.split");
  struct One { bool hs::Inputs::*field; int why; const char* name; };
  const One ones[] = {{&hs::Inputs::tween, hs::kTween, "decide.tween"}, {&hs::Inputs::precompile, hs::kPrecompile, "decide.precompile"}, {&hs::Inputs::shots, hs::kShots, "decide.shots"},
                      {&hs::Inputs::portrait, hs::kPortrait, "decide.portrait"}, {&hs::Inputs::held_start, hs::kHeldStart, "decide.held_start"}, {&hs::Inputs::plane_log, hs::kPlaneLog, "decide.plane_log"}};
  for (const One& o : ones) {
    hs::Inputs x = in;
    x.*(o.field) = true;
    Check(hs::Decide(x) == o.why, o.name);
  }

  // The census: counted by reason, the window restarts at each line.
  hs::Census c;
  for (int i = 0; i < 3; ++i) c.Note(hs::kSplit);
  c.Note(hs::kShots), c.Note(hs::kShots), c.Note(hs::kLate);
  const std::string l1 = c.Line();
  std::printf("%s\n", l1.c_str());
  Check(l1.find("record stage 3, on rdr_host 3 (read-backs 2, late") != std::string::npos, "census.line");
  Check(c.Line().find("record stage 0, on rdr_host 0") != std::string::npos, "census.window");

  // The frame hash: the bytes a frame tells the renderer, not where they live; the seal is the hand-over's, not the frame's.
  std::vector<uint8_t> k1(512, 7), k2(512, 7);
  std::vector<rdr::DrawOp> d1(3), d2(3);
  rdr::Frame a, b;
  a.tick = b.tick = 42;
  a.constants = {k1.data(), uint32_t(k1.size())}, b.constants = {k2.data(), uint32_t(k2.size())};
  a.draws = {d1.data(), uint32_t(d1.size())}, b.draws = {d2.data(), uint32_t(d2.size())};
  b.upload_seal = 9;
  Check(hs::FrameHash(a) == hs::FrameHash(b), "hash.same_bytes_other_buffers");
  k2[100] = 8;
  Check(hs::FrameHash(a) != hs::FrameHash(b), "hash.constant_byte");
  k2[100] = 7, b.tick = 43;
  Check(hs::FrameHash(a) != hs::FrameHash(b), "hash.tick");
  b.tick = 42, b.draws.count = 2;
  Check(hs::FrameHash(a) != hs::FrameHash(b), "hash.draw_count");

  std::printf("host_split_unit: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
