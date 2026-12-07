#!/usr/bin/env python3
# entry: main (a driver: builds and runs tools/renderer/psave_unit.cpp, the save rule's unit, then the wiring lints on the real tree)
"""S115 PIPESAVE: the pipeline store's save timing (0 game runs, no GPU, no SDK).
  1. builds and runs tools\\renderer\\psave_unit.cpp (src\\renderer\\pipeline_save_rule.h: new pipelines saved when their builds settle, every 10 s while they never pause,
     coalesced to one save per 5 s; a list dirty with no new work keeps the 30 s cadence), then its four planted twins (each must exit 1 and name its check);
  2. the wiring lints on the real tree, each with a planted twin of its own text that must be caught:
     - StoreMaybeSave asks psave::Decide;
     - StoreSave reads the driver blob (vkGetPipelineCacheData) only inside the worker's job, never on the render thread before it;
     - Renderer::Create calls StoreBootSave after its last boot step, just before it returns;
     - CreateComputeProgram marks store_compute_built (the compute pipelines are new driver-cache work);
     - PrebuildOne, StoreNoteBuilt and PrepareDeclared mark their builds through StoreNoteWork;
     - (review) the worker's two vkGetPipelineCacheData calls sit inside ONE exclusive hold of pipeline_cache_mutex, and BuildPipeline / CreateComputeProgram
       create their pipelines under a shared hold of it (no build lands between the size and the copy; no driver is trusted to lock the cache itself);
     - (review) StoreInit removes the temp files a killed write left (pstore::RemoveStaleTemps) before it reads the store.
  py -I tools\\renderer\\psave_unit.py [--root DIR]      Exit 0 = pass, 1 = fail."""
import argparse
import os
import re
import subprocess
import sys

CLANG = r'C:\Program Files\LLVM\bin\clang++.exe'
PLANTS = {1: 'save.first_new_work_saved_within_seconds', 2: 'save.coalesced_min_gap', 3: 'save.long_build_saved_while_building',
          4: 'save.bookkeeping_keeps_the_slow_cadence'}


def read(root, rel):
    with open(os.path.join(root, rel), encoding='utf-8', errors='replace') as f:
        return f.read()


def strip_comments(s):
    s = re.sub(r'/\*.*?\*/', '', s, flags=re.S)
    return re.sub(r'//[^\n]*', '', s)


def body(src, head):
    m = re.search(re.escape(head) + r'.*?\n\}', src, flags=re.S)
    return m.group(0) if m else None


def lint_maybe(ps):
    b = body(ps, 'void Renderer::Impl::StoreMaybeSave(')
    return b is not None and 'psave::Decide(' in b


def lint_worker_read(ps):
    b = body(ps, 'void Renderer::Impl::StoreSave(')
    if b is None:
        return False
    j = b.find('auto job = [')
    first = b.find('vkGetPipelineCacheData(')
    return j != -1 and first > j


def lint_boot(sa):
    b = body(sa, 'std::unique_ptr<Renderer> Renderer::Create(')
    if b is None:
        return False
    s = b.find('StoreBootSave();')
    r = b.rfind('return renderer;')
    return -1 < s < r and 'renderer->' not in b[s + len('StoreBootSave();'):r]


def lint_compute(cb):
    b = body(cb, 'uint16_t Renderer::CreateComputeProgram(')
    return b is not None and 'store_compute_built.store(true' in b


def lint_work(ps):
    need_in = ('bool Renderer::Impl::PrebuildOne(', 'void Renderer::Impl::StoreNoteBuilt(', 'void Renderer::Impl::PrepareDeclared(')
    for head in need_in:
        b = body(ps, head)
        if b is None or 'StoreNoteWork();' not in b:
            return False
    return True


def held_around(b, kind, calls):
    """True when `b` declares a std::<kind><std::shared_mutex> on pipeline_cache_mutex and every call in `calls` comes after it, inside its scope."""
    if b is None:
        return False
    m = re.search(r'std::' + kind + r'<std::shared_mutex>\s+\w+\(\s*(?:\w+\.)?pipeline_cache_mutex\s*\)', b)
    if m is None:
        return False
    pos = m.end()
    for call in calls:
        at = b.find(call, pos)
        if at == -1:
            return False
        depth = 0
        for ch in b[m.end():at]:
            depth += 1 if ch == '{' else -1 if ch == '}' else 0
            if depth < 0:
                return False   # the hold's scope closed before this call
        if '.unlock()' in b[m.end():at]:
            return False       # the hold was let go before this call
        pos = at + len(call)
    return True


def lint_cache_lock(ps, pp, cb):
    save = body(ps, 'void Renderer::Impl::StoreSave(')
    job = save[save.find('auto job = ['):] if save is not None and 'auto job = [' in save else None
    return (held_around(job, 'unique_lock', ['vkGetPipelineCacheData(', 'vkGetPipelineCacheData('])
            and held_around(body(pp, 'VkPipeline Renderer::Impl::BuildPipeline('), 'shared_lock', ['vkCreateGraphicsPipelines('])
            and held_around(body(cb, 'uint16_t Renderer::CreateComputeProgram('), 'shared_lock', ['vkCreateComputePipelines(']))


