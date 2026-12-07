#!/usr/bin/env python3
r"""The resource-lifetime view of OUR renderer, from its own compiled step lists (S115 RIGTOOLS, docs\research\s115\RIGTOOLS.md). Offline, 0 game runs.

  py -I tools\scene\rig_lifetime.py DUMP.jsonl [NAME|ID ...] [--lint] [--intended FILE] [--renders A-B] [--all-steps]
  py -I tools\scene\rig_lifetime.py --selftest
  (q lifetime [NAME] [--dump FILE] [--lint] = the same, on the newest dump under out\rig when no --dump is given)

DUMP.jsonl = `host_rig.exe ... --step-dump FILE` (src\renderer\renderer_parts\rig_dump.inc RigDumpSteps): one line per Render with the frame's compiled steps
(Renderer::Impl::Compile: the pass / copy / compute / present steps and each step's `persistent` flag), which of them THIS render ran (the step loop's own skips: a
DisplayOnly render skips the persistent steps, a halfway frame skips its tick copy), every step's images written and read, the draws that sample each image (and their labels:
the scene front end's model | part | effect | texture) and each image's facts (size, usage, GPU class, carries state, its owner's name: rig_dump.h NameImage).

A HALFWAY render = a picture between two ticks (TickBlender::Blend): its frame says so (Frame::halfway), OR, by the tween's order, a Full render followed at once by a
DisplayOnly render of the same tick (SceneHost::Handle / LiveSink: RenderFrame(half) then RenderFrame(built, DisplayOnly)). The order rule is what finds it in a tree
before S112 CROWDBAND, which had no flag (and under host_rig --tween-plant halfway_off, which leaves the flag false).

VIEW (NAME = an image name substring such as live_screen_, or an image id): per render (serial, frame slot, tick, mode, HALFWAY) every step that writes (W) or reads
(R = sampled / copied from, L = loaded as a target) the image; a skipped step is shown when it is the frame's tick copy (or with --all-steps), persistent or not.

LINT (--lint): HALFWAY-FEEDS-HISTORY. A step that reads an image this render has not written yet reads what an earlier render left there (history: a grab, a ping-pong).
If the last writer of that image was a NON-persistent step that ran in a HALFWAY render, the tick's own picture (or a later one) shows content made from the halfway
picture: the history advanced twice in one guest tick (S112 CROWDBAND: the stage screens' live grab, FrontEnd::Record, written by the copy in both renders of a tween tick
and read by the slot 800 / idle 801-809 screen draws). Persistent writers are the renderer's contract (they run once per tick, in the tick's first render) and are listed as
notes, not failures. A target LOAD-ed by a pass is reported (WARN) but not failed: a load of a target the pass then covers is not a history read.
A pair marked intended (--intended, default tools\scene\lifetime_intended.txt: `IMAGE_NAME | why`) is reported as INTENDED, never a failure.
Exit: 0 = no finding (or the view), 1 = a lint failure, 2 = no dump / unreadable.
"""
import argparse
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
CLASSES = ['other', 'colour', 'shadow', 'rim', 'plane', 'cards', 'post', 'output', 'ui', 'copies', 'prelight', 'feedback', 'frame']
DEFAULT_INTENDED = os.path.join(HERE, 'lifetime_intended.txt')


def load(path):
    renders = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for ln in f:
            ln = ln.strip()
            if not ln:
                continue
            try:
                renders.append(json.loads(ln))
            except ValueError:
                pass   # a line cut by a crash
    mark_halfway(renders)
    return renders


def mark_halfway(renders):
    """Sets r['hw'] = 'flag' (Frame::halfway) / 'order' (a Full render followed at once by a DisplayOnly render of the same tick) / '' on every render. The order
    rule is used only when no render of the dump carries the flag (a tree that has the flag says which render is halfway itself)."""
    use_order = not any(r.get('halfway') for r in renders)
    for k, r in enumerate(renders):
        nxt = renders[k + 1] if k + 1 < len(renders) else None
        if r.get('halfway'):
            r['hw'] = 'flag'
        elif use_order and r.get('mode') == 'full' and nxt is not None and nxt.get('mode') == 'display' and nxt.get('tick') == r.get('tick'):
            r['hw'] = 'order'
        else:
            r['hw'] = ''
    return renders


