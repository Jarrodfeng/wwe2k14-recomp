"""Selftest of qoursreach.py (S111 OURS100 lane R): a fixture tree with two row seeds + one hook seed + a shared callee, each case with its twin.

  py -I tools\\q\\qoursreach_selftest.py            fixture cases, then the real tree (skipped without src\\)
"""
import copy
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qoursreach as R  # noqa: E402

FAILS = []


def check(name, ok, detail=''):
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else '   ' + str(detail)))
    if not ok:
        FAILS.append(name)


CLASSES = '''
namespace rdr_scene::rf {
const std::vector<ClassEntry>& Classes() {
  static const std::vector<ClassEntry> table = {
      {"crowd", Family::Crowd, &ApplyCrowd},          // the crowd row
      {"wrestlers", Family::Wrestlers, &ApplyWrestlers},
  };
  return table;
}
}
'''
APPLIERS = '''
namespace rdr_scene::rf {
void SharedLeaf() {}
void CrowdOnlyLeaf() {}
void CrowdMapsLeaf() {}
void SinkLeaf() {}
void Orphan() { CrowdOnlyLeaf(); }
bool ApplyCrowd() { CrowdOnlyLeaf(); SharedLeaf(); CrowdMapsLeaf(); return true; }
bool ApplyWrestlers() { SharedLeaf(); return true; }
}
'''
HOOKS_H = '''
namespace rdr_scene {
struct LiveMapsHook { void Run(); };
struct FrameHooks { std::unique_ptr<LiveMapsHook> maps_; };
}
'''
HOOKS_CPP = '''
namespace rdr_scene {
void MapsOnlyLeaf() {}
void Name() {}
void LiveMapsHook::Run() { SharedLeaf(); MapsOnlyLeaf(); CrowdMapsLeaf(); }
void AttachFrameHooks(SceneFrame& frame, FrameHooks& h) {
  frame.stage_hooks.push_back(h.maps_.get());
}
}
'''
FRONT = '''
namespace rdr_scene {
struct FrontEnd { void Record(); };
void FrontEnd::Record() { SinkLeaf(); }
void MemberTwin() {}
struct Thing { void MemberTwin() {} };
}
'''

CFG = {
    'source': {'dirs': ['src'], 'classes_files': ['src/classes.cpp'], 'hooks_file': 'src/hooks.cpp', 'hooks_fn': 'AttachFrameHooks',
               'hooks_header': 'src/hooks.h', 'ambiguous_cap': 8},
    'weights': {'all_rank': 1, 'unreached': 10, 'Crowd': 2, 'Wrestlers': 1, 'Maps': 3},
    'hooks': {'maps_': 'Maps'},
}


def tree(**over):
    files = {'src/classes.cpp': CLASSES, 'src/appliers.cpp': APPLIERS, 'src/hooks.h': HOOKS_H, 'src/hooks.cpp': HOOKS_CPP, 'src/front.cpp': FRONT}
    files.update(over)
    d = tempfile.mkdtemp(prefix='qoursreach_')
    for rel, text in files.items():
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8') as f:
            f.write(text)
    return d


def anchor_msg(root, cfg):
    try:
        R.build(root, cfg)
    except R.AnchorError as e:
        return str(e)
    return None


def one(r, name):
    rows = r.lookup(name)
    return rows[0] if len(rows) == 1 else None


