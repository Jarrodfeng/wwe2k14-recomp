r"""S112 QOBJFAST: the three costs of a big struct scan (`q obj g:ADDR` / `q struct` / `q look g:ADDR`, ~14 s) that sit in qslice.QSource, answered faster with the
SAME answers. qslice.py itself stays untouched (qslice.code_sha hashes it: a changed hash starts the 74,000-file facts cache over for every checkout); like qtupfast this module
swaps the methods in at import (`qsrcfast.install()`, called by qstruct).

  1. the facts decode. A cached function is a JSON file; reading it is json.load + qslice._decode (every list back to a tuple): ~0.8 ms a function, 6,600 functions in a hub
     global's scan = ~5 s. The DECODED facts are now kept beside the JSON as a marshal file `slice\<addr>.<sha>.v<N>.<code>.dec.bin` (marshal loads dicts / lists / tuples /
     ints / strings natively, ~10x faster). The entry is written once, by the first reader that decoded the JSON (a per-function cache of the same kind as the JSON entry:
     atomic temp + os.replace, never an error), and carries the slice cache's own key (generated-source hash, VERSION, qslice code stamp) plus this module's code stamp and the
     Python minor version in a header, so an entry of other code is a miss. qslice_cache evicts / prunes it with the JSON entry of its key.
  2. QSource._vt_store_funcs asked `SELECT DISTINCT func FROM vstores WHERE vt = ?` of a table with no vt index: a full scan (130 us) 3,400 times. The table is 9.7 thousand rows:
     read once per process into {vt: {func}} (6 ms); the same sets.
  3. QSource._k_writers asked the field index for the W rows of the constant root K inside an offset range with `i_root` (all of K's rows, read and written) 81 times (~2 s). The
     W rows of K are 15.5 thousand: read once per process, sorted by offset, answered by bisect; the same sets (offset == a, or in [a, a + 256 g) at a multiple of g).

Output is byte-identical (tools\q\qsrcfast_selftest.py plants a source and compares the patched methods with the originals; the lane's script compared `q obj` on 8 targets).
"""
import bisect
import gc
import itertools
import marshal
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import qcodestamp  # noqa: E402

_N = itertools.count()
SUFFIX = '.dec.bin'
# the header of an entry: a decoded-facts file is valid only for this module's code, this Python's marshal and the shape of the dict it holds
TAG = ('dec', qcodestamp.stamp('qsrcfast.py'), sys.version_info[:2], marshal.version)


def entry_path(cpath):
    """the decoded entry of the slice JSON entry `cpath` (<ADDR>.<sha12>.v<N>.<code10>.json)"""
    return cpath[:-5] + SUFFIX


def read_entry(path):
    """-> the decoded facts dict, or None (a missing / damaged / foreign entry is a miss)"""
    was = gc.isenabled()
    gc.disable()        # a facts dict is ~1,000 small tuples: the cyclic collector walks every live one again and again while they are built (1.3 s of 6,600 loads)
    try:
        with open(path, 'rb') as fh:
            tag, r = marshal.loads(fh.read())
    except (OSError, ValueError, EOFError, TypeError):
        return None
    finally:
        if was:
            gc.enable()
    return r if tag == TAG and isinstance(r, dict) else None


def write_entry(path, r):
    """atomic private temp + os.replace (the slice cache's rule); -> True when written. `r` is the decoded facts without the keys that start with '_' and without `ins`"""
    body = {k: v for k, v in r.items() if k != 'ins' and not k.startswith('_')}
    tmp = f'{path}.{os.getpid()}.{next(_N)}.tmp'
    try:
        data = marshal.dumps((TAG, body))
        with open(tmp, 'wb') as fh:
            fh.write(data)
        os.replace(tmp, path)
        return True
    except (OSError, ValueError, TypeError):
        try:
            os.remove(tmp)
        except OSError:
            pass
        return False


def _install_facts(qslice):
    orig = qslice.QSource.facts

    def facts(self, addr):
        if addr in self._facts:
            return self._facts[addr]
        if not self.use_cache:
            return orig(self, addr)
        f = self.func(addr)
        if f is None:
            return orig(self, addr)
        path = os.path.join(qslice.qdecomp.GEN, f['file'])
        if not os.path.exists(path):
            return orig(self, addr)                       # the original raises its SliceError
        cpath = self._cpath(addr, path)
        mp = entry_path(cpath)
        r = read_entry(mp)
        if r is not None:
            r['_ins_path'] = cpath[:-5] + '.ins.json'
            r['_rebuild'] = lambda: self._compute(addr, f, path, cpath, store=False)
            self._facts[addr] = r
            return r
        r = orig(self, addr)
        if r is not None and os.path.exists(cpath):       # a cached JSON entry stands behind it
            write_entry(mp, r)
        return r

    qslice.QSource.facts = facts


def _install_sql(qslice):
    def vt_store_funcs_fdb(self, vt):
        tab = getattr(self, '_vst_tab', None)
        if tab is None:
            tab = self._vst_tab = {}
            for v, fn in self.fdb().execute('SELECT vt, func FROM vstores'):
                tab.setdefault(v, set()).add(fn)
        return tab.get(vt, set())

    def _vt_store_funcs(self, vt):
        out = set()
        if self.fdb():
            out |= vt_store_funcs_fdb(self, vt)
        out |= {f for (f,) in self.con.execute('SELECT DISTINCT func FROM imms WHERE value = ?', (vt,))}
        return out

    def _k_writers(self, a, g):
        db = self.fdb()
        rid = self._rid('K')
        if not db or rid is None:
            return set()
        tab = getattr(self, '_kw_tab', None)
        if tab is None:
            rows = sorted(db.execute("SELECT off, func FROM rows WHERE root = ? AND rw = 'W' AND off IS NOT NULL", (rid,)))
            tab = self._kw_tab = ([r[0] for r in rows], [r[1] for r in rows])
        offs, funcs = tab
        lo = bisect.bisect_left(offs, a)
        if not g:
            return {funcs[i] for i in range(lo, bisect.bisect_right(offs, a))}
        hi = bisect.bisect_left(offs, a + g * 256)
        return {funcs[i] for i in range(lo, hi) if (offs[i] - a) % g == 0}

    qslice.QSource._vt_store_funcs = _vt_store_funcs
    qslice.QSource._k_writers = _k_writers


class gc_paused:
    """`with gc_paused():` the cyclic collector off for the block (restored to what it was); the result is the same, only the time differs"""
    def __enter__(self):
        self.was = gc.isenabled()
        gc.disable()

    def __exit__(self, *exc):
        if self.was:
            gc.enable()
        return False


def install():
    """swap the three methods in (idempotent) -> True when swapped"""
    import qslice
    if getattr(qslice.QSource, '_qsrcfast', False):
        return False
    _install_facts(qslice)
    _install_sql(qslice)
    qslice.QSource._qsrcfast = True
    return True
