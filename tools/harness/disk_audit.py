r"""Read-only size audit of the repo (S111, 2026-11-29; Jarrod: "WAY faster than every previous time we've audited size").

    py -I tools\harness\disk_audit.py [--top N] [--tsv FILE] [--root DIR]

Bytes and file counts per folder, two levels deep (three under out\, thirdparty\ and .claude\). One os.scandir per folder (Windows
returns the sizes with the listing, so ~930k files take seconds, where Get-ChildItem -Recurse | Measure-Object took many minutes).
Junctions and symlinks are never followed (listed as LINK, counted 0), so nothing outside the tree is read and nothing is counted twice.
Writes nothing unless --tsv is given; deletes nothing (the tidy is tools\harness\tidy.py). Stdlib only.
"""
import argparse
import os
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEEP = {'out': 3, 'thirdparty': 3, '.claude': 3, 'game_data': 2}


def is_link(p):
    try:
        if os.path.islink(p):
            return True
        return bool(getattr(os.lstat(p), 'st_file_attributes', 0) & 0x400)  # a reparse point (junction)
    except OSError:
        return False


def walk(path, links):
    total, n, stack = 0, 0, [path]
    while stack:
        d = stack.pop()
        try:
            it = os.scandir(d)
        except OSError:
            continue
        with it:
            for e in it:
                try:
                    if e.is_dir(follow_symlinks=False):
                        if is_link(e.path):
                            links.append(e.path)
                        else:
                            stack.append(e.path)
                    else:
                        total += e.stat(follow_symlinks=False).st_size
                        n += 1
                except OSError:
                    pass
    return total, n


def audit(path, depth, maxdepth, root, rows, links):
    try:
        entries = list(os.scandir(path))
    except OSError:
        return 0, 0
    tot, cnt = 0, 0
    for e in entries:
        try:
            if e.is_dir(follow_symlinks=False):
                if is_link(e.path):
                    links.append(e.path)
                    continue
                s, n = audit(e.path, depth + 1, maxdepth, root, rows, links) if depth < maxdepth else walk(e.path, links)
                rows[os.path.relpath(e.path, root)] = (s, n)
                tot, cnt = tot + s, cnt + n
            else:
                tot, cnt = tot + e.stat(follow_symlinks=False).st_size, cnt + 1
        except OSError:
            pass
    return tot, cnt


def main(argv=None):
    ap = argparse.ArgumentParser(description='read-only size audit of the repo (no deletes)')
    ap.add_argument('--root', default=os.path.normpath(os.path.join(HERE, '..', '..')))
    ap.add_argument('--top', type=int, default=40)
    ap.add_argument('--tsv', default=None)
    a = ap.parse_args(argv)
    t0, rows, links, grand = time.time(), {}, [], 0
    for e in os.scandir(a.root):
        if e.is_dir(follow_symlinks=False):
            if is_link(e.path):
                links.append(e.path)
                continue
            s, n = audit(e.path, 1, DEEP.get(e.name, 2), a.root, rows, links)
            rows[e.name] = (s, n)
            grand += s
        else:
            grand += e.stat().st_size
    ranked = sorted(rows.items(), key=lambda x: -x[1][0])
    if a.tsv:
        with open(a.tsv, 'w', encoding='utf-8') as f:
            f.write('bytes\tfiles\tpath\n')
            for p, (s, n) in ranked:
                f.write('%d\t%d\t%s\n' % (s, n, p))
            for l in links:
                f.write('LINK\t0\t%s\n' % os.path.relpath(l, a.root))
    print('disk_audit: %.1f GB in %.0f s; %d links not followed; %d folders' % (grand / 1e9, time.time() - t0, len(links), len(rows)))
    for p, (s, n) in ranked[:a.top]:
        print('%8.2f GB  %9d files  %s' % (s / 1e9, n, p))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