def lint_sweep(ps):
    b = body(ps, 'void Renderer::Impl::StoreInit(')
    if b is None:
        return False
    s = b.find('pstore::RemoveStaleTemps(store_dir)')
    r = b.find('pstore::ReadFile(')
    return -1 < s < r


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')))
    a = ap.parse_args()
    root = a.root
    bad = []

    def need(ok, what):
        print(('ok   ' if ok else 'FAIL ') + what)
        if not ok:
            bad.append(what)

    outdir = os.path.join(root, 'out', 'psave_unit')
    os.makedirs(outdir, exist_ok=True)
    exe = os.path.join(outdir, 'psave_unit.exe')
    flags = ['-std=c++20', '-Wall', '-Wextra', '-Werror', '-D_CRT_SECURE_NO_WARNINGS']
    b = run([CLANG] + flags + ['-o', exe, os.path.join(root, 'tools', 'renderer', 'psave_unit.cpp')])
    if b.returncode != 0:
        print(b.stdout + b.stderr)
        print('FAIL: build psave_unit')
        return 1
    r = run([exe])
    print(r.stdout.rstrip())
    need(r.returncode == 0, 'psave_unit: every check passed')
    for n, check in PLANTS.items():
        p = run([exe, 'plant', str(n)])
        fails = [ln for ln in p.stdout.splitlines() if ln.startswith('FAIL ')]
        need(p.returncode == 1 and any(check in ln for ln in fails), 'plant %d caught by %s' % (n, check))

    ps = strip_comments(read(root, 'src/renderer/renderer_parts/pipeline_store.inc'))
    sa = strip_comments(read(root, 'src/renderer/renderer_parts/setup_api.inc'))
    cb = strip_comments(read(root, 'src/renderer/renderer_parts/compute_buffers.inc'))
    need(lint_maybe(ps), 'pipeline_store.inc: StoreMaybeSave asks psave::Decide (the save rule the unit checks)')
    need(not lint_maybe(ps.replace('psave::Decide(', 'psave::Nothing(')), 'wiring twin: a StoreMaybeSave with its own timer IS caught')
    need(lint_worker_read(ps), 'pipeline_store.inc: StoreSave reads the driver blob inside the worker job only (no vkGetPipelineCacheData on the render thread)')
    planted = ps.replace('void Renderer::Impl::StoreSave(bool final, const char* why) {', 'void Renderer::Impl::StoreSave(bool final, const char* why) {\n  vkGetPipelineCacheData(a, b, c, d);', 1)
    need(planted != ps and not lint_worker_read(planted), 'wiring twin: a blob read on the render thread IS caught')
    need(lint_boot(sa), 'setup_api.inc: Renderer::Create calls StoreBootSave after its last boot step, just before it returns')
    need(not lint_boot(sa.replace('StoreBootSave();', '')), 'wiring twin: a Create with no boot save IS caught')
    need(lint_compute(cb), 'compute_buffers.inc: CreateComputeProgram marks store_compute_built')
    need(not lint_compute(cb.replace('store_compute_built.store(true', 'store_compute_built.load(')), 'wiring twin: a compute program the store never hears of IS caught')
    need(lint_work(ps), 'pipeline_store.inc: PrebuildOne, StoreNoteBuilt and PrepareDeclared mark their builds through StoreNoteWork')
    need(not lint_work(ps.replace('if (store_on) StoreNoteWork();', 'if (store_on) store_cache_dirty = true;')), 'wiring twin: a declared build that only dirties the cache IS caught')
    pp = strip_comments(read(root, 'src/renderer/renderer_parts/passes_pipelines.inc'))
    need(lint_cache_lock(ps, pp, cb), 'the blob read holds pipeline_cache_mutex exclusively across both vkGetPipelineCacheData calls; both pipeline creates hold it shared')
    need(not lint_cache_lock(ps.replace('std::unique_lock<std::shared_mutex>', 'std::nothing<std::shared_mutex>'), pp, cb), 'wiring twin: a blob read with no hold IS caught')
    split = re.sub(r'(blob\.resize\(size\);\n)(\s*if \(vkGetPipelineCacheData\()', r'\1}}\n{{\n\2', ps, count=1)
    need(split != ps and not lint_cache_lock(split, pp, cb), 'wiring twin: a hold that ends between the size and the copy IS caught')
    early = re.sub(r'(blob\.resize\(size\);\n)(\s*if \(vkGetPipelineCacheData\()', r'\1cache_hold.unlock();\n\2', ps, count=1)
    need(early != ps and not lint_cache_lock(early, pp, cb), 'wiring twin: a hold let go between the size and the copy IS caught')
    need(not lint_cache_lock(ps, pp.replace('std::shared_lock<std::shared_mutex>', 'std::nothing<std::shared_mutex>'), cb), 'wiring twin: a graphics build with no shared hold IS caught')
    need(not lint_cache_lock(ps, pp, cb.replace('std::shared_lock<std::shared_mutex>', 'std::nothing<std::shared_mutex>')), 'wiring twin: a compute build with no shared hold IS caught')
    need(lint_sweep(ps), 'pipeline_store.inc: StoreInit removes the temp files a killed write left before it reads the store')
    need(not lint_sweep(ps.replace('pstore::RemoveStaleTemps(store_dir)', 'pstore::Nothing(store_dir)')), 'wiring twin: a StoreInit that leaves killed writes\' temp files IS caught')
    print('psave_unit.py: ' + ('FAILED: ' + '; '.join(bad) if bad else 'every check passed'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
