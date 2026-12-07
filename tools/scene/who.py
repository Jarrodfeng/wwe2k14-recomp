#!/usr/bin/env python3
r"""Which draw wrote these pixels (S115 RIGTOOLS, docs\research\s115\RIGTOOLS.md). Offline, 0 game runs: one host_rig run, seconds.

  py -I tools\scene\who.py CAPTURE FRAME X0,Y0,X1,Y1 [--size 1280x720] [--mode ref|host] [--exe PATH] [--out DIR] [--top 8] [--json]

CAPTURE = a folder name under the main checkout's out\captures (brock_losswin) or a capture path; FRAME = its scene record (frame_NNNNNN.rsc); the box = inclusive pixels
of the rig's output picture (the size host_rig.py compares at). One `host_rig.exe --mode ref --who BOX --step-dump FILE` run: the renderer gives every draw an occlusion
query and, in each pass of the picture's shape, cuts its scissor to the box (src\renderer\renderer_parts\rig_dump.inc), so a query counts the samples that draw wrote INSIDE
the box (its depth / stencil tests and discards passed). The scene front end labels its draws (model | part | effect | texture); the step dump of the same run gives every
step's images, so the answer follows the picture back from the present: which pass wrote the box, which draw covers it, which images that draw samples, and which step
(and which render) wrote those images last.
A who render is not a picture: outside the box the mapped passes draw nothing. A pass of another shape (a shadow map, a cube face) is not cut: its rows count the whole pass.
WHICH DRAW THE BOX SHOWS (S115 review): a query counts the samples a draw WROTE, not the ones still showing at the end of the pass (a far wall drawn first writes the whole
box, the screen drawn over it later writes most of it again). Each row therefore also carries a LAST-WRITER LOWER BOUND = its samples minus every later draw's samples in
the same pass (a later draw can take over at most as many samples as it writes): at least that many box samples show this draw last. The COVER of a pass is the draw with
the largest bound (the report's COVER tag; MOST = the most samples written, kept beside it). The bound is exact when nothing later writes there and falls to 0 when later
draws write as much; it is not a bound when draws went unqueried (OVERFLOW: said in the head line).
Exit 0 = answered, 2 = the rig run failed or gave no rows.
  py -I tools\scene\who.py --selftest   (no GPU: the CROWDBAND shape names the screen drawn last, not the wall that wrote the most)
"""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
CLASSES = ['other', 'colour', 'shadow', 'rim', 'plane', 'cards', 'post', 'output', 'ui', 'copies', 'prelight', 'feedback', 'frame']
ROW = re.compile(r'^who row pass (\d+) op (\d+) draw (\d+) target (\d+) pw (\d+) ph (\d+) mapped (\d) box_px (\d+) samples (\d+) reads (\S+) prog (.*)$')
HEAD = re.compile(r'^who serial (\d+) overflow (\d+) box (-?\d+) (-?\d+) (-?\d+) (-?\d+) size (\d+) (\d+) rows (\d+) hit (\d+)')
LABEL = re.compile(r'^who label (\d+) (.*)$')


