// S115 BGFRAME (GitHub #593: a phone report named a 48.5 s frame, the app in the background, its worst moment): a frames_NNN.csv row whose not_game
// cell is 1 (src/frame_stats.cpp: the app out of front, a harness pause) is no frame sample for the readers the player sees. Planted twins: the same
// csv with the cell 0 must be read as a sample (so a reader that ignores the column FAILs here).
// Build + run: py -I tools\tests\frames_not_game_unit.py
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../../src/launcher_mobile/share_report.h"
#include "../../src/launcher_mobile/ladder.h"
#include "../../src/launcher/bench_button.h"

namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const char* name, const std::string& detail) {
  std::printf("%s  %-44s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
  g_fail += !ok;
}

static const char* kHead = "frame,t_seconds,frame_ms,game_cpu_ms,gpu_ms,scene,presented,present_gap_ms,not_game\n";

// 3000 frames of 16.7 ms; frame 1500 is 48531 ms (the background, marked `mark`); frame 2500 is a real 60 ms frame.
static std::string PhoneCsv(int mark) {
  std::string s = kHead;
  double t = 0;
  for (int f = 2; f <= 3000; ++f) {
    const double ms = f == 1500 ? 48531.0 : f == 2500 ? 60.0 : 16.7;
    t += ms / 1000.0;
    char row[160];
    std::snprintf(row, sizeof row, "%d,%.3f,%.3f,5.0,8.0,,1,%.3f,%d\n", f, t, ms, ms, f == 1500 ? mark : 0);
    s += row;
  }
  return s;
}

// 3200 frames of 20 ms after t = 11 s, one 48000 ms row marked `mark` (ladder.h MeanFps: 50 fps when the row is left out).
static std::string LadderCsv(int mark) {
  std::string s = kHead;
  double t = 11;
  for (int f = 2; f <= 3200; ++f) {
    const double ms = f == 1600 ? 48000.0 : 20.0;
    t += ms / 1000.0;
    char row[160];
    std::snprintf(row, sizeof row, "%d,%.3f,%.3f,5.0,8.0,,1,%.3f,%d\n", f, t, ms, ms, f == 1600 ? mark : 0);
    s += row;
  }
  return s;
}

static void WriteFile(const fs::path& p, const std::string& text) {
  std::ofstream o(p, std::ios::binary);
  o << text;
}

static std::string WorstMoments(const std::string& report) {
  const size_t a = report.find("Worst 5 moments");
  const size_t b = report.find("\nHeat\n");
  return a == std::string::npos ? std::string() : report.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "wwe2k14_frames_not_game_unit";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir);
  const fs::path log = dir / "wwe2k14_001.log";
  WriteFile(log,
            "[wwe2k14][frames] t=630 s, frames 26800-27100: 60.0 fps, avg 16.7 ms, p95 17.0 ms, worst 20 ms, hitches 0\n"
            "[wwe2k14][frames] t=700 s, frames 27101-28400: 58.0 fps, avg 17.2 ms, p95 18.0 ms, worst 40 ms, hitches 0, 1095 frames left out "
            "(not the game's: the app out of front or a harness pause)\n");

  // 1. The phone report's Worst 5 moments.
  for (int mark : {1, 0}) {
    const fs::path csv = dir / "frames_001.csv";
    WriteFile(csv, PhoneCsv(mark));
    mlauncher::report::Inputs in;
    in.launcher_version = "unit";
    in.logs_dir = dir;
    in.game_logs = {log};
    in.frames_csv = csv;
    const std::string worst = WorstMoments(mlauncher::report::Build(in));
    const bool named = worst.find("48531 ms") != std::string::npos, real = worst.find("frame 2500 at") != std::string::npos;
    if (mark)
      Check(!named && real, "share_report.marked_48s_not_a_moment", named ? "the marked 48531 ms row is named a worst moment" : real ? "the 60 ms frame 2500 is named, the marked row is not" : "frame 2500 is missing:\n" + worst);
    else
      Check(named && real, "share_report.twin_unmarked_48s_is_a_moment", named ? "planted twin: the unmarked row is named (the test can see it)" : "planted twin NOT named:\n" + worst);
  }

  // 2. The 5 s window line's "N frames left out": the run's average counts the game's frames only.
  {
    mlauncher::report::GameLog g;
    mlauncher::report::ReadGameLog(log, g);
    Check(g.windows.size() == 2 && g.windows[0].left_out == 0 && g.windows[1].left_out == 1095, "share_report.window_left_out_parsed",
          g.windows.size() == 2 ? "left out " + std::to_string(g.windows[0].left_out) + " / " + std::to_string(g.windows[1].left_out) : "windows " + std::to_string(g.windows.size()));
  }

  // 3. The PC launcher's benchmark reader.
  for (int mark : {1, 0}) {
    std::vector<launcher::bench::Row> rows;
    std::string error;
    const bool ok = launcher::bench::ParseFramesCsv(PhoneCsv(mark), rows, error);
    bool has = false;
    for (const auto& r : rows) has = has || r.frame == 1500;
    if (mark) Check(ok && !has && rows.size() == 2998, "bench_button.marked_row_skipped", "rows " + std::to_string(rows.size()) + (has ? ", frame 1500 kept" : ""));
    else Check(ok && has && rows.size() == 2999, "bench_button.twin_unmarked_row_kept", "rows " + std::to_string(rows.size()));
  }

  // 4. The phone launcher's "ran at N fps" (ladder.h MeanFps, positional before: the header now names the column).
  for (int mark : {1, 0}) {
    const fs::path csv = dir / "frames_ladder.csv";
    WriteFile(csv, LadderCsv(mark));
    const double fps = mlauncher::ladder::MeanFps(csv);
    char d[64];
    std::snprintf(d, sizeof d, "%.3f fps", fps);
    if (mark) Check(std::fabs(fps - 50.0) < 1e-6, "ladder.mean_fps_skips_marked_row", d);
    else Check(fps > 0 && fps < 49.0, "ladder.twin_unmarked_row_counted", d);
  }

  fs::remove_all(dir, ec);
  std::printf("%s: %d failed\n", g_fail ? "FAIL" : "PASS", g_fail);
  return g_fail ? 1 : 0;
}
