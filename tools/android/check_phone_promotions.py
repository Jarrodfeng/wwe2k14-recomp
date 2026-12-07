"""S101 lane 127: text check that the phone (Android) build carries the renderer the PC build runs.

  py -I tools\\android\\check_phone_promotions.py [--root DIR] [--plant NAME]

Reads source text only (0 game runs, no device, no build). S115 STREAMSRC: there is one game build (no command stream, STREAMDEL) and the promotions are not
per-class switches any more (every class is ours, drawn by the scene host), so the per-switch table this check held (wwe2k14_rdr_*_ours: none is defined now)
and the stream reader's reads it checked are gone. What it checks for the one build:
  1. CMakeLists.txt's ANDROID branch builds the same list as the PC (add_library(wwe2k14 SHARED $<TARGET_OBJECTS:wwe2k14_main> ${WWE2K14_SOURCES})) and no
     list(REMOVE_ITEM ... WWE2K14_SOURCES) drops a source from it;
  2. the phone's renderer sources, the scene host and the scene feed (the record writer's sources), are in WWE2K14_SOURCES (or the main group's
     WWE2K14_MAIN_SOURCES, S115 SPLIT), exist, and carry no `!defined(__ANDROID__)` / `#ifndef __ANDROID__` guard (a PC-only compile-out);
  3. wwe2k14_app.h sets the game folder for the classes unconditionally (S101 Check H2: the phone's root is /proc/self/fd/N of the ISO; the same code path);
  4. the dev way to switch things on: src\\android_dev_flags.h exists, accepts the wwe2k14_rdr_ / wwe2k14_scene_ families, is +dev only, and wwe2k14_app.h calls it.
--plant NAME proves the check can fail: it applies one planted fault in memory and exits 0 only if the check then FAILS.
  drop-source        removes src/renderer_scene/live_scene.cpp (the scene feed) from the parsed source list
  drop-host          removes src/renderer_host/scene_host.cpp from the parsed source list
  drop-root          removes the unconditional game-folder line from the parsed wwe2k14_app.h
  extra-remove       adds a list(REMOVE_ITEM WWE2K14_SOURCES ...) to the parsed CMakeLists
  drop-devflags      pretends android_dev_flags.h does not accept the rdr family
  drop-main-objects  removes $<TARGET_OBJECTS:wwe2k14_main> (S115 SPLIT: main.cpp and the hook parts) from the parsed ANDROID shared library line
Exit 0 = pass (or, with --plant, the planted fault was caught); 1 = problems (printed).
"""
import argparse, os, re, sys
from pathlib import Path

HOST = 'src/renderer_host/scene_host.cpp'
# the phone's renderer: the scene host (it presents) and the scene feed (the record writer's sources)
PHONE_SOURCES = [HOST, 'src/renderer_scene/live_scene.cpp', 'src/renderer_scene/record_io.cpp', 'src/renderer_scene/live_sinks.cpp']
ROOT_LINE = 'wwe2k14::rdr_reader::g_crowd_game_root = game_data_root().string();'
ROOT_NOTE = '// Every class is ours: the game folder is always set'


sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'split'))
from read_unit import read_path  # a split file is read with its parts expanded (tools/split/read_unit.py)


def read(root, rel):
    p = root / rel
    if not p.is_file():
        raise SystemExit(f'FAIL cannot read {rel} (under {root})')
    return read_path(p)


def cmake_sources(text):
    """The game target's sources: set(WWE2K14_SOURCES ...) and (S115 SPLIT) the main group set(WWE2K14_MAIN_SOURCES ...), main.cpp and the hook parts."""
    m = re.search(r'set\(WWE2K14_SOURCES(.*?)\n\)', text, re.S)
    if not m:
        raise SystemExit('FAIL CMakeLists.txt: no set(WWE2K14_SOURCES ... ) block')
    g = re.search(r'set\(WWE2K14_MAIN_SOURCES(.*?)\n\)', text, re.S)
    body = (g.group(1) if g else '') + '\n' + m.group(1)
    return [l.split('#')[0].strip() for l in body.splitlines() if l.split('#')[0].strip()]