def newest_dump(root=ROOT):
    """The newest *.jsonl step dump under out\\rig (who.py and rig_tools_check.py write there)."""
    c = glob.glob(os.path.join(root, 'out', 'rig', '**', '*.jsonl'), recursive=True)
    return max(c, key=os.path.getmtime) if c else ''


def facts_of(renders):
    out = {}
    for r in renders:
        for im in r.get('images', []):
            out[im[0]] = dict(w=im[1], h=im[2], lw=im[3], lh=im[4], fmt=im[5], usage=im[6], cls=im[7], carries=im[8], live=im[9], name=im[10])
    return out


def iname(facts, img):
    f = facts.get(img)
    if not f:
        return 'img %d' % img
    return 'img %d %s(%dx%d %s)' % (img, (f['name'] + ' ') if f['name'] else '', f['w'], f['h'], CLASSES[f['cls']] if f['cls'] < len(CLASSES) else '?')


def sig(im):
    return (im[1], im[2], im[5], im[6])   # size, format, usage: an id given to a new image (destroyed and made again) starts a new history


def rlabel(r):
    hw = {'flag': ' HALFWAY', 'order': ' HALFWAY (by order: Full then DisplayOnly of one tick)'}.get(r.get('hw', ''), '')
    return 'r%d slot %d tick %d %s%s' % (r['r'], r['slot'], r['tick'], r['mode'], hw)


def step_text(st):
    p = 'persistent' if st.get('p') else 'per render'
    ran = 'ran' if st.get('ran') else 'SKIPPED'
    extra = ' (tick copy)' if st.get('tick_copy') else ''
    return 'step %d %s %d%s [%s, %s]' % (st['s'], st['k'], st['i'], extra, p, ran)


def readers_text(entry):
    """entry = [img, count, [draws], [labels]] -> ' by draws 812 (slot 800 ...), ... and N more'"""
    if len(entry) < 3 or not entry[2]:
        return ''
    labs = entry[3] if len(entry) > 3 else []
    parts = []
    for k, d in enumerate(entry[2][:4]):
        lab = labs[k] if k < len(labs) and labs[k] else ''
        parts.append('%d%s' % (d, (' (' + lab + ')') if lab else ''))
    more = entry[1] - min(entry[1], 4)
    return ' by draws ' + ', '.join(parts) + (' and %d more' % more if more > 0 else '')


def match_images(facts, words):
    ids = set()
    for w in words:
        if w.isdigit():
            ids.add(int(w))
            continue
        for i, f in facts.items():
            if w.lower() in (f['name'] or '').lower():
                ids.add(i)
    return sorted(ids)


def view(renders, ids, all_steps=False):
    facts = facts_of(renders)
    out = []
    for img in ids:
        f = facts.get(img, {})
        out.append('%s: usage %d, carries state %d' % (iname(facts, img), f.get('usage', 0), f.get('carries', 0)))
        for r in renders:
            rows = []
            for st in r['steps']:
                if not all_steps and not st.get('ran') and not st.get('tick_copy'):
                    continue
                if img in st.get('w', []):
                    rows.append('W ' + step_text(st) + ((' from ' + iname(facts, st['r'][0][0])) if st['k'] == 'copy' else ''))
                for e in st.get('r', []):
                    if e[0] == img:
                        rows.append('R ' + step_text(st) + readers_text(e) + ((' -> ' + iname(facts, st['w'][0])) if st['k'] == 'copy' and st.get('w') else ''))
                if img in st.get('load', []):
                    rows.append('L ' + step_text(st))
            if rows:
                out.append('  ' + rlabel(r))
                out += ['    ' + x for x in rows]
    return out


def read_intended(path):
    out = {}
    if path and os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            for ln in f:
                ln = ln.split('#', 1)[0].strip()
                if '|' in ln:
                    name, why = ln.split('|', 1)
                    out[name.strip()] = why.strip()
    return out


