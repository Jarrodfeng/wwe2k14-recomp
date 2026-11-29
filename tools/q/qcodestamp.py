r"""S111 TOOLBATCH1: a stamp of the CODE that builds a q cache (tools\lint\qcache_lint.py: a cache under out\harness\index keys on this, not only on a hand-bumped SCHEMA / VERSION).

    import qcodestamp
    key = ... + qcodestamp.stamp('qpairs.py', 'qpairs_rel.py', '../split/read_unit.py')

Names are relative to tools\q (`..` allowed). The stamp is the first 12 hex digits of a sha1 over the named files' bytes (a missing file hashes its name, so a rename
changes it); one read per file per process. Editing a builder module therefore rebuilds the cache by itself: nothing to remember to bump."""
import hashlib
import os

HERE = os.path.dirname(os.path.abspath(__file__))
_MEMO = {}


def stamp(*names):
    key = tuple(names)
    got = _MEMO.get(key)
    if got is None:
        h = hashlib.sha1()
        for n in names:
            p = os.path.normpath(os.path.join(HERE, n))
            try:
                with open(p, 'rb') as f:
                    h.update(f.read())
            except OSError:
                h.update(n.encode())
        got = _MEMO[key] = h.hexdigest()[:12]
    return got