def run(root, plant=''):
    problems = []
    cm = read(root, 'CMakeLists.txt')
    sources = cmake_sources(cm)
    if plant == 'drop-source':
        sources = [s for s in sources if s != 'src/renderer_scene/live_scene.cpp']
    if plant == 'drop-host':
        sources = [s for s in sources if s != HOST]
    if plant == 'drop-main-objects':
        cm = cm.replace('$<TARGET_OBJECTS:wwe2k14_main> ', '')
    # 1. the ANDROID branch builds the same list, nothing removed
    if not re.search(r'if\(ANDROID\).*?add_library\(wwe2k14 SHARED \$<TARGET_OBJECTS:wwe2k14_main> \$\{WWE2K14_SOURCES\}\)', cm, re.S):
        problems.append('CMakeLists.txt: the ANDROID branch does not build $<TARGET_OBJECTS:wwe2k14_main> ${WWE2K14_SOURCES} as the shared library')
    if plant == 'extra-remove':
        cm += '\nif(ANDROID)\n  list(REMOVE_ITEM WWE2K14_SOURCES src/renderer_scene/arena_ours.cpp)\nendif()\n'
    if re.search(r'list\(\s*REMOVE_ITEM\s+WWE2K14_(?:MAIN_)?SOURCES', cm):   # S115 STREAMDEL: one build, so no source list is ever cut
        problems.append('CMakeLists.txt: a list(REMOVE_ITEM WWE2K14_SOURCES ...) drops sources from the one game build (the phone would miss them)')
    # 2. the phone's renderer sources
    for s in PHONE_SOURCES:
        if s not in sources:
            problems.append(f'{s} is not in CMakeLists.txt WWE2K14_SOURCES (the phone library would not carry it{"; the phone would present nothing" if s == HOST else ""})')
        t = read(root, s)
        if re.search(r'#\s*if\s+!\s*defined\(\s*__ANDROID__\s*\)|#\s*ifndef\s+__ANDROID__', t):
            problems.append(f'{s} compiles something out on Android')
    # 3. the game folder is set for every class, unconditionally
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'compile'))
    from module_text import module_text   # S115 S3: the App's text = the header + its units
    app = module_text(str(root), 'src/wwe2k14_app.h')
    if plant == 'drop-root':
        app = app.replace(ROOT_NOTE + '\n', ROOT_NOTE + '\n// (planted: removed)\n').replace(ROOT_NOTE + '\r\n', ROOT_NOTE + '\r\n// (planted: removed)\r\n')
    m = re.search(re.escape(ROOT_NOTE) + r'\r?\n[ \t]*' + re.escape(ROOT_LINE), app)
    if not m:
        problems.append("wwe2k14_app.h: the game folder is not set unconditionally (the line under '%s'): a class would not find the player's files" % ROOT_NOTE[3:])
    # 4. the dev way to switch them on
    dev = read(root, 'src/android_dev_flags.h')
    fam = 'wwe2k14_rdr_' in dev and 'wwe2k14_scene_' in dev and plant != 'drop-devflags'
    if not fam:
        problems.append('android_dev_flags.h does not accept the wwe2k14_rdr_ / wwe2k14_scene_ families')
    if 'android_dev_flags::Apply()' not in app:
        problems.append('wwe2k14_app.h never calls android_dev_flags::Apply()')
    if 'IsDevBuild' not in dev:
        problems.append('android_dev_flags.h is not limited to +dev builds (a release APK would read the file)')
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument('--plant', default='')
    a = ap.parse_args()
    root = Path(a.root).resolve()
    problems = run(root, a.plant)
    if a.plant:
        if problems:
            print(f'planted fault "{a.plant}" caught ({len(problems)} problem(s)): {problems[0]}')
            return 0
        print(f'FAIL planted fault "{a.plant}" was NOT caught: the check cannot fail')
        return 1
    if problems:
        for p in problems:
            print('PROBLEM', p)
        print(f'phone_promotions: {len(problems)} problem(s)')
        return 1
    print(f'phone_promotions: 0 problems; the phone build carries the scene host and the scene feed ({len(PHONE_SOURCES)} sources), the same list as the PC, the game folder and the dev flags')
    return 0


if __name__ == '__main__':
    sys.exit(main())