def fixture_cases():
    root = tree()
    try:
        r = R.build(root, copy.deepcopy(CFG))
        check('seeds: two rows + one hook read from the code', [s['name'] for s in r.seeds] == ['crowd', 'wrestlers', 'maps_'], [s['name'] for s in r.seeds])
        x = one(r, 'SharedLeaf')
        check('shared callee of every seed = all, rank all_rank', x and x['family'] == ['all'] and x['rank'] == 1, x)
        x = one(r, 'CrowdOnlyLeaf')
        check('twin: a callee only the crowd seed reaches is NOT all: family Crowd, rank 2', x and x['family'] == ['Crowd'] and x['rank'] == 2, x)
        x = one(r, 'MapsOnlyLeaf')
        check('hook seed reaches its own callee: family Maps, rank 3', x and x['family'] == ['Maps'] and x['rank'] == 3, x)
        x = one(r, 'CrowdMapsLeaf')
        check('best rank wins: Crowd (2) + Maps (3) = rank 2', x and x['family'] == ['Crowd', 'Maps'] and x['rank'] == 2, x)
        x = one(r, 'Orphan')
        check('unreached function: family unreached, rank 10', x and x['family'] == ['unreached'] and x['rank'] == 10 and x['path'] == [], x)
        rows = r.rank_rows()
        check('unreached is printed, never dropped: Orphan is in rank_rows', any(y['function'].endswith('Orphan') and y['rank'] == 10 for y in rows), len(rows))
        x = one(r, 'SinkLeaf')
        check('no sink configured: a function only the sink function calls is unreached', x and x['rank'] == 10, x)
        x = one(r, 'Thing::MemberTwin')
        y = one(r, 'rdr_scene::MemberTwin')
        check('names resolve by scope: a method and a free function of one name stay apart', x and y and x['qual' if 'qual' in x else 'function'] != y['function'], (x, y))
    finally:
        shutil.rmtree(root, ignore_errors=True)

    # the declared sink edge
    cfg = copy.deepcopy(CFG)
    cfg['source']['sink'] = 'FrontEnd::Record'
    root = tree()
    try:
        r = R.build(root, cfg)
        x = one(r, 'SinkLeaf')
        check('sink: what the sink function calls is reached by every seed = all', x and x['family'] == ['all'] and x['rank'] == 1, x)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    cfg2 = copy.deepcopy(CFG)
    cfg2['source']['sink'] = 'FrontEnd::Gone'
    root = tree()
    try:
        m = anchor_msg(root, cfg2)
        check('sink renamed = ANCHOR error', m and m.startswith('ANCHOR') and 'Gone' in m, m)
    finally:
        shutil.rmtree(root, ignore_errors=True)

    # member call rule: x.f() reaches a method, never a free function of that name
    body = APPLIERS.replace('bool ApplyWrestlers() { SharedLeaf();', 'bool ApplyWrestlers() { Thing t; t.MemberTwin(); SharedLeaf();')
    root = tree(**{'src/appliers.cpp': body})
    try:
        r = R.build(root, copy.deepcopy(CFG))
        x, y = one(r, 'Thing::MemberTwin'), one(r, 'rdr_scene::MemberTwin')
        check('member call t.MemberTwin() reaches the method (wrestlers), not the free function', x and x['family'] == ['Wrestlers'] and y and y['rank'] == 10, (x, y))
    finally:
        shutil.rmtree(root, ignore_errors=True)

    # renamed seeds: ANCHOR errors, never a silent empty family
    root = tree(**{'src/appliers.cpp': APPLIERS.replace('ApplyWrestlers', 'ApplyBodies')})
    try:
        m = anchor_msg(root, copy.deepcopy(CFG))
        check('a renamed row applier = ANCHOR error naming it (no silent empty family)', m and m.startswith('ANCHOR') and 'ApplyWrestlers' in m, m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/hooks.cpp': HOOKS_CPP.replace('h.maps_.get()', 'h.tron_.get()')})
    try:
        m = anchor_msg(root, copy.deepcopy(CFG))
        check('a hook member the toml does not map = ANCHOR error', m and m.startswith('ANCHOR') and 'tron_' in m, m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/hooks.cpp': HOOKS_CPP.replace('frame.stage_hooks.push_back(h.maps_.get());', '')})
    try:
        m = anchor_msg(root, copy.deepcopy(CFG))
        check('AttachFrameHooks pushing no hook = ANCHOR error', m and m.startswith('ANCHOR'), m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/classes.cpp': CLASSES.replace('Family::Crowd', 'Family::Audience')})
    try:
        m = anchor_msg(root, copy.deepcopy(CFG))
        check('a Family the weights do not list = ANCHOR error', m and m.startswith('ANCHOR') and 'Audience' in m, m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/classes.cpp': CLASSES.replace('{"crowd", Family::Crowd, &ApplyCrowd}', '')})
    try:
        r = R.build(root, copy.deepcopy(CFG))
        check('twin: a row removed on purpose is not an error (the others still seed)', [s['name'] for s in r.seeds] == ['wrestlers', 'maps_'], [s['name'] for s in r.seeds])
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/classes.cpp': 'namespace x {}\n'})
    try:
        m = anchor_msg(root, copy.deepcopy(CFG))
        check('no row at all in the classes file = ANCHOR error', m and m.startswith('ANCHOR'), m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    cfg3 = copy.deepcopy(CFG)
    cfg3['post'] = {'family': 'Wrestlers', 'class': 'PostPass', 'anchor_file': 'src/front.cpp', 'anchor_text': 'post_pass_->Record'}
    root = tree()
    try:
        m = anchor_msg(root, cfg3)
        check('post pass anchor line gone = ANCHOR error', m and m.startswith('ANCHOR') and 'post_pass_' in m, m)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    root = tree(**{'src/front.cpp': FRONT + 'namespace rdr_scene { struct PostPass { void Record(); }; void PostPass::Record() { SharedLeaf(); }\nvoid Q() { post_pass_->Record(); } }\n'})
    try:
        r = R.build(root, cfg3)
        check('twin: the post pass seed is read when its anchor is there', 'post' in [s['name'] for s in r.seeds], [s['name'] for s in r.seeds])
    finally:
        shutil.rmtree(root, ignore_errors=True)


def real_cases():
    root = os.path.dirname(os.path.dirname(HERE))
    if not os.path.isdir(os.path.join(root, 'src', 'renderer_scene')):
        print('skip real tree: no src\\renderer_scene')
        return
    r = R.build(root, R.load_config())
    names = [s['name'] for s in r.seeds]
    check('real: 9 rows + 3 hooks + post are seeds', len(names) == 13 and 'post' in names and 'maps_' in names and 'crowd' in names, names)
    x = [y for y in r.lookup('rdr_scene::ChooseEffect')]
    check('real: ChooseEffect = all, rank 1', len(x) == 1 and x[0]['family'] == ['all'] and x[0]['rank'] == 1, x)
    x = r.lookup('CrowdOurs::InjectBody')
    check('real: CrowdOurs::InjectBody reached by the crowd seed, rank 2', len(x) == 1 and 'crowd' in x[0]['seeds'] and x[0]['rank'] == 2, x)
    rows = r.rank_rows()
    check('real: every function has a rank and rank 10 is printed, not dropped', len(rows) == len(r.fns) and any(y['rank'] == 10 for y in rows), len(rows))


def main():
    fixture_cases()
    real_cases()
    print('qoursreach_selftest: %s' % ('FAIL (%d)' % len(FAILS) if FAILS else 'ok'))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