def lint(renders, intended=None):
    """-> (fails, warns, notes). Walks every RAN step of every render in order, keeping each image's last writer."""
    intended = intended or {}
    if any('hw' not in r for r in renders):
        mark_halfway(renders)
    facts = facts_of(renders)
    both = {}      # img -> {tick: [(render index, halfway)]}: its non-persistent writers that ran, by the tick of their render
    for ri, r in enumerate(renders):
        for st in r['steps']:
            if st.get('ran') and not st.get('p'):
                for img in st.get('w', []):
                    lst = both.setdefault(img, {}).setdefault(r.get('tick'), [])
                    if (ri, 1 if r['hw'] else 0) not in lst:
                        lst.append((ri, 1 if r['hw'] else 0))
    last = {}      # img -> (render index, step dict)
    sigs = {}
    fails, warns, notes = [], [], []
    seen = set()
    for ri, r in enumerate(renders):
        for im in r.get('images', []):
            s = sig(im)
            if sigs.get(im[0]) not in (None, s):
                last.pop(im[0], None)
            sigs[im[0]] = s
        written = set()
        for st in r['steps']:
            if not st.get('ran'):
                continue
            for e in st.get('r', []):
                img = e[0]
                if img in written or img not in last:
                    continue
                wi, ws = last[img]
                wr = renders[wi]
                if wi == ri or not wr['hw']:
                    continue
                if ws.get('p'):
                    if ('persist', img) not in seen:
                        seen.add(('persist', img))
                        notes.append('%s: written by the persistent %s in the halfway render %s, read by %s in %s (persistent work runs once per tick, in the tick\'s first render: the contract)' % (
                            iname(facts, img), step_text(ws), rlabel(wr), step_text(st), rlabel(r)))
                    continue
                key = ('fail', img, st['k'], st['i'])
                if key in seen:
                    continue
                seen.add(key)
                wt = both.get(img, {}).get(wr.get('tick'), [])
                writers = ', '.join('r%d%s' % (renders[k]['r'], ' (halfway)' if h else '') for k, h in wt[:6]) + (' ...' if len(wt) > 6 else '')
                msg = ('%s: read by %s%s in %s, but its last writer was %s in the HALFWAY render %s: this picture shows content the halfway picture made. '
                       'Non-persistent writers of this image in tick %d: %s' % (iname(facts, img), step_text(st), readers_text(e), rlabel(r), step_text(ws), rlabel(wr), wr.get('tick', 0), writers or '?'))
                name = facts.get(img, {}).get('name', '') or ('img %d' % img)
                if name in intended:
                    notes.append('INTENDED (%s): %s' % (intended[name], msg))
                else:
                    fails.append(msg)
            for img in st.get('load', []):
                if img in written or img not in last:
                    continue
                wi, ws = last[img]
                if wi != ri and not ws.get('p') and renders[wi]['hw'] and ('load', img) not in seen:
                    seen.add(('load', img))
                    warns.append('%s: LOAD-ed by %s in %s; its last writer was %s in the halfway render %s (a load the pass then covers is not history: check)' % (
                        iname(facts, img), step_text(st), rlabel(r), step_text(ws), rlabel(renders[wi])))
            for img in st.get('w', []):
                written.add(img)
                last[img] = (ri, st)
    flag = sum(1 for r in renders if r['hw'] == 'flag')
    order = sum(1 for r in renders if r['hw'] == 'order')
    notes.insert(0, '%d renders read: %d halfway by Frame::halfway, %d halfway by order only (Full then DisplayOnly of one tick); %d images' % (len(renders), flag, order, len(facts)))
    return fails, warns, notes


def _synthetic(fixed, flag=True):
    """Two tween ticks of the CROWDBAND shape: the persistent card bake (an atlas the scene pass samples), the scene pass draws the screen (slot 800, reads the grab), then
    the grab copy (colour -> grab, the tick copy), the present. fixed = the halfway render skips the tick copy (Frame::halfway); flag = the dump carries the halfway flag
    (False = a tree before CROWDBAND: the halfway render is found by the order)."""
    imgs = [[1, 1280, 720, 1280, 720, 1, 3, 1, 0, 1, 'FrontEnd::color_'], [2, 1280, 720, 1280, 720, 1, 3, 0, 1, 1, 'FrontEnd::live_screen_'],
            [3, 64, 1320, 64, 1320, 1, 3, 5, 1, 1, 'cards']]
    out = []
    serial = 10
    for tick in (100, 101):
        for halfway, mode in ((1, 'full'), (0, 'display')):
            steps = [
                dict(s=0, k='pass', i=0, p=1, ran=1 if mode == 'full' else 0, w=[3], load=[], r=[]),
                dict(s=1, k='pass', i=1, p=0, ran=1, w=[1], load=[], r=[[2, 1, [812], ['bg | slot 800 | yBG_Screen | screen']], [3, 40, [5], ['crowd']]]),
                dict(s=2, k='copy', i=0, p=0, ran=0 if (halfway and fixed) else 1, w=[2], load=[], r=[[1, 1, [], []]], tick_copy=1),
                dict(s=3, k='present', i=0, p=0, ran=1, w=[], load=[], r=[[1, 1, [], []]]),
            ]
            out.append(dict(r=serial, slot=serial % 3, tick=tick, mode=mode, halfway=halfway if flag else 0, tick_copy=0, steps=steps, images=imgs))
            serial += 1
    return mark_halfway(out)


