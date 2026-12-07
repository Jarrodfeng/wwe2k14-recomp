"""S115 SLOTPC: build and run save_slots_pc_test.cpp (the PC launcher's save slots: src/launcher/save_slots_pc.h on save_slots_core.h) on a
scratch root under the system temp folder. The real header must pass; every planted copy of it (one rule changed each) must FAIL, else the
test cannot see the fault it exists for. It also checks that the launcher's starts take their save flags from SaveForStart (launcher_core.h
GameFlags / DlcFlags, app/game_start.inc HelperPathFlags) and that no start passes the Save folder setting itself as --user_data_root.
0 game runs, no window, never Documents\\wwe2k14 or the launcher's settings file. Exit 0 = all as required.
    py -I tools\\launcher\\s115_tests\\run_save_slots_pc.py [--root DIR]
"""
import argparse, os, shutil, subprocess, sys, tempfile

ap = argparse.ArgumentParser()
ap.add_argument('--root', default=os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..')))
root = ap.parse_args().root
src = os.path.join(root, 'tools', 'launcher', 's115_tests', 'save_slots_pc_test.cpp')
hdr_path = os.path.join(root, 'src', 'launcher', 'save_slots_pc.h')
core_path = os.path.join(root, 'src', 'launcher', 'save_slots_core.h')
for f in (src, hdr_path, core_path):
    if not os.path.isfile(f):
        print('run_save_slots_pc: FAIL: missing', f)
        sys.exit(1)


def read(rel):
    return open(os.path.join(root, rel), encoding='utf-8').read().replace('\r\n', '\n')


def body(text, head, end):
    at = text.find(head)
    if at < 0:
        return ''
    rest = text[at:]
    return rest[:rest.find(end)]


# 1. The starts use SaveForStart (through launcher_core.h SaveOf): the old form, the Save folder setting as --user_data_root, is gone.
core = read(os.path.join('src', 'launcher', 'launcher_core.h'))
starts = read(os.path.join('src', 'launcher', 'app', 'game_start.inc'))
old_form = '"--user_data_root=" + Quote(s.user_data_dir)'
problems = []
if old_form in core or old_form in starts:
    problems.append('a start still passes the Save folder setting itself as --user_data_root (' + old_form + ')')
if 'saveslots::pc::SaveForStart(' not in core:
    problems.append('launcher_core.h SaveOf does not call saveslots::pc::SaveForStart')
if 'SaveOf(s).flags' not in body(core, 'inline std::string GameFlags(', '\n}\n'):
    problems.append('GameFlags does not send SaveOf(s).flags')
if 'SaveOf(s).logo_slots' not in body(core, 'inline std::vector<std::string> DlcFlags(', '\n}\n'):
    problems.append('DlcFlags does not send the slot\'s logo slot count (SaveOf(s).logo_slots)')
if 'SaveOf(s).flags' not in body(starts, 'std::string HelperPathFlags()', '\n  }\n'):
    problems.append('HelperPathFlags does not send SaveOf(s).flags')
# S115 SLOTPC review: the App's hooks around the slots (text checks: the App is Windows / ImGui code no unit builds).
saves = read(os.path.join('src', 'launcher', 'app', 'saves.inc'))
frame = read(os.path.join('src', 'launcher', 'app', 'automation_frame.inc'))
trons = read(os.path.join('src', 'launcher', 'app', 'trons_media.inc'))
logos = read(os.path.join('src', 'launcher', 'app', 'logos.inc'))
mig = body(saves, 'void MigrateSlots() {', '\n  }\n')
if 'if (!save_settings) return;' not in mig:
    problems.append('MigrateSlots moves a save on a test run (--no-save / --user-data): the guard `if (!save_settings) return;` is missing')
if 'MigrateRefusal(' not in mig or mig.find('MigrateRefusal(') > mig.find('MigrateIfNeeded('):
    problems.append('MigrateSlots does not ask saveslots::pc::MigrateRefusal (the mods folder, a folder with no game save) before MigrateIfNeeded')
if 'saves_.Busy()' not in mig:
    problems.append('MigrateSlots runs while an export / import / duplicate writes the same root')
reload = body(frame, 'void Reload() {', '\n  }\n')
if not (0 <= reload.find('paths_ = FindPaths(s);') < reload.find('MigrateSlots();') < reload.find('SetSaveSlot(paths_, SaveRoot(s));')):
    problems.append('Reload: FindPaths (the mods folder MigrateRefusal reads), then MigrateSlots, then SetSaveSlot (the slot the move made) is not the order')
if 'saves_.Busy()' not in body(saves, 'bool SlotsAllowStart(', '\n  }\n'):
    problems.append('SlotsAllowStart starts a game on the slots while an export / import / duplicate runs (one worker per root)')
# S115 SAVEMOVEFAIL: a failed move that was put back whole never locks the player out; only a half-moved save (MoveUnfinished) refuses
allow = body(saves, 'bool SlotsAllowStart(', '\n  }\n')
if '!slots_error_.empty() && slots_half_moved_' not in allow or 'if (!slots_error_.empty()) {' in allow:
    problems.append('SlotsAllowStart refuses a start after a failed move that was put back whole (only a half-moved save may refuse)')
if 'MigrateIfNeeded(root, &move_ec)' not in mig or 'MoveUnfinished(root)' not in mig:
    problems.append('MigrateSlots does not take the refused rename (move_ec) and the half-moved state (MoveUnfinished) from the core')
if '!slots_error_.empty() && slots_half_moved_' not in body(trons, 'void BuildPreviews() {', '\n  }\n'):
    problems.append('Build previews refuses after a failed move that was put back whole')
row = body(saves, 'void RootSaveRow(', '\n  }\n')
if 'slots_half_moved_' not in row or 'saves_.root_save' not in row or 'ExportRoot(' not in row:
    problems.append('the SAVES page\'s EXPORT of the Save folder\'s save (RootSaveRow) is not gated on a whole save there (never a half-moved one)')
if '!save_settings' not in body(saves, 'void SlotPlayed(', '\n  }\n'):
    problems.append('SlotPlayed writes "last played" on a test run (--no-save)')
if 'saves_.Busy()' not in body(trons, 'void BuildPreviews() {', '\n  }\n'):
    problems.append('Build previews starts the game on the slot while an export / import / duplicate runs')
if 'saves_.Busy()' not in body(logos, 'void StartLogoImport() {', '\n  }\n'):
    problems.append('the logo import writes the active slot while an export / import / duplicate runs')
bench = read(os.path.join('src', 'launcher', 'app', 'perf_bench_check.inc'))
if 'SharedRoot(paths_.save_root) / "cache"' not in body(bench, 'void StartBench() {', '\n  }\n'):
    problems.append('the benchmark\'s save copy (the active slot) leaves out the shared cache\\ (its game gets no shared root: a cold shader cache)')
if 's.harness' not in body(core, 'inline saveslots::pc::StartSave SaveOf(', '\n}\n'):
    problems.append('SaveOf gives a harness start (run_list.ps1: its own frozen save) the slot as a second --user_data_root')
for p in problems:
    print('run_save_slots_pc: FAIL:', p)
if problems:
    sys.exit(1)
print('the starts take their save flags from SaveForStart (GameFlags, DlcFlags, HelperPathFlags); the App hooks guard the slots')

# 2. The unit, real and planted.
clang = next((c for c in (r'C:\Program Files\LLVM\bin\clang++.exe', 'clang++') if c == 'clang++' or os.path.isfile(c)), 'clang++')
json_inc = None
common = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
# the tree itself, the main checkout of a worktree (git's common dir), the main checkout by its usual place (a copy of the tree)
for base in (root, os.path.dirname(common) if common else '', os.environ.get('WWE2K14_MAIN', r'C:\Users\Jarrod\wwe2k14-recomp')):
    cand = os.path.join(base, 'thirdparty', 'rexglue-sdk-src', 'thirdparty', 'inja', 'third_party', 'include')
    if base and os.path.isdir(cand):
        json_inc = cand
        break
if not json_inc:
    print('run_save_slots_pc: FAIL: nlohmann/json not found (thirdparty\\rexglue-sdk-src\\thirdparty\\inja\\third_party\\include)')
    sys.exit(1)
tmp = tempfile.mkdtemp(prefix='save_slots_pc_')


def build_run(tag, header_text):
    args = [clang, '-std=c++20', '-O1', '-D_CRT_SECURE_NO_WARNINGS', '-D_SILENCE_CXX20_U8PATH_DEPRECATION_WARNING']
    if header_text is not None:
        # an include folder ahead of src whose launcher\save_slots_pc.h is the planted copy; it includes the REAL core by its full path,
        # so the core's own relative includes ("../tron_zip.h") still resolve beside it
        inc = os.path.join(tmp, 'inc_' + tag)
        os.makedirs(os.path.join(inc, 'launcher'))
        text = header_text.replace('#include "save_slots_core.h"', '#include "' + core_path.replace('\\', '/') + '"')
        open(os.path.join(inc, 'launcher', 'save_slots_pc.h'), 'w', encoding='utf-8').write(text)
        args += ['-I', inc]
    exe = os.path.join(tmp, tag + '.exe')
    b = subprocess.run(args + ['-I', os.path.join(root, 'src'), '-I', json_inc, src, '-o', exe], capture_output=True, text=True)
    if b.returncode:
        print('run_save_slots_pc: FAIL: compile', tag, b.stderr[-1500:])
        sys.exit(1)
    r = subprocess.run([exe, os.path.join(tmp, 'work_' + tag)], capture_output=True, text=True)
    return r.returncode, r.stdout


rc, out = build_run('real', None)
print(out.strip().splitlines()[-1] if out.strip() else '(no output)')
if rc != 0:
    print(out)
    print('run_save_slots_pc: FAIL: the real header fails its own test')
    sys.exit(1)

hdr = open(hdr_path, encoding='utf-8').read().replace('\r\n', '\n')
PLANTS = {
    # the brief's twin: PLAY still passing the old root (the slot never looked at: the Save folder itself as --user_data_root)
    'PLAY passes the old save folder': ('  r.slot = Active(root);\n', '  r.slot = 0;\n'),
    'the logo slot count from the old setting': ('    r.logo_slots = LogoSlotsOf(root, r.slot);\n', '    r.logo_slots = legacy_logo_slots;\n'),
    'no shared root (one flag only)': ('      r.flags.push_back(a.substr(0, eq + 1) + quote(a.substr(eq + 1)));\n',
                                       '      if (r.flags.empty()) r.flags.push_back(a.substr(0, eq + 1) + quote(a.substr(eq + 1)));\n'),
    'DELETE without the second click': ('    if (confirm_delete != i) {\n', '    if (false) {\n'),
    'IMPORT replaces without asking': ('    if (replace && confirm_import != import_to) {\n', '    if (false) {\n'),
    'no slot left after the last DELETE': ('    if (Active(root) == 0) {\n', '    if (false) {\n'),
    'the mods folder moved with the save': ('    if (inside && (rel.empty() || IsSaveItem(rel) || rel == detail::Lower(kTitleId)))\n', '    if (false)\n'),
    'a folder with no game save migrated': ('    game = game || of_game;\n', '    game = true;\n'),
    # S115 SAVEMOVEFAIL review: EXPORT of the Save folder's save carrying the player's mods (the Mods folder is the Save folder)
    'the root export takes the mods folder': ('    if (const std::string e = MigrateRefusal(root, mods); !e.empty()) return Done(e, "");\n', ''),
}
n = 0
for name, (old, new) in PLANTS.items():
    if hdr.count(old) != 1:
        print(f'run_save_slots_pc: FAIL: planted edit "{name}" does not apply (the header changed shape)')
        sys.exit(1)
    rc2, out2 = build_run('plant_' + str(n), hdr.replace(old, new))
    n += 1
    last = out2.strip().splitlines()[-1] if out2.strip() else '(no output)'
    print(f'planted "{name}": {last}')
    if rc2 == 0:
        print(f'run_save_slots_pc: FAIL: the planted fault "{name}" was NOT caught')
        sys.exit(1)
shutil.rmtree(tmp, ignore_errors=True)
print(f'run_save_slots_pc: PASS (the real header passes; {n} planted faults each caught)')
sys.exit(0)
