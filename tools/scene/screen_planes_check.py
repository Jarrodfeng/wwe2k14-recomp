#!/usr/bin/env python3
"""S103 lane M check: builds tools\\scene\\screen_planes_unit.cpp (the stage screens' live PlaneSource: the flush copy of the display frame, the titan channel -> display set chain, the frame store,
the latch rows, the shared YUV feed, the mode gate: 0 game runs, no game, no SDK), runs it, then its planted twins (each must exit 1 and fail its NAMED check), then the wiring lints.
  py -I tools\\scene\\screen_planes_check.py [--root DIR]
Exit 0 = pass, 1 = fail."""
import argparse
import os
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {
    'swap_channels': 'bind.key_to_movie',            # a screen bound to the WRONG MOVIE SLOT (the reversed / wrong-surface class)
    'wrong_buffer': 'copy.display_buffer', 'ignore_pitch': 'copy.pitch', 'swap_chroma': 'copy.chroma_order',
    'lazy_copy': 'copy.stable', 'size_ignored': 'bind.expected_size', 'stamp_always': 'screens.complete_gate', 'gate_800': 'screens.complete_gate', 'stage_ignored': 'copy.needs_stage', 'banner_to_ch5': 'bind.default_table', 'panels_ch2': 'bind.panels_channel1', 'ignore_state': 'bind.not_ready_not_copied', 'unbound_falls_back': 'bind.unbound_none', 'ignore_serial': 'serial.exact', 'idle_off': 'screens.idle_gate', 'idle_window0': 'screens.idle_gate', 'idle_ignores_channels': 'screens.idle_gate', 'idle_keeps_texture': 'screens.idle_drops_texture', 'gap_reset': 'screens.idle_frame_jump',   # S110 MINITRON (the old debounce that restarted on a guest-frame jump > 2)
      # S103 E7
    'sheet_512': 'default.accepts_shim_sheet',   # S110 TRONSHEET: the shim's pre-fix sheet texture (width >= 512) is refused by the store
    'stale_screen_pic': 'screens.pic_refresh',   # S103 SCN: the 805 picture never refreshes (run 38)
    'show_unread': 'show.gate_follows_bits', 'art_erased': 'show.loader_keeps_art', 'idle_black': 'show.idle_draw',   # S103 SCF (SCM.md): the game's show bits; the planted twins = the pre-SCF rules
    'arena_ignored': 'bind.arena_table',   # S111 TRONKEY: the latch never hands the binding the arena (a created arena keeps the shipped key -> channel table)
    'tron_by_key': 'screens.tron_by_channel',   # S111 TRONLIVE: "a tron plays" from the shipped keys 804 / 807 instead of the tron's channel
    'look_by_remap': 'screens.look_phase',   # S112 STAGEBLACK: the screens' look from the light remap (set 500 left by the entrance) instead of the match phase word
    'titan_unread': 'screens.paused_movie_holds',   # S112 FREEZETRON: the latch never reads the game's titan state (the walls take the grab on the freeze frame)
    'titan_ignored': 'screens.released_movie_grab',   # S112 FREEZETRON: every bound channel counts as shown whatever its titan state (a released movie keeps its row)
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default='.')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    out = os.path.join(root, 'out', 's103', 'm')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'screen_planes_unit.exe')
    srcs = [os.path.join(root, 'tools', 'scene', 'screen_planes_unit.cpp'), os.path.join(root, 'src', 'renderer_scene', 'record_io.cpp'), os.path.join(root, 'src', 'renderer_scene', 'live_scene.cpp')]
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers', '-g', '-O1', '-D_CRT_SECURE_NO_WARNINGS']
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'compile'))
    import unit_cache   # S115 FASTTESTS-A: compiled only when a source, a header it reads, the flags or clang changed
    b = unit_cache.build(exe, srcs, flags, clang=CLANG, link_flags=['-fuse-ld=lld'])
    if not b.ok:
        print('FAIL: did not compile\n' + b.log)
        return 1
    if b.log:
        print(b.log)
    r = subprocess.run([exe], capture_output=True, text=True, cwd=out)
    print(r.stdout.strip())
    if r.returncode:
        print('FAIL: the unit test failed')
        return 1
    bad = 0
    for plant, name in PLANTS.items():
        p = subprocess.run([exe, '--plant', plant], capture_output=True, text=True, cwd=out)
        failed = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL')]
        ok = p.returncode != 0 and any(name in ln for ln in failed)
        print('twin %-20s %s (%s)' % (plant, 'caught' if ok else 'NOT CAUGHT', name))
        bad += 0 if ok else 1

    def text(rel):
        import sys
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'compile'))   # S115 SPLIT-4: a header's text = header + hooks part
        from module_text import module_text
        return module_text(root, rel)
    need = [
        ('src/wwe2k14_app.h', 'scene_screens_glue::Register()', 'OnPostSetup installs the screens glue'),
        ('src/d3d_textures.h', 'scene_screens::OnDisplayFlush(base, set)', 'the existing sub_827FB540 hook hands the display set over'),
        ('src/scene_live/screen_planes_glue.h', 'SetScreenFeed(&Feed())', 'the render side gets the YUV feed'),
        ('src/scene_live/screen_planes_glue.h', 'SetScreens(&scr::ScreensFnImpl)', 'the stage-fx contributor gets the rows provider'),
        ('src/scene_live/screen_planes_glue.h', 'scr::g_arena = +[]() -> int { return int(rdr_scene::live::stagefx::StageFx().StageArena()); };', 'S111 TRONKEY: the glue hands the rows provider the stage arena id (without it ForArena never runs and a created arena keeps the shipped key -> channel table; the unit sets its own g_arena)'),
        ('src/scene_live/screen_planes_hook.h', 'if (auto f = g_on_flush.load(std::memory_order_relaxed)) f(base, display_set);', 'the flush entry hands the display set to the glue (S115 STREAMLEFT: no mode-0 return, the mode is Ours always)'),
        ('src/renderer_scene/live_assets.cpp', 'stage_media::Cfg().all_keys = true', 'the live arena load takes every screen key 800-809 (the game exe never sets wrestler: it used to load only the match set)'),
        ('src/renderer_scene/rf_screens.cpp', 'stage_look::ScreensEntrance(ctx.t)', 'S112 STAGEBLACK: the applier picks the screen set on the match phase word (not the light remap the entrance leaves on set 500)'),
        ('src/renderer_scene/rf_c_core.cpp', 'Part::ScreensEntrance', 'the arena model has a screens family per look'),
        ('src/renderer_scene/rf_screens.cpp', 'SetIdleScreens(', 'S103 SCF (replaces E7 DropIdleScreens, which rebuilt the arena set when a movie came and went): an idle screen binds the live frame grab per frame, no rebuild'),
        ('src/renderer_scene/rf_c_core.cpp', 'ApplyShowMasks(ctx, *as)', 'S103 SCF: the game show bits (screen keys + art slots 301-304) are a per-frame model mask'),
        ('src/scene_live/stage_fx_contrib.h', 'ShowToRows(f->show', 'S103 SCF: the stage-fx writer publishes the show bits as kFxShow rows'),
        ('src/renderer_scene/rf_screens.cpp', 'kFxfScreenIdle', 'S103 E7: the applier skips an idle row'),
        ('src/scene_live/screen_planes_glue.h', 'SetScreenIdle(', 'S103 E7: the glue gives the stage-fx contributor the no-movie signal'),
        ('src/scene_live/stage_fx_contrib.h', 'stage_look::ScreensEntrance(t)', 'the screens gate uses the same look signal as the applier (S112 STAGEBLACK review)'),
        ('src/renderer_scene/rf_c_core.cpp', 'ScreenCull(use, p == Part::ScreensEntrance, stage_look::ScreensEntrance(ctx.t))', 'S112 STAGEBLACK: the 805 model cull takes the same screens look as the applier'),
        ('src/renderer_scene/rf_c_core.cpp', 'LegacyShow(stage_look::ScreensEntrance(ctx.t)', 'S112 STAGEBLACK review: the unread-bits fallback show set takes the same screens look as the applier'),
        ('src/renderer_scene/live_assets.cpp', 'all_keys = saved_all_keys', 'N2: the sticky all_keys flag is restored after the live arena load'),
        ('src/renderer_scene/live_scene_draw.cpp', 'InvalidateLiveScreen(', 'S103 SCX (was N3): the slot-800 live screen is dropped only on a scene change (stageless record) or another arena; a drawn-frame gap keeps it'),
        ('src/renderer_scene/rf_screens.cpp', 'holes += 1', "N1: a look whose screen set is missing while the other look's exists is a hole, never open"),
        ('src/scene_live/stage_fx_contrib.h', 's800_required_tron', 'N4: the census counts 800 required because a tron is live'),
        ('src/renderer_scene/rf_screens.cpp', 'IdleNow(', 'S110 MINITRON: a shown screen with no sized row is idle at once (the grab in a match), no frame debounce'),
        ('src/scene_live/screen_planes_glue.h', 'titan_read = &ReadBase', "S112 FREEZETRON: the latch rows read the game's titan state (sub_8276A928's test), not the flush age"),
    ]
    for rel, needle, what in need:
        if needle not in text(rel):
            print('FAIL: lint: %s (%s: %s missing)' % (what, rel, needle))
            bad += 1
    # this lane adds no hook of its own: the flush hook exists (d3d_textures.h); a function takes one hook (S101)
    for rel in ('src/scene_live/screen_planes_core.h', 'src/scene_live/screen_planes_contrib.h', 'src/scene_live/screen_planes_glue.h', 'src/scene_live/screen_planes_hook.h'):
        if 'REX_HOOK' in text(rel):
            print('FAIL: lint: %s adds a hook' % rel)
            bad += 1
    # the render thread never reads guest memory: the contrib / source file has no guest reader
    if 'ReadBase' in text('src/scene_live/screen_planes_contrib.h') or 'SafeCopy' in text('src/scene_live/screen_planes_contrib.h'):
        print('FAIL: lint: screen_planes_contrib.h reads guest memory (render-side code must use the store only)')
        bad += 1
    j = subprocess.run([sys.executable, '-I', os.path.join(root, 'tools', 'scene', 'screen_bind_join.py'), '--selftest'], capture_output=True, text=True)
    if j.returncode:
        print('FAIL: screen_bind_join selftest ' + j.stdout)
        bad += 1
    print('RESULT', 'OK' if bad == 0 else 'FAIL')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