def selftest():
    bad = 0
    f, w, n = lint(_synthetic(False))
    ok = len(f) == 1 and 'live_screen_' in f[0] and 'slot 800' in f[0] and 'HALFWAY' in f[0] and 'r10 (halfway), r11' in f[0]
    print('%s selftest: the pre-fix pattern (the grab copied in both renders of a tick, read by slot 800) fails: %s' % ('PASS' if ok else 'FAIL', f[:1] or 'no finding'))
    bad += 0 if ok else 1
    f, w, n = lint(_synthetic(False, flag=False))
    ok = len(f) == 1 and 'by order' in f[0]
    print('%s selftest: the same pattern with no halfway flag (a tree before CROWDBAND) is found by the order: %d failure(s)' % ('PASS' if ok else 'FAIL', len(f)))
    bad += 0 if ok else 1
    f, w, n = lint(_synthetic(True))
    ok = not f and any('persistent' in x for x in n)
    print('%s selftest: the fixed pattern (the halfway render skips the tick copy) passes; the persistent bake in the halfway render is a note: %d failures' % ('PASS' if ok else 'FAIL', len(f)))
    bad += 0 if ok else 1
    f, w, n = lint(_synthetic(False), {'FrontEnd::live_screen_': 'test'})
    ok = not f and any(x.startswith('INTENDED') for x in n)
    print('%s selftest: a pair marked intended is reported, not failed' % ('PASS' if ok else 'FAIL'))
    bad += 0 if ok else 1
    v = view(_synthetic(True), [2])
    ok = any('SKIPPED' in x and 'tick copy' in x for x in v) and any(x.strip().startswith('R ') and 'slot 800' in x for x in v)
    print('%s selftest: the view shows the halfway render\'s skipped tick copy and the slot 800 reader' % ('PASS' if ok else 'FAIL'))
    bad += 0 if ok else 1
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('words', nargs='*', help='DUMP.jsonl (when it is a file) then image names / ids')
    ap.add_argument('--dump', default='')
    ap.add_argument('--lint', action='store_true')
    ap.add_argument('--intended', default=DEFAULT_INTENDED)
    ap.add_argument('--renders', default='', help='A-B: only the renders with serial A..B')
    ap.add_argument('--all-steps', action='store_true', help='also the steps a render skipped')
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    words = list(a.words)
    dump = a.dump
    if not dump and words and os.path.isfile(words[0]):
        dump = words.pop(0)
    if not dump:
        dump = newest_dump()
    if not dump or not os.path.exists(dump):
        print('lifetime: no step dump (host_rig.exe --step-dump FILE, or py -I tools\\scene\\who.py / rig_tools_check.py write one under out\\rig)')
        return 2
    renders = load(dump)
    if a.renders:
        lo, _, hi = a.renders.partition('-')
        renders = [r for r in renders if int(lo) <= r['r'] <= int(hi or lo)]
    if not renders:
        print('lifetime: %s holds no render line' % dump)
        return 2
    print('dump %s: %d renders (r%d..r%d)' % (dump, len(renders), renders[0]['r'], renders[-1]['r']))
    facts = facts_of(renders)
    rc = 0
    if words:
        ids = match_images(facts, words)
        if not ids:
            print('lifetime: no image named %s; named images: %s' % (' '.join(words), ', '.join(sorted({f['name'] for f in facts.values() if f['name']})) or 'none'))
            return 2
        for ln in view(renders, ids, a.all_steps):
            print(ln)
    if a.lint or not words:
        fails, warns, notes = lint(renders, read_intended(a.intended))
        for x in notes:
            print('note: ' + x)
        for x in warns:
            print('WARN ' + x)
        for x in fails:
            print('FAIL HALFWAY-FEEDS-HISTORY ' + x)
        print('lifetime lint: %s (%d failures, %d warnings)' % ('FAIL' if fails else 'PASS', len(fails), len(warns)))
        rc = 1 if fails else 0
    return rc


if __name__ == '__main__':
    sys.exit(main())