def main_checkout(root):
    env = os.environ.get('RDR_MAIN_CHECKOUT')
    if env:
        return env
    common = subprocess.run(['git', '-C', root, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip()
    return os.path.dirname(common) if common else root


def find_exe(root, given=''):
    if given:
        return given
    for base in (root, main_checkout(root)):
        p = os.path.join(base, 'out', 'tools', 'host_rig.exe')
        if os.path.exists(p):
            return p
    return ''


def capture_dir(root, name):
    if os.path.isdir(name):
        return os.path.abspath(name)
    return os.path.join(main_checkout(root), 'out', 'captures', name)


def parse_rig(text):
    """-> (head dict or None, rows, labels {draw: text})"""
    head, rows, labels = None, [], {}
    for ln in text.splitlines():
        m = HEAD.match(ln)
        if m:
            g = [int(x) for x in m.groups()]
            head = dict(serial=g[0], overflow=g[1], box=g[2:6], size=g[6:8], rows=g[8], hit=g[9])
            continue
        m = ROW.match(ln)
        if m:
            g = m.groups()
            rows.append(dict(pass_=int(g[0]), op=int(g[1]), draw=int(g[2]), target=int(g[3]), pw=int(g[4]), ph=int(g[5]), mapped=int(g[6]), box_px=int(g[7]),
                             samples=int(g[8]), reads=[] if g[9] == '-' else [int(x) for x in g[9].split(',')], prog=g[10].strip()))
            continue
        m = LABEL.match(ln)
        if m:
            labels[int(m.group(1))] = m.group(2).strip()
    return head, rows, labels


def load_dump(path):
    renders = []
    if not path or not os.path.exists(path):
        return renders
    with open(path, encoding='utf-8', errors='replace') as f:
        for ln in f:
            ln = ln.strip()
            if ln:
                try:
                    renders.append(json.loads(ln))
                except ValueError:
                    pass   # a line cut by a crash: the rest still reads
    return renders


def image_facts(renders):
    """{id: dict(w, h, lw, lh, fmt, usage, cls, carries, live, name)}: the latest facts of each image id."""
    out = {}
    for r in renders:
        for im in r.get('images', []):
            out[im[0]] = dict(w=im[1], h=im[2], lw=im[3], lh=im[4], fmt=im[5], usage=im[6], cls=im[7], carries=im[8], live=im[9], name=im[10])
    return out


def iname(facts, img):
    f = facts.get(img)
    if not f:
        return 'img %d' % img
    cls = CLASSES[f['cls']] if f['cls'] < len(CLASSES) else '?'
    return 'img %d %s(%dx%d %s)' % (img, (f['name'] + ' ') if f['name'] else '', f['w'], f['h'], cls)


def who_analyze(rows, labels, renders, serial):
    """The structured answer: per pass (step order) its draws in the box; the chain from the present back. Used by the report and by rig_tools_check.py."""
    facts = image_facts(renders)
    ridx = next((k for k, r in enumerate(renders) if r.get('r') == serial), None)
    render = renders[ridx] if ridx is not None else None
    step_of_pass = {}
    if render:
        for st in render['steps']:
            if st['k'] == 'pass':
                step_of_pass[st['i']] = st['s']
    by_pass = {}
    for r in rows:
        by_pass.setdefault(r['pass_'], []).append(r)
    passes = []
    for p, rs in by_pass.items():
        rs.sort(key=lambda x: x['op'])
        later = 0
        for r in reversed(rs):   # the last-writer lower bound: a later draw takes over at most the samples it writes
            r['last_lb'] = max(0, r['samples'] - later)
            later += r['samples']
        most = max(rs, key=lambda x: x['samples'])
        cover = max(rs, key=lambda x: (x['last_lb'], x['op']))
        passes.append(dict(pass_=p, step=step_of_pass.get(p, -1), target=rs[0]['target'], mapped=rs[0]['mapped'], box_px=rs[0]['box_px'], pw=rs[0]['pw'], ph=rs[0]['ph'],
                           rows=rs, most=most, cover=cover, last=rs[-1]))
    passes.sort(key=lambda x: (x['step'], x['pass_']))
    return dict(facts=facts, render_index=ridx, render=render, passes=passes, by_pass={p['pass_']: p for p in passes}, labels=labels)


def _last_writer(renders, ridx, before, img):
    """(render index, step) of the last RAN step that writes img before step `before` of render ridx (earlier renders after that); None when never."""
    k, b = ridx, before
    while k is not None and k >= 0:
        steps = renders[k]['steps']
        hi = len(steps) if b is None else b
        for s in range(hi - 1, -1, -1):
            st = steps[s]
            if st.get('ran') and img in st.get('w', []):
                return k, s
        k, b = k - 1, None
    return None


def chain(an, renders, max_depth=7):
    """Lines: from the who render's present (else its last mapped pass) back through the covering draw of each pass and the images it reads."""
    out = []
    ridx, render, facts, labels = an['render_index'], an['render'], an['facts'], an['labels']
    if render is None:
        return ['(the step dump holds no line for the who render: no chain)']
    seen = set()

    def draw_text(r):
        return 'draw %d (%s) shows last on >= %d samples%s (wrote %d)' % (r['draw'], labels.get(r['draw'], 'no label: ' + r['prog']), r['last_lb'],
                                                                           ' = %.1f %% of the box' % (100.0 * r['last_lb'] / r['box_px']) if r['box_px'] else ' (whole pass)', r['samples'])

    def follow(img, k, before, depth):
        ind = '   ' * depth
        if depth > max_depth:
            out.append(ind + '... (depth limit)')
            return
        w = _last_writer(renders, k, before, img)
        if w is None:
            out.append(ind + '%s <- no step of the dump wrote it (an upload / the first frame)' % iname(facts, img))
            return
        wk, ws = w
        if (wk, ws, img) in seen:
            out.append(ind + '%s <- step %d of render r%d (above)' % (iname(facts, img), ws, renders[wk]['r']))
            return
        seen.add((wk, ws, img))
        st = renders[wk]['steps'][ws]
        rr = renders[wk]
        when = '' if wk == ridx else ' in an EARLIER render r%d (%s%s): history' % (rr['r'], rr['mode'], ', halfway' if rr.get('halfway') else '')
        if st['k'] == 'copy':
            src = st['r'][0][0]
            out.append(ind + '%s <- copy step %d%s%s: from %s' % (iname(facts, img), ws, ' (the tick copy)' if st.get('tick_copy') else '', when, iname(facts, src)))
            follow(src, wk, ws, depth + 1)
        elif st['k'] == 'pass':
            p = an['by_pass'].get(st['i']) if wk == ridx else None
            if p:
                cov = p['cover']
                out.append(ind + '%s <- pass step %d: covered by %s; last in the box: draw %d' % (iname(facts, img), ws, draw_text(cov), p['last']['draw']))
                for rimg in cov['reads']:
                    follow(rimg, wk, ws, depth + 1)
            else:
                rd = [e[0] for e in st.get('r', [])]
                out.append(ind + '%s <- pass step %d%s (no who rows: %s); it samples %s' % (iname(facts, img), ws, when, 'another render' if wk != ridx else 'no draw wrote in the box',
                                                                                         ', '.join(iname(facts, x) for x in rd) or 'nothing'))
        else:
            out.append(ind + '%s <- %s step %d%s' % (iname(facts, img), st['k'], ws, when))

    pres = [st for st in render['steps'] if st['k'] == 'present' and st.get('ran')]
    if pres:
        st = pres[-1]
        out.append('present (step %d) shows %s' % (st['s'], iname(facts, st['r'][0][0])))
        follow(st['r'][0][0], ridx, st['s'], 1)
    else:
        mapped = [p for p in an['passes'] if p['mapped'] and p['step'] >= 0]
        if not mapped:
            return ['(no present and no pass of the picture\'s shape wrote in the box)']
        p = mapped[-1]
        out.append('no present in this render: from the last pass of the picture\'s shape (step %d)' % p['step'])
        follow(p['target'], ridx, p['step'] + 1, 1)
    return out


def report(cap, frame, head, an, renders, top=8):
    facts, labels = an['facts'], an['labels']
    x0, y0, x1, y1 = head['box']
    lines = ['who %s frame %d: box (%d,%d)-(%d,%d) = %d x %d px of %dx%d; render r%d; %d draws wrote samples in the box%s' % (
        cap, frame, x0, y0, x1, y1, x1 - x0 + 1, y1 - y0 + 1, head['size'][0], head['size'][1], head['serial'], head['hit'],
        '' if not head['overflow'] else ' (OVERFLOW: %d draws not queried)' % head['overflow'])]
    lines.append('passes of the picture\'s shape (step order): the draws that wrote inside the box')
    for p in an['passes']:
        if not p['mapped']:
            continue
        lines.append('  step %d pass %d -> %s [box %d px]: %d draws' % (p['step'], p['pass_'], iname(facts, p['target']), p['box_px'], len(p['rows'])))
        shown = sorted(p['rows'], key=lambda r: -r['samples'])[:top]
        if p['cover'] not in shown:
            shown.append(p['cover'])
        for r in sorted(shown, key=lambda r: r['op']):
            tag = 'COVER' if r is p['cover'] else ('MOST' if r is p['most'] else ('LAST' if r is p['last'] else ''))
            lines.append('    %-5s draw %-6d %8d samples %6.1f %%, shows last >= %5.1f %%  %s | prog %s%s' % (
                tag, r['draw'], r['samples'], 100.0 * r['samples'] / max(1, r['box_px']), 100.0 * r['last_lb'] / max(1, r['box_px']), labels.get(r['draw'], '(no label)'), r['prog'],
                ('  reads ' + ', '.join(iname(facts, x) for x in r['reads'])) if r['reads'] else ''))
        if p['last'] not in shown:
            r = p['last']
            lines.append('    LAST draw %-6d %8d samples  %s | prog %s' % (r['draw'], r['samples'], labels.get(r['draw'], '(no label)'), r['prog']))
        if len(p['rows']) > len(shown):
            lines.append('    (%d more draws with fewer samples)' % (len(p['rows']) - len(shown)))
    other = [p for p in an['passes'] if not p['mapped']]
    if other:
        lines.append('passes of another shape (not cut to the box; whole-pass counts): %s' % '; '.join('step %d -> %s %d draws' % (p['step'], iname(facts, p['target']), len(p['rows'])) for p in other[:6]) +
                     ('' if len(other) <= 6 else '; %d more' % (len(other) - 6)))
    lines.append('what the box shows, from the present back (the covering draw of each pass = the largest last-writer lower bound, the images it samples, their last writer):')
    lines += ['  ' + x for x in chain(an, renders)]
    return lines


def run_who(cap_name, frame, box, size='1280x720', mode='ref', exe='', out='', timeout=900):
    """Runs the rig once; -> dict(ok, why, text, head, rows, labels, renders, dump)."""
    exe = find_exe(ROOT, exe)
    if not exe:
        return dict(ok=False, why='no host_rig.exe (pwsh -NoProfile -File tools\\scene\\build_host_rig.ps1)')
    cap = capture_dir(ROOT, cap_name)
    game = os.path.join(main_checkout(ROOT), 'game_data', 'extracted')
    if not os.path.isdir(os.path.join(cap, 'scene')):
        return dict(ok=False, why='no scene records under %s' % cap)
    od = out or os.path.join(ROOT, 'out', 'rig', 'who', '%s_%d' % (os.path.basename(cap.rstrip('\\/')), frame))
    os.makedirs(od, exist_ok=True)
    dump = os.path.join(od, 'steps.jsonl')
    cmd = [exe, '--mode', mode, '--scene', os.path.join(cap, 'scene'), '--game', game, '--out', od, '--frames', str(frame), '--size', size, '--who', box, '--step-dump', dump]
    if mode == 'host':
        cmd += ['--capture', cap]
    p = subprocess.run(cmd, capture_output=True, text=True, errors='replace', timeout=timeout)
    text = (p.stdout or '') + (p.stderr or '')
    head, rows, labels = parse_rig(text)
    res = dict(ok=p.returncode == 0 and head is not None, why='' if p.returncode == 0 else 'host_rig exit %d' % p.returncode, text=text, head=head, rows=rows, labels=labels,
               renders=load_dump(dump), dump=dump, cmd=cmd)
    if head is None and res['ok']:
        res['ok'], res['why'] = False, 'no who lines in the rig output'
    return res


def selftest():
    """No GPU. The CROWDBAND shape of brock_losswin 120 (S115 review): in one pass a far wall draws first over 95 % of the box, a banner over 80 %, then the stage
    screen (slot 806, sampling the grab) over 80 %, then small crowd cards. The screen is what the box SHOWS (it is drawn last over the wall): the covering draw must be it,
    not the wall that wrote the most samples."""
    rows = [dict(pass_=20, op=k, draw=d, target=203, pw=1280, ph=720, mapped=1, box_px=10000, samples=s, reads=rd, prog='p')
            for k, (d, s, rd) in enumerate([(209, 9500, []), (403, 8000, []), (423, 8000, [204]), (558, 400, [214]), (570, 100, [222])])]
    an = who_analyze(rows, {423: 'arena 4 screens | slot 806 | yBG_Default | ppv_header&wall'}, [], 0)
    p = an['passes'][0]
    cov = p.get('cover', p['most'])
    ok = cov['draw'] == 423 and cov.get('last_lb', 0) == 8000 - 500
    print('%s selftest: the covering draw is the one drawn last over the box (draw %d, last-writer lower bound %s samples; the wall wrote the most)' % (
        'PASS' if ok else 'FAIL', cov['draw'], cov.get('last_lb', '?')))
    return 0 if ok else 1


def main(argv=None):
    if argv is None and sys.argv[1:] == ['--selftest'] or argv == ['--selftest']:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('capture')
    ap.add_argument('frame', type=int)
    ap.add_argument('box', help='X0,Y0,X1,Y1 inclusive pixels of the output picture')
    ap.add_argument('--size', default='1280x720')
    ap.add_argument('--mode', choices=('ref', 'host'), default='ref', help='ref = LiveSceneDraw::DrawToPng (the mirror path, one renderer); host = the SceneHost')
    ap.add_argument('--exe', default='')
    ap.add_argument('--out', default='')
    ap.add_argument('--top', type=int, default=8)
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    res = run_who(a.capture, a.frame, a.box, a.size, a.mode, a.exe, a.out)
    if not res['ok']:
        print('who: FAIL %s\n%s' % (res['why'], res.get('text', '')[-2000:]))
        return 2
    an = who_analyze(res['rows'], res['labels'], res['renders'], res['head']['serial'])
    if a.json:
        print(json.dumps(dict(head=res['head'], passes=[dict((k, v) for k, v in p.items() if k not in ('rows',)) for p in an['passes']], labels=res['labels'], dump=res['dump']), default=str))
        return 0
    for ln in report(a.capture, a.frame, res['head'], an, res['renders'], a.top):
        print(ln)
    print('(rig: %s; step dump %s)' % (' '.join(res['cmd'][:2]), res['dump']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
