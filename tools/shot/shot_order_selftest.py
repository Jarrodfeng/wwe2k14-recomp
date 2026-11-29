# S111 SHOTORDER: builds + runs shot_order_unit.cpp (the shipped src/shot_order_core.h), each planted twin must FAIL, then checks the game files are wired to the core.
import shutil, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[2]
exe = root / 'out' / 'tools' / 'shot_order_unit.exe'
exe.parent.mkdir(parents=True, exist_ok=True)
cxx = shutil.which('clang++') or r'C:\Program Files\LLVM\bin\clang++.exe'
if not Path(cxx).exists():
    print('FAIL: no clang++ found'); sys.exit(2)
r = subprocess.run([cxx, '-std=c++20', '-O1', '-Wall', '-Wextra', str(root / 'tools/shot/shot_order_unit.cpp'), '-o', str(exe)], capture_output=True, text=True)
if r.returncode:
    print(r.stdout + r.stderr); sys.exit(2)
r = subprocess.run([str(exe)], capture_output=True, text=True)
print(r.stdout.strip())
if r.returncode:
    sys.exit(3)
for plant, what in ((1, 'the old order: the request names no tick'), (2, 'wait_frames after a shot counts from its own frame'),
                    (3, 'a hold on the host answer (variable frame cost)'), (4, 'the host ignores the tick a request names'),
                    (5, 'before a draw an unkeyed request ahead holds a keyed one to a later tick'), (6, 'no serve from F before a draw (a copy in flight at the tick)'),
                    (7, 'a drain labelled with the tick asked for, not the tick shown'), (8, 'the first form: a step names the last tick posted')):
    r = subprocess.run([str(exe), str(plant)], capture_output=True, text=True)
    if r.returncode != 1:
        print('FAIL: plant %d (%s) did not fail the unit: exit %d\n%s' % (plant, what, r.returncode, r.stdout)); sys.exit(4)
    print('plant %d (%s) fails as it must: %s' % (plant, what, r.stdout.strip().splitlines()[0]))

def text(p):
    return (root / p).read_text(encoding='utf-8', errors='replace')
inp, host, hcpp, ft, sf, hs, bm = (text('src/input_script.h'), text('src/renderer_host/scene_host.h'), text('src/renderer_host/scene_host.cpp'),
                                   text('src/renderer_game/frame_tick.h'), text('src/shown_frame.h'), text('src/renderer_host/host_start.cpp'), text('src/bookmark.h'))
rows = [
    ('input_script.h includes the core', '#include "shot_order_core.h"' in inp),
    ('SaveScreenshot arms with WantNow', 'const uint64_t want = early_taken ? 0 : shot_order::WantNow();' in inp and 'wwe2k14::ArmShownFrame(want)' in inp),
    ('OnFrame names its frame for the steps below it', 'const shot_order::StepFrameScope step_frame(frame);' in inp),
    ('the record names the same tick (shot / record / bookmark)', 'g_record_save_owner(path, why, shot_order::WantNow())' in inp and 'g_record_save_owner(rsc, why, shot_order::WantNow())' in bm
     and 'host->RequestRecordSave(path, why, want)' in hs and 'if (it->want > j)' in hcpp and 'uint64_t want)> g_record_save_owner' in sf),
    ('SaveScreenshot says a picture of another tick than asked (review)', 'the step asked for guest frame' in inp and 'shot_order::Mismatch(want, shown_frame)' in inp),
    ('a drain answer is labelled with the tick that presented (review)', 'PublishShot(covers, ok, std::move(pixels), w, h, shown_frame_)' in hcpp and 'shown_frame_ = j;' in hcpp),
    ('the worker takes the armed ticket', 'CaptureShownFrameArmed(image, ticket)' in inp),
    ('a shot step ends its frame (Ended + return)', 'shot_order::Ended(after_shot_, index_, frame_)' in inp and inp.count('ends_frame = true') == 2),
    ('the step start asks StartFrame', 'shot_order::StartFrame(after_shot_, index_,' in inp),
    ('frame_tick posts g_last_posted_tick before the post', 'shot_order::g_last_posted_tick.store(guest_frame' in ft),
    ('the owner glue arms / takes', 'g_shown_frame_arm = ' in hs and 'g_shown_frame_take = ' in hs and 'host->ArmShot(want)' in hs and 'host->TakeShot(ticket' in hs),
    ('shown_frame.h has arm / take', 'g_shown_frame_arm' in sf and 'CaptureShownFrameArmed' in sf),
    ('the host serves by ShotWants (QueueShot, drain, rule before a draw)', hcpp.count('shot_wants_.Covers(') == 2 and 'ServeShotSync(m.guest_frame - 1, false)' in hcpp and 'ServeShotSync(last_handled_frame_, true)' in hcpp
     and 'shot_wants_.BeforeDraw(' in hcpp),
    ('the host keeps a ticket\'s answer until taken', 'shot_answers_' in host and 'shot_outstanding_' in host and 'bool TakeShot(' in host),
]
bad = 0
for name, ok in rows:
    if not ok:
        print('FAIL: wiring: ' + name); bad += 1
if bad:
    sys.exit(5)
print('shot_order selftest: PASS')
